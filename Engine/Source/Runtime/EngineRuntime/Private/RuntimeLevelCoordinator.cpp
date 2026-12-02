#include "RuntimeLevelCoordinator.h"

#include <string>
#include <utility>

namespace JetEngine::EngineRuntime {

Core::RuntimeResult RuntimeLevelCoordinator::Invalid(const char* stage, const char* expected) {
    return Core::RuntimeResult::Failure(
        Core::RuntimeResultCode::InvalidTransition, stage ? stage : "Unknown",
        std::string("Invalid lifecycle transition; expected ") + expected + '.');
}

void RuntimeLevelCoordinator::ConfigureDeferredMode(IGameInstance& gameInstance,
                                                    const IGameInstanceSource* source) noexcept {
    auto* prep = gameInstance.QueryLevelPreparationHost();
    const bool gameDeferred =
        prep != nullptr && prep->StartupPolicy() == WorldStartupPolicy::Deferred;
    deferred_ =
        gameDeferred || (source != nullptr && source->BootOptions().policy == WorldStartupPolicy::Deferred);
}

Core::RuntimeResult RuntimeLevelCoordinator::InitializeDeferredStartup(
    IGameInstance& gameInstance, const IGameInstanceSource* source, WorldContext& worldContext) {
    auto* prep = gameInstance.QueryLevelPreparationHost();
    auto boot = prep != nullptr ? prep->StartupContent() : SourceBootOptions{};
    if (source != nullptr) {
        auto selected = source->BootOptions();
        if (selected.rootKind == ContentRootKind::LevelDocument ||
            (boot.rootKind == ContentRootKind::WorldDocument && !boot.world.IsValid()))
            boot = selected;
    }
    startup_.world = boot.world;
    startup_.level = boot.level;
    startup_.rootKind = boot.rootKind;
    startup_.state = StartupState::Preparing;
    startupRequest_.world = boot.world;
    startupRequest_.level = boot.level;
    startupRequest_.rootKind = boot.rootKind;
    LevelRequestReceipt receipt;
    auto result = worldContext.ReserveWorldRequest(
        receipt, boot.rootKind,
        boot.rootKind == ContentRootKind::LevelDocument ? boot.level : boot.world);
    if (!result)
        return result;
    startupRequest_.operation = receipt.operation;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeLevelCoordinator::RequestOpenWorld(World::WorldDesc desc,
                                                              WorldContext& worldContext) {
    if (deferred_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "World.Request",
                                            "Saved content requires an explicit World AssetId.",
                                            Core::RuntimeResultSeverity::Recoverable);
    return worldContext.RequestOpenWorld(std::move(desc));
}

Core::RuntimeResult RuntimeLevelCoordinator::RequestOpenContent(
    ContentRootKind kind, Asset::AssetId id, LevelRequestReceipt& out, SessionState sessionState,
    WorldContext& worldContext, const Asset::ProjectContentDesc* startupContent) {
    auto reject = [](Core::RuntimeResultCode c) {
        return Core::RuntimeResult::Failure(c, "World.Request", "World content request rejected.",
                                            Core::RuntimeResultSeverity::Recoverable);
    };
    if (!deferred_ || kind != startup_.rootKind)
        return reject(Core::RuntimeResultCode::Unsupported);
    if (sessionState != SessionState::Running || worldContext.HasRetainedWorld() ||
        worldPreparationRetained_)
        return reject(Core::RuntimeResultCode::InvalidTransition);
    if (!id.IsValid())
        return reject(Core::RuntimeResultCode::InvalidArgument);
    if (startupContent) {
        bool found = false;
        for (const auto& f : startupContent->Files())
            if (f.payload.id == id && f.payload.kind == (kind == ContentRootKind::LevelDocument
                                                             ? Asset::AssetKind::LevelDocument
                                                             : Asset::AssetKind::WorldDocument))
                found = true;
        if (!found)
            return reject(Core::RuntimeResultCode::NotFound);
    }
    auto matches = [&](const ContentOpeningRequest& request) {
        return request.rootKind == kind &&
               (kind == ContentRootKind::LevelDocument ? request.level : request.world) == id;
    };
    auto& pending = worldContext.IsCandidate() ? candidateWorld_ : worldDesired_;
    if (pending && matches(*pending)) {
        out = {pending->operation, LevelRequestDisposition::Coalesced};
        return Core::RuntimeResult::Success();
    }
    if (!worldContext.IsCandidate() && !pending && startup_.state == StartupState::Preparing &&
        matches(startupRequest_)) {
        out = {startupRequest_.operation, LevelRequestDisposition::Coalesced};
        return Core::RuntimeResult::Success();
    }
    if (kind == ContentRootKind::WorldDocument && !pending &&
        startup_.state == StartupState::Ready && startup_.world == id &&
        worldContext.CurrentWorld()) {
        out = {{}, LevelRequestDisposition::AlreadyAtTarget};
        return Core::RuntimeResult::Success();
    }
    LevelRequestReceipt receipt;
    auto r = worldContext.ReserveWorldRequest(receipt, kind, id);
    if (!r)
        return r;
    if (pending)
        worldContext.WorldResult(pending->operation, ContentOperationState::Cancelled,
                                 Core::RuntimeResultCode::Cancelled);
    ContentOpeningRequest request;
    request.rootKind = kind;
    if (kind == ContentRootKind::LevelDocument)
        request.level = id;
    else
        request.world = id;
    request.operation = receipt.operation;
    pending = request;
    if (worldContext.IsCandidate())
        candidateWorldCommit_ = worldContext.CandidateCommitCount();
    else
        worldContext.BlockLevelRequests(true);
    out = receipt;
    return Core::RuntimeResult::Success();
}

GameCleanupResult RuntimeLevelCoordinator::FinishWorldAttempt(bool committed,
                                                              IGameInstance& gameInstance,
                                                              Asset::AssetSessionService* assets) try {
    worldFinishCommitted_ = committed;
    auto* prep = gameInstance.QueryLevelPreparationHost();
    auto r = prep != nullptr ? prep->FinishOpeningPreparation(startupRequest_, committed)
                             : GameCleanupResult{};
    worldPreparationRetained_ = !r.releaseReady;
    if (!r.releaseReady)
        return r;
    if (assets && worldPrepareScope_.IsValid()) {
        auto closed = assets->CloseScope(worldPrepareScope_);
        if (!closed) {
            worldPreparationRetained_ = true;
            return {closed, false};
        }
        worldPrepareScope_ = {};
    }
    return r;
} catch (...) {
    worldPreparationRetained_ = true;
    return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "World.Drain",
                                         "Preparation drain threw."),
            false};
}

Core::RuntimeResult RuntimeLevelCoordinator::AdvanceStartup(
    IGameInstance& gameInstance, WorldContext& worldContext, Asset::AssetSessionService* assets,
    const Asset::ProjectContentDesc* startupContent, ObjectRuntime::ObjectTable& objectTable,
    const LevelCoordinatorDiagnostics& diag) {
    if (worldDesired_) {
        auto cancelled = worldContext.CancelPreparations(gameInstance);
        if (!cancelled.releaseReady)
            return cancelled.result;
        if (startup_.state == StartupState::Preparing) {
            auto closed = FinishWorldAttempt(false, gameInstance, assets);
            if (!closed.releaseReady)
                return closed.result ? Invalid("World.Cancel", "release-ready preparation")
                                     : closed.result;
            worldContext.WorldResult(startupRequest_.operation, ContentOperationState::Cancelled,
                                     Core::RuntimeResultCode::Cancelled);
        }
        startupRequest_ = *worldDesired_;
        worldDesired_.reset();
        startup_ = {StartupState::Preparing, startupRequest_.world,
                    Core::RuntimeResultCode::Success, startupRequest_.level,
                    startupRequest_.rootKind};
    }
    if (!worldPrepareScope_.IsValid() && assets != nullptr) {
        auto opened = assets->OpenScope(worldPrepareScope_);
        if (!opened) {
            startup_.state = StartupState::Failed;
            startup_.code = opened.Code();
            worldContext.WorldResult(startupRequest_.operation, ContentOperationState::Failed,
                                     opened.Code());
            worldContext.BlockLevelRequests(false);
            return Core::RuntimeResult::Success();
        }
    }
    worldContext.WorldResult(startupRequest_.operation, ContentOperationState::Running,
                             Core::RuntimeResultCode::Success);
    LevelOperationStatus status;
    status.operation = startupRequest_.operation;
    Core::RuntimeResult prepared = Core::RuntimeResult::Success();
    auto* prep = gameInstance.QueryLevelPreparationHost();
    try {
        if (startupRequest_.rootKind != ContentRootKind::WorldDocument) {
            if (!startupRequest_.IsValid())
                prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                        "Startup.Root",
                                                        "Invalid tagged Level root.",
                                                        Core::RuntimeResultSeverity::Recoverable);
            if (prepared && startupContent) {
                bool found = false;
                for (const auto& file : startupContent->Files())
                    if (file.payload.id == startupRequest_.level &&
                        file.payload.kind == Asset::AssetKind::LevelDocument)
                        found = true;
                if (!found)
                    prepared = Core::RuntimeResult::Failure(
                        Core::RuntimeResultCode::NotFound, "Startup.Root",
                        "Included Level root required.", Core::RuntimeResultSeverity::Recoverable);
            }
        }
        if (prepared) {
            if (prep == nullptr) {
                prepared = Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::Unsupported, "Game.RootPrepare",
                    "No opening preparation adapter.", Core::RuntimeResultSeverity::Recoverable);
            } else {
                prepared = prep->AdvanceOpeningPreparation(
                    startupRequest_, assets ? assets->Access(worldPrepareScope_) : Asset::AssetAccess{},
                    status);
            }
        }
    } catch (...) {
        prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Startup.Preflight", "Preparation threw.",
                                                Core::RuntimeResultSeverity::Recoverable);
    }
    if (prepared && (status.operation != startupRequest_.operation ||
                     (status.actual != LevelActualState::Loaded &&
                      status.actual != LevelActualState::Loading)))
        prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Startup.Preflight",
                                                "Stale operation or invalid readiness.",
                                                Core::RuntimeResultSeverity::Recoverable);
    if (prepared && prep != nullptr)
        prepared = ValidateContentMemory(prep->ContentMemory());
    if (prepared && status.actual != LevelActualState::Loaded)
        return Core::RuntimeResult::Success();
    if (prepared)
        prepared = worldContext.ValidatePreparedOpening(gameInstance, startupRequest_);
    if (prepared) {
        worldContext.PreparedWorld(startupRequest_);
        try {
            auto desc = gameInstance.StartupWorld();
            prepared = worldContext.RequestOpenWorld(std::move(desc));
            if (prepared)
                prepared =
                    worldContext.ApplyPendingTransition(gameInstance, objectTable.Control());
        } catch (...) {
            prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Startup.Activation", "Activation threw.",
                                                    Core::RuntimeResultSeverity::Recoverable);
        }
    }
    if (!prepared) {
        startup_.state = StartupState::Failed;
        startup_.code = prepared.Code();
        diag.Record("Startup.Failed", Core::DiagnosticOutcome::Failure, prepared.Message().c_str(),
                    true);
        worldContext.WorldResult(startupRequest_.operation, ContentOperationState::Failed,
                                 prepared.Code(), prepared.Stage());
        if (worldContext.HasRetainedWorld()) {
            diag.RememberCleanupFailure(worldContext.LastCleanupFailure());
            return prepared;
        }
        auto drained = FinishWorldAttempt(false, gameInstance, assets);
        if (!drained.releaseReady)
            return drained.result ? Invalid("Startup.Drain", "release-ready preparation")
                                  : drained.result;
        worldContext.BlockLevelRequests(false);
        return Core::RuntimeResult::Success();
    }
    auto drained = FinishWorldAttempt(true, gameInstance, assets);
    if (!drained.releaseReady)
        return drained.result ? Invalid("Startup.Drain", "release-ready preparation")
                              : drained.result;
    worldContext.SetContentRoot(startupRequest_);
    worldContext.WorldResult(startupRequest_.operation,
                             drained.result ? ContentOperationState::Succeeded
                                            : ContentOperationState::Failed,
                             drained.result.Code(), drained.result.Stage());
    worldContext.BlockLevelRequests(false);
    startup_.state = StartupState::Ready;
    startup_.code = drained.result.Code();
    diag.Record("Startup.Ready",
                drained.result ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure,
                drained.result ? nullptr : drained.result.Message().c_str(), true);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeLevelCoordinator::StepWorldTransition(
    IGameInstance& gameInstance, WorldContext& worldContext, Asset::AssetSessionService* assets,
    const Asset::ProjectContentDesc* startupContent, ObjectRuntime::ObjectTable& objectTable,
    const LevelCoordinatorDiagnostics& diag) {
    Core::RuntimeResult transition = [&]() {
        if (deferred_ && (startup_.state == StartupState::Preparing || worldDesired_))
            return AdvanceStartup(gameInstance, worldContext, assets, startupContent, objectTable,
                                  diag);
        auto result = worldContext.ApplyPendingTransition(gameInstance, objectTable.Control());
        return result ? worldContext.AdvanceLevels(gameInstance) : result;
    }();
    if (candidateWorld_) {
        if (worldContext.CandidateCommitCount() != candidateWorldCommit_) {
            if (worldDesired_)
                worldContext.WorldResult(worldDesired_->operation, ContentOperationState::Cancelled,
                                         Core::RuntimeResultCode::Cancelled);
            worldDesired_ = candidateWorld_;
            worldContext.BlockLevelRequests(true);
        } else {
            worldContext.WorldResult(candidateWorld_->operation, ContentOperationState::Cancelled,
                                     Core::RuntimeResultCode::Cancelled);
        }
        candidateWorld_.reset();
    }
    return transition;
}

Core::RuntimeResult RuntimeLevelCoordinator::CancelShutdownPreparations(
    IGameInstance* gameInstance, WorldContext& worldContext, Asset::AssetSessionService* assets) {
    if (deferred_ && gameInstance != nullptr &&
        (startup_.state == StartupState::Preparing || worldPreparationRetained_)) {
        auto drained = FinishWorldAttempt(false, *gameInstance, assets);
        if (!drained.releaseReady)
            return drained.result ? Invalid("World.Cancel", "release-ready preparation")
                                  : drained.result;
    }
    if (worldDesired_) {
        worldContext.WorldResult(worldDesired_->operation, ContentOperationState::Cancelled,
                                 Core::RuntimeResultCode::Cancelled);
        worldDesired_.reset();
    }
    if (candidateWorld_) {
        worldContext.WorldResult(candidateWorld_->operation, ContentOperationState::Cancelled,
                                 Core::RuntimeResultCode::Cancelled);
        candidateWorld_.reset();
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeLevelCoordinator::FinishRetainedPreparationOnRetry(
    IGameInstance& gameInstance, WorldContext& worldContext, Asset::AssetSessionService* assets) {
    if (!worldPreparationRetained_)
        return Core::RuntimeResult::Success();
    auto r = FinishWorldAttempt(worldFinishCommitted_, gameInstance, assets);
    if (!r.releaseReady)
        return r.result ? Invalid("Content.Retry", "release-ready preparation") : r.result;
    if (worldFinishCommitted_) {
        startup_.state = StartupState::Ready;
        startup_.code = r.result.Code();
        worldContext.SetContentRoot(startupRequest_);
        worldContext.WorldResult(startupRequest_.operation,
                                 r.result ? ContentOperationState::Succeeded
                                          : ContentOperationState::Failed,
                                 r.result.Code(), r.result.Stage());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeLevelCoordinator::RequestLevel(std::uint32_t slot, LevelTarget target,
                                                          LevelRequestReceipt& out,
                                                          SessionState sessionState,
                                                          WorldContext& worldContext) {
    if (sessionState != SessionState::Running)
        return Invalid("Level.Request", "a running session");
    return worldContext.RequestLevel(slot, target, out);
}

Core::RuntimeResult RuntimeLevelCoordinator::LevelStatus(std::uint32_t slot,
                                                         LevelOperationStatus& out,
                                                         const WorldContext& worldContext) const {
    return worldContext.LevelStatus(slot, out);
}

Core::RuntimeResult RuntimeLevelCoordinator::LevelStatus(ContentOperationId id,
                                                         LevelOperationStatus& out,
                                                         const WorldContext& worldContext) const {
    return worldContext.LevelStatus(id, out);
}

Core::RuntimeResult RuntimeLevelCoordinator::ValidateStreamAsset(
    Asset::AssetId asset, const Asset::ProjectContentDesc* startupContent) const {
    auto reject = [](Core::RuntimeResultCode code) {
        return Core::RuntimeResult::Failure(code, "Level.Asset",
                                            "Included Level-root asset required.",
                                            Core::RuntimeResultSeverity::Recoverable);
    };
    if (!asset.IsValid())
        return reject(Core::RuntimeResultCode::InvalidArgument);
    if (startup_.rootKind != ContentRootKind::LevelDocument || !startupContent)
        return reject(Core::RuntimeResultCode::Unsupported);
    for (const auto& file : startupContent->Files())
        if (file.payload.id == asset)
            return file.payload.kind == Asset::AssetKind::LevelDocument
                       ? Core::RuntimeResult::Success()
                       : reject(Core::RuntimeResultCode::InvalidArgument);
    return reject(Core::RuntimeResultCode::NotFound);
}

Core::RuntimeResult RuntimeLevelCoordinator::RequestStreamLevel(
    Asset::AssetId asset, LevelTarget target, LevelRequestReceipt& out, SessionState sessionState,
    WorldContext& worldContext, const Asset::ProjectContentDesc* startupContent) {
    if (sessionState != SessionState::Running)
        return Invalid("Level.Request", "a running session");
    if (auto r = ValidateStreamAsset(asset, startupContent); !r)
        return r;
    return worldContext.RequestStreamLevel(asset, target, out);
}

Core::RuntimeResult RuntimeLevelCoordinator::StreamLevelStatus(
    Asset::AssetId asset, LevelOperationStatus& out, const WorldContext& worldContext,
    const Asset::ProjectContentDesc* startupContent) const {
    if (!worldContext.CurrentWorld() && !worldContext.IsCandidate())
        return Invalid("Level.Status", "a published or candidate World");
    if (auto r = ValidateStreamAsset(asset, startupContent); !r)
        return r;
    return worldContext.StreamLevelStatus(asset, out);
}

Core::RuntimeResult RuntimeLevelCoordinator::LevelDescriptor(
    std::uint32_t slot, InitialLevelDesc& out, std::uint64_t& rank,
    const WorldContext& worldContext) const {
    return worldContext.LevelDescriptor(slot, out, rank);
}

} // namespace JetEngine::EngineRuntime
