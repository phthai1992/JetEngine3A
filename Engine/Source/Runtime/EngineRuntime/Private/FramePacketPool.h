#pragma once
#include "RenderScene.h"
#include "GpuContentStore.h"
#include <array>
#include <atomic>
#include <cassert>
#include <new>
#include <utility>
#include <chrono>
namespace JetEngine::EngineRuntime::Private {
class FramePacketPool final {
    enum class State { Free, Building, Published, Leased };
    struct Packet {
        std::atomic<State> state{State::Free};
        RenderCore::RenderScene scene;
        std::uint64_t session = 0, world = 0, frame = 0, surface = 0;
        RenderCore::ContentPin pins;
        std::chrono::steady_clock::time_point publishedAt{};
    };

public:
    enum class PublishFailure { None, Backpressure, CapacityExceeded };
    PublishFailure LastFailure() const noexcept {
        return failure_;
    }
    static constexpr std::size_t PacketBytes = 8 * 1024 * 1024;
    class Lease final {
    public:
        Lease() = default;
        ~Lease() {
            Reset();
        }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        Lease(Lease&& other) noexcept : packet_(std::exchange(other.packet_, nullptr)) {
        }
        Lease& operator=(Lease&& other) noexcept {
            if (this != &other) {
                Reset();
                packet_ = std::exchange(other.packet_, nullptr);
            }
            return *this;
        }
        explicit operator bool() const noexcept {
            return packet_ != nullptr;
        }
        const RenderCore::RenderScene& Scene() const {
            assert(packet_);
            return packet_->scene;
        }
        const RenderCore::ContentPin& Pins() const {
            assert(packet_);
            return packet_->pins;
        }
        std::uint64_t AgeMicroseconds() const {
            assert(packet_);
            const auto age = std::chrono::duration_cast<std::chrono::microseconds>(
                                 std::chrono::steady_clock::now() - packet_->publishedAt)
                                 .count();
            return age > 0 ? static_cast<std::uint64_t>(age) : 0;
        }
        std::uint64_t Surface() const {
            assert(packet_);
            return packet_->surface;
        }
        std::uint64_t Frame() const {
            assert(packet_);
            return packet_->frame;
        }
        void Reset() noexcept {
            if (packet_) {
                packet_->state.store(State::Free, std::memory_order_release);
                packet_ = nullptr;
            }
        }

    private:
        friend class FramePacketPool;
        Packet* packet_ = nullptr;
    };
    bool Publish(const RenderCore::RenderScene& scene, std::uint64_t session, std::uint64_t world,
                 std::uint64_t frame, RenderCore::ContentPin pins = {}, std::uint64_t surface = 0) {
        failure_ = PublishFailure::None;
        const std::size_t pinBytes =
            0; // token storage is already in Packet; service metadata is charged once.
        const std::size_t itemBytes = scene.items.size() * sizeof(RenderCore::RenderItem);
        const std::size_t customParamBytes = scene.customParams.size() * sizeof(RenderBackend::MaterialParamValue);
        if (pinBytes + itemBytes + customParamBytes > PacketBytes - sizeof(Packet) - 64) {
            failure_ = PublishFailure::CapacityExceeded;
            return false;
        }
        for (auto& packet : packets_) {
            auto expected = State::Free;
            if (!packet.state.compare_exchange_strong(expected, State::Building,
                                                      std::memory_order_acq_rel))
                continue;
            packet.pins.reset();
            // Release old free-slot storage before replacement allocation.
            std::vector<RenderCore::RenderItem>().swap(packet.scene.items);
            std::vector<RenderBackend::MaterialParamValue>().swap(packet.scene.customParams);
            try {
                packet.scene.items.reserve(scene.items.size());
                packet.scene.items.assign(scene.items.begin(), scene.items.end());
                packet.scene.customParams.reserve(scene.customParams.size());
                packet.scene.customParams.assign(scene.customParams.begin(), scene.customParams.end());
            } catch (const std::bad_alloc&) {
                packet.state.store(State::Free, std::memory_order_release);
                failure_ = PublishFailure::CapacityExceeded;
                return false;
            }
            packet.scene.view = scene.view;
            packet.scene.scope = scene.scope;
            packet.scene.lights = scene.lights;
            packet.scene.lightCount = scene.lightCount;
            packet.scene.skyLight = scene.skyLight;
            packet.session = session;
            packet.world = world;
            packet.frame = frame;
            packet.surface = surface;
            packet.pins = std::move(pins);
            packet.publishedAt = std::chrono::steady_clock::now();
            packet.state.store(State::Published, std::memory_order_release);
            return true;
        }
        if (backpressure_ != UINT64_MAX)
            ++backpressure_;
        failure_ = PublishFailure::Backpressure;
        return false;
    }
    Lease Acquire() noexcept {
        Lease result;
        for (auto& packet : packets_) {
            auto expected = State::Published;
            if (packet.state.compare_exchange_strong(expected, State::Leased,
                                                     std::memory_order_acq_rel)) {
                result.packet_ = &packet;
                break;
            }
        }
        return result;
    }
    void CancelPublished() noexcept {
        for (auto& packet : packets_) {
            auto expected = State::Published;
            packet.state.compare_exchange_strong(expected, State::Free, std::memory_order_acq_rel);
        }
    }
    void CollectReturned() noexcept {
        for (auto& packet : packets_)
            if (packet.state.load(std::memory_order_acquire) == State::Free)
                packet.pins.reset();
    }
    bool Drain() noexcept {
        CancelPublished();
        for (const auto& packet : packets_)
            if (packet.state.load(std::memory_order_acquire) == State::Leased)
                return false;
        CollectReturned();
        return true;
    }
    std::size_t StorageBytes() const noexcept {
        std::size_t bytes = sizeof(*this);
        for (const auto& packet : packets_)
            bytes += packet.scene.items.capacity() * sizeof(RenderCore::RenderItem);
        return bytes;
    }
    std::uint64_t Backpressure() const noexcept {
        return backpressure_;
    }

private:
    std::array<Packet, 3> packets_{};
    std::uint64_t backpressure_ = 0;
    PublishFailure failure_ = PublishFailure::None;
};
}
