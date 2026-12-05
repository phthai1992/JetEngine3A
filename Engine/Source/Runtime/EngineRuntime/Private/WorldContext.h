#pragma once

#include "IGameInstance.h"
#include "RuntimeResult.h"
#include "World.h"
#include "WorldDesc.h"
#include "WorldId.h"
#include "LevelTransitionQueue.h"

#include <memory>
#include <optional>

namespace JetEngine::Application {
struct FrameTime;
} // namespace JetEngine::Application

namespace JetEngine::EngineRuntime {

// Engine-private World slot. Holds the current World, at most one pending
// transition request, and the World generation counter. A transition is
// applied entirely within one ApplyPendingTransition call, per the six-step
// protocol in Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md
// and contracts/world-lifetime-contract.md. The play session object is never
// touched by any step other than the named notification calls.
class WorldContext final {
public:
    // Records a request; never applies immediately. A second request recorded
    // before the pending one is applied replaces it. Callers are expected to
    // have already gated this call against SessionState (see
    // LifecycleTransitionTable) -- this method only validates the descriptor.
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc);

    [[nodiscard]] bool HasPendingRequest() const noexcept {
        return pendingRequest_.has_value();
    }
    [[nodiscard]] const World::WorldDesc* PendingRequest() const noexcept {
        return pendingRequest_ ? &*pendingRequest_ : nullptr;
    }

    // Applies the pending request, if any, entirely within this call: end play
    // on the current World, notify closing, destroy it, create the
    // replacement, populate it, begin play. `gameInstance` is borrowed for the
    // call only. A no-op, successful call when no request is pending.
    [[nodiscard]] Core::RuntimeResult ApplyPendingTransition(IGameInstance& gameInstance,
                                                             ObjectRuntime::ObjectControl objects);

    // Ends play on and destroys the current World without opening a
    // replacement. Safe to call with no current World.
    [[nodiscard]] GameCleanupResult
    CloseCurrentWorld(IGameInstance& gameInstance, ObjectRuntime::ObjectControl objects,
                      WorldCloseReason reason = WorldCloseReason::SessionEnded);

    // Pass-through to the engine-only World operations, safe to call with no
    // current World. EngineRuntime is not a friend of World; only WorldContext
    // is, so the Tick and DeferredRelease phases route through here.
    void TickCurrentWorld(const Application::FrameTime& time);
    void FlushCurrentWorldRelease();
    // The per-frame transform settle (ADR-0009): must run after
    // FlushCurrentWorldRelease in the same DeferredRelease phase, because the
    // flush detaches surviving children of released entities and thereby
    // dirties exactly the placements Extract is about to read.
    void SettleCurrentWorldTransforms();

    [[nodiscard]] World::World* CurrentWorld() noexcept {
        return published_ && !closing_ && !unsafeLevel_ ? world_.get() : nullptr;
    }
    [[nodiscard]] const World::World* CurrentWorld() const noexcept {
        return published_ && !closing_ && !unsafeLevel_ ? world_.get() : nullptr;
    }
    [[nodiscard]] bool HasRetainedWorld() const noexcept {
        return world_ && (closing_ || unsafeLevel_);
    }
    [[nodiscard]] const Core::RuntimeResult& LastCleanupFailure() const noexcept {
        return closeFailure_ ? lastCloseFailure_ : closeFailure_;
    }
    // Engine-private transaction observation, never an authoring capability.
    [[nodiscard]] const World::World* PopulationWorld() const noexcept {
        return world_.get();
    }
    [[nodiscard]] World::WorldGeneration Generation() const noexcept {
        return generation_;
    }
    void SetAssetService(Asset::AssetSessionService* service) noexcept {
        assets_ = service;
    }
    void SetSubsystems(SubsystemRegistry* subsystems) noexcept {
        subsystems_ = subsystems;
    }
    void SetDiagnostics(IGameDiagnosticSink* sink) noexcept {
        levels_.SetDiagnostics(sink);
    }
    void SetOperationDomain(std::uint64_t domain) noexcept {
        operationDomain_ = domain;
        levels_.Reset(domain, 0, {}, {});
    }
    bool IsCandidate() const noexcept {
        return candidate_;
    }
    std::uint64_t CandidateCommitCount() const noexcept {
        return candidateCommits_;
    }
    Core::RuntimeResult ReserveWorldRequest(LevelRequestReceipt& r,
                                            ContentRootKind kind = ContentRootKind::WorldDocument,
                                            Asset::AssetId asset = {}) {
        return levels_.WorldRequest(r,
                                    kind == ContentRootKind::LevelDocument
                                        ? ContentOperationKind::OpenLevel
                                        : ContentOperationKind::OpenWorld,
                                    asset);
    }
    Core::RuntimeResult ValidatePreparedOpening(IGameInstance&, const ContentOpeningRequest&) const;
    void WorldResult(ContentOperationId id, ContentOperationState state,
                     Core::RuntimeResultCode code, std::string_view stage = {}) {
        levels_.WorldResult(id, state, code, stage);
    }
    void PreparedWorld(const ContentOpeningRequest& request) {
        contentRootKind_ = request.rootKind;
        openingOperation_ = request.operation;
        levels_.Checkpoint(request.operation, "World.Prepared");
    }
    GameCleanupResult CancelPreparations(IGameInstance&);
    Core::RuntimeResult RetryLevels(IGameInstance&, ObjectRuntime::ObjectControl);
    void BlockLevelRequests(bool blocked) noexcept {
        travel_ = blocked;
    }
    void SetContentWorld(Asset::AssetId id) noexcept {
        contentWorld_ = id;
    }
    void SetContentRoot(const ContentOpeningRequest& request) noexcept {
        contentWorld_ = request.world;
        contentRootKind_ = request.rootKind;
    }
    Asset::AssetAccess Assets() const noexcept {
        return assets_ ? assets_->Access(assetScope_) : Asset::AssetAccess{};
    }
    std::array<Asset::AssetScope, 16> ContentScopes() const noexcept {
        std::array<Asset::AssetScope, 16> out{};
        out[0] = assetScope_;
        for (const auto& slot : levels_.slots)
            if (slot.instance.IsValid() && slot.scope.IsValid())
                out[slot.instance.index] = slot.scope;
        return out;
    }
    bool OwnsContentScope(Asset::AssetScope scope) const noexcept {
        for (auto s : ContentScopes())
            if (s.IsValid() && s.domain == scope.domain && s.index == scope.index &&
                s.generation == scope.generation)
                return true;
        return false;
    }
    Asset::AssetScope AssetScope() const noexcept {
        return assetScope_;
    }
    Core::RuntimeResult RequestLevel(std::uint32_t, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult RequestStreamLevel(Asset::AssetId, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult StreamLevelStatus(Asset::AssetId asset, LevelOperationStatus& out) const {
        return levels_.StatusAsset(asset, out);
    }
    Core::RuntimeResult LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out,
                                        std::uint64_t& rank) const;
    Core::RuntimeResult LevelStatus(std::uint32_t slot, LevelOperationStatus& out) const {
        return levels_.Status(slot, out);
    }
    Core::RuntimeResult LevelStatus(ContentOperationId id, LevelOperationStatus& out) const {
        return levels_.Status(id, out);
    }
    Core::RuntimeResult AdvanceLevels(IGameInstance&);
    Core::RuntimeResult ReleaseLevels(IGameInstance&);

private:
    Core::RuntimeResult AdvanceLevelSlotPreparation(std::uint32_t index,
                                                    ILevelPreparationHost* prep,
                                                    IAdditiveLevelHost* additive,
                                                    bool& outReadyToActivate);
    Core::RuntimeResult ActivatePreparedLevelSlot(std::uint32_t index,
                                                  ILevelPreparationHost* prep,
                                                  IAdditiveLevelHost* additive);
    std::unique_ptr<World::World> world_;
    std::optional<World::WorldDesc> pendingRequest_;
    World::WorldGeneration generation_ = 0;
    Asset::AssetSessionService* assets_ = nullptr;
    SubsystemRegistry* subsystems_ = nullptr;
    Asset::AssetScope assetScope_{};
    bool published_ = false, closing_ = false, cleanupReady_ = false, assetClosing_ = false,
         subsystemsNotified_ = false;
    WorldCloseReason closeReason_ = WorldCloseReason::SessionEnded;
    Core::RuntimeResult closeFailure_ = Core::RuntimeResult::Success();
    Core::RuntimeResult lastCloseFailure_ = Core::RuntimeResult::Success();
    LevelTransitionQueue levels_{};
    bool unsafeLevel_ = false, candidate_ = false, travel_ = false;
    std::uint64_t operationDomain_ = 0;
    ContentOperationId openingOperation_{};
    std::uint64_t candidateCommits_ = 0;
    Asset::AssetId contentWorld_{};
    ContentRootKind contentRootKind_ = ContentRootKind::WorldDocument;
};

} // namespace JetEngine::EngineRuntime
