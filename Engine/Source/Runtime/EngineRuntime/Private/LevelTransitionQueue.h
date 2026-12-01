#pragma once
#include "IGameInstance.h"

namespace JetEngine::EngineRuntime {
// Owner-thread session ledger plus independently resettable World membership.
// The single 64-record ledger owns no plans/scopes. Native/CPU obligations must
// drain before the owner resets membership; terminal eviction cannot release them.
class LevelTransitionQueue final {
public:
    struct Slot {
        LevelActualState actual = LevelActualState::Unloaded;
        LevelTarget target = LevelTarget::Unloaded;
        std::uint32_t generation = 0;
        World::LevelId instance{};
        Asset::AssetScope scope{};
        ContentOperationId preparation{}; // Owner survives terminal-history eviction.
        int desired = -1, running = -1;
        bool closing = false, cleanupReady = false, scopeClosing = false, cancelling = false;
        Core::RuntimeResultCode failure = Core::RuntimeResultCode::Success;
        Core::RuntimeResultCode lastCode = Core::RuntimeResultCode::Success;
        std::uint64_t rank = 0; // Monotonic admission order, independent of native index.
    };
    void Reset(std::uint64_t domain, std::uint64_t world, const InitialLevelSet&,
               const std::array<World::LevelId, 16>&, bool dynamic = false);
    Core::RuntimeResult RequestAsset(Asset::AssetId, LevelTarget, LevelRequestReceipt&,
                                     bool staged = false);
    Core::RuntimeResult StatusAsset(Asset::AssetId, LevelOperationStatus&) const;
    void ReclaimDrained();
    Core::RuntimeResult Request(std::uint32_t, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult WorldRequest(LevelRequestReceipt&,
                                     ContentOperationKind kind = ContentOperationKind::OpenWorld,
                                     Asset::AssetId asset = {});
    void WorldResult(ContentOperationId, ContentOperationState, Core::RuntimeResultCode,
                     std::string_view stage = {});
    void SetDiagnostics(IGameDiagnosticSink* sink) noexcept {
        diagnostics_ = sink;
    }
    // Bounded owner-thread timing observation; changes no operation state.
    void Checkpoint(ContentOperationId, const char* event);
    Core::RuntimeResult StageRequest(std::uint32_t, LevelTarget, LevelRequestReceipt&);
    void CommitStaged();
    void DiscardStaged();
    Core::RuntimeResult Status(std::uint32_t, LevelOperationStatus&) const;
    Core::RuntimeResult Status(ContentOperationId, LevelOperationStatus&) const;
    void Finish(int, ContentOperationState,
                Core::RuntimeResultCode = Core::RuntimeResultCode::Success,
                std::string_view stage = {});
    bool Pending(int) const noexcept;
    std::uint32_t Next() noexcept;
    InitialLevelSet declarations{};
    std::array<Slot, 16> slots{};
    std::array<LevelOperationStatus, 64> operations{};

private:
    friend struct LevelTransitionQueueTestAccess;
    bool dynamic_ = false;
    std::uint64_t nextRank_ = 1;
    std::uint64_t domain_ = 0, world_ = 0, next_ = 1;
    std::uint32_t cursor_ = 0, history_ = 0;
    std::array<int, 64> staged_{};
    std::uint32_t stagedCount_ = 0;
    int Reserve();
    void ResetSessionHistory(std::uint64_t domain);
    void Adopt(int);
    IGameDiagnosticSink* diagnostics_ = nullptr;
    std::array<std::uint64_t, 64> started_{};
    void Record(int, const char*);
};
}
