#pragma once

#include "IAssetByteSource.h"
#include "PlatformPackagedBytes.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>

namespace JetEngine::Launcher::Private {

// Thin L4 Composition Root adapter bridging L1 Platform::PlatformByteReadWorker
// to L3 Asset::IAssetByteSource (Constitution II, ADR-0029).
// Contains zero asset identity, decode/import/cook, residency, gameplay, or GPU logic.
class CookedByteSourceAdapter final : public Asset::IAssetByteSource {
public:
    explicit CookedByteSourceAdapter(Core::Owned<Platform::PlatformByteReadWorker> worker) noexcept
        : worker_(std::move(worker)) {
    }

    ~CookedByteSourceAdapter() override {
        StopAndJoin();
    }

    CookedByteSourceAdapter(const CookedByteSourceAdapter&) = delete;
    CookedByteSourceAdapter& operator=(const CookedByteSourceAdapter&) = delete;

    [[nodiscard]] Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                                Asset::ByteReadTicket& output) override {
        output = {};
        if (!worker_) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Launcher.ByteSource",
                                                "Platform packaged byte worker is unavailable.");
        }
        std::string resolvedPath;
        const char* effectivePath = desc.relativePath;
        if (effectivePath != nullptr && std::strncmp(effectivePath, "Materials/", 10) == 0) {
            resolvedPath = std::string("Cooked/") + effectivePath;
            effectivePath = resolvedPath.c_str();
        }
        Platform::PlatformByteReadDesc platformDesc{};
        platformDesc.relativePath = effectivePath;
        platformDesc.offset = desc.offset;
        platformDesc.byteCount = desc.byteCount;
        platformDesc.sessionGeneration = desc.sessionGeneration;

        Platform::PlatformByteReadTicket platformTicket{};
        const auto result = worker_->BeginRead(platformDesc, platformTicket);
        if (!result) {
            return result;
        }
        try {
            activeTickets_[platformTicket.Value()] = platformTicket;
        } catch (...) {
            (void)worker_->Cancel(platformTicket);
            (void)worker_->Release(platformTicket);
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                                "Launcher.ByteSource",
                                                "Failed to track packaged byte read ticket.");
        }
        output = MakeTicket(platformTicket.Value(), platformTicket.Generation());
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,
                                           Asset::ByteReadCompletion& output) override {
        output = {};
        Platform::PlatformByteReadTicket platformTicket{};
        if (!ResolveTicket(ticket, platformTicket)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Launcher.ByteSource",
                                                "Invalid or unowned byte read ticket.");
        }
        Platform::PlatformByteReadCompletion completion{};
        const auto result = worker_->Poll(platformTicket, completion);
        if (!result) {
            return result;
        }
        output.state = TranslateState(completion.state);
        output.result = completion.result;
        output.bytes.data = completion.bytes.data;
        output.bytes.size = completion.bytes.size;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
        Platform::PlatformByteReadTicket platformTicket{};
        if (!ResolveTicket(ticket, platformTicket)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Launcher.ByteSource",
                                                "Invalid or unowned byte read ticket.");
        }
        return worker_->Cancel(platformTicket);
    }

    [[nodiscard]] Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
        Platform::PlatformByteReadTicket platformTicket{};
        if (!ResolveTicket(ticket, platformTicket)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Launcher.ByteSource",
                                                "Invalid or unowned byte read ticket.");
        }
        const auto result = worker_->Release(platformTicket);
        if (result) {
            activeTickets_.erase(ticket.Value());
        }
        return result;
    }

    [[nodiscard]] Platform::PlatformByteSourceStats Stats() const {
        return worker_ ? worker_->Stats() : Platform::PlatformByteSourceStats{};
    }

    void StopAndJoin() {
        if (worker_) {
            worker_->StopAndJoin();
        }
        activeTickets_.clear();
    }

    [[nodiscard]] Core::RuntimeResult Restart() {
        activeTickets_.clear();
        if (!worker_) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Launcher.ByteSource",
                                                "Platform packaged byte worker is unavailable.");
        }
        return worker_->Restart();
    }

private:
    static Asset::ByteReadState TranslateState(Platform::PlatformByteReadState state) noexcept {
        switch (state) {
        case Platform::PlatformByteReadState::Pending:
            return Asset::ByteReadState::Pending;
        case Platform::PlatformByteReadState::Ready:
            return Asset::ByteReadState::Ready;
        case Platform::PlatformByteReadState::Failed:
            return Asset::ByteReadState::Failed;
        case Platform::PlatformByteReadState::Cancelled:
            return Asset::ByteReadState::Cancelled;
        }
        return Asset::ByteReadState::Failed;
    }

    [[nodiscard]] bool ResolveTicket(Asset::ByteReadTicket ticket,
                                     Platform::PlatformByteReadTicket& out) const noexcept {
        if (!worker_ || !Owns(ticket) || !ticket.IsValid()) {
            return false;
        }
        const auto found = activeTickets_.find(ticket.Value());
        if (found == activeTickets_.end() || found->second.Generation() != ticket.Generation()) {
            return false;
        }
        out = found->second;
        return true;
    }

    Core::Owned<Platform::PlatformByteReadWorker> worker_;
    std::unordered_map<std::uint64_t, Platform::PlatformByteReadTicket> activeTickets_;
};

} // namespace JetEngine::Launcher::Private
