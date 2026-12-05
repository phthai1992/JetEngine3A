#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040

#include "IEngineSubsystem.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string_view>
#include <type_traits>

namespace JetEngine::EngineRuntime {

// Fixed-capacity, dense-indexed registry of pluggable engine subsystems (ADR-0036).
// - O(1) direct array indexing via Get<T>(slot)
// - Zero std::unordered_map and zero per-frame heap allocation
// - Atomic reverse-order rollback on InitializeAll failure
// - Strict reverse registration order in ShutdownAllReverse
class SubsystemRegistry final {
public:
    SubsystemRegistry() = default;
    ~SubsystemRegistry();

    SubsystemRegistry(const SubsystemRegistry&) = delete;
    SubsystemRegistry& operator=(const SubsystemRegistry&) = delete;
    SubsystemRegistry(SubsystemRegistry&&) = delete;
    SubsystemRegistry& operator=(SubsystemRegistry&&) = delete;

    [[nodiscard]] Core::RuntimeResult Register(std::unique_ptr<IEngineSubsystem> subsystem,
                                               SubsystemSlotId* outSlot = nullptr);

    template <typename T>
    [[nodiscard]] T* Get(SubsystemSlotId slot) const noexcept {
        static_assert(std::is_base_of_v<IEngineSubsystem, T>,
                      "SubsystemRegistry::Get<T> requires T deriving from IEngineSubsystem");
        if (slot >= count_) {
            return nullptr;
        }
        return static_cast<T*>(slots_[slot].get());
    }

    [[nodiscard]] SubsystemSlotId FindSlot(std::string_view name) const noexcept;

    template <typename T>
    [[nodiscard]] T* Find(std::string_view name) const noexcept {
        return Get<T>(FindSlot(name));
    }

    [[nodiscard]] IEngineSubsystem* GetRaw(SubsystemSlotId slot) const noexcept {
        if (slot >= count_) {
            return nullptr;
        }
        return slots_[slot].get();
    }

    [[nodiscard]] std::uint32_t Count() const noexcept {
        return count_;
    }

    [[nodiscard]] bool IsInitialized() const noexcept {
        return initialized_;
    }

    [[nodiscard]] Core::RuntimeResult InitializeAll(const SubsystemInitContext& ctx);
    void ShutdownAllReverse() noexcept;

    void NotifyWorldOpened(World::World& world) noexcept;
    void NotifyWorldClosing(World::World& world) noexcept;

    [[nodiscard]] Core::RuntimeResult DispatchPhase(FramePhase phase, SubsystemFrameContext& ctx);

private:
    std::array<std::unique_ptr<IEngineSubsystem>, kMaxEngineSubsystems> slots_{};
    std::array<FramePhaseMask, kMaxEngineSubsystems> phaseMasks_{};
    std::uint32_t count_ = 0;
    std::uint32_t initializedCount_ = 0;
    bool initialized_ = false;
};

} // namespace JetEngine::EngineRuntime
