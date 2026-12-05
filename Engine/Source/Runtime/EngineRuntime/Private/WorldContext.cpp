#include "WorldContext.h"

#include "FrameTime.h"

#include <utility>

namespace JetEngine::EngineRuntime {
namespace {

// Process-wide, not per-WorldContext: a World's identity must stay unique
// even across a full engine-session reset, which destroys the owning
// WorldContext and EngineRuntime and constructs new ones (see the Windows
// device-reset session restart in Docs/Architecture/04-runtime-lifecycle.md).
// Single-threaded by design, so a plain static is sufficient -- see the
// threading policy in the same document.
World::WorldId NextProcessWorldId() {
    static std::uint64_t nextValue = 1;
    return World::WorldId{nextValue++};
}

Core::RuntimeResult Rejected(const char* stage, const char* message) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition, stage, message);
}

} // namespace

Core::RuntimeResult WorldContext::RequestOpenWorld(World::WorldDesc desc) {
    if (closing_ || unsafeLevel_)
        return Rejected("RequestOpenWorld", "A protected World is still closing.");
    if (!desc.IsUsable()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "RequestOpenWorld", "World descriptor is not usable.");
    }
    pendingRequest_ = std::move(desc);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult
WorldContext::ValidatePreparedOpening(IGameInstance& game,
                                      const ContentOpeningRequest& request) const {
    if (request.rootKind == ContentRootKind::WorldDocument)
        return Core::RuntimeResult::Success();
    auto* prep = game.QueryLevelPreparationHost();
    const auto set = prep != nullptr ? prep->InitialLevels() : InitialLevelSet{};
    auto invalid = []() {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::DataInvalid, "Startup.LevelRoot",
            "Invalid qualified main/initial Level set.", Core::RuntimeResultSeverity::Recoverable);
    };
    if (!request.IsValid() || !set.count || set.count > 16 || !set.levels[0].required ||
        set.levels[0].asset != request.level)
        return invalid();
    unsigned required = 0;
    for (std::uint32_t i = 0; i < set.count; ++i) {
        if (!set.levels[i].asset.IsValid())
            return invalid();
        if (set.levels[i].required && ++required > 4)
            return invalid();
        for (std::uint32_t j = 0; j < i; ++j)
            if (set.levels[i].asset == set.levels[j].asset)
                return invalid();
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WorldContext::ApplyPendingTransition(IGameInstance& gameInstance,
                                                         ObjectRuntime::ObjectControl objects) {
    if (closing_)
        return Rejected("WorldTransition", "Protected closing ownership is retained.");
    if (!pendingRequest_.has_value()) {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc desc = std::move(*pendingRequest_);
    pendingRequest_.reset();
    lastCloseFailure_ = Core::RuntimeResult::Success();

    // Steps 1-3: end play on the current world, notify closing, destroy it.
    const bool hadWorld = bool(world_);
    auto closed = CloseCurrentWorld(gameInstance, objects, WorldCloseReason::Replaced);
    if (hadWorld && closed.releaseReady && openingOperation_.IsValid())
        levels_.Checkpoint(openingOperation_, "World.OldClosed");
    if (!closed.result)
        return closed.result;
    if (!closed.releaseReady)
        return Rejected("World.Close", "Backing ownership is not release-ready.");

    // Step 4: create the replacement; the world generation advances only on
    // a successful open, so this candidate generation is provisional.
    // Own the candidate before any callback can retain a population binding.
    // It cannot fall out of a local unique_ptr on exception or unsafe close.
    Core::RuntimeResult opened = Core::RuntimeResult::Success();
    bool populationIssued = false;
    try {
        world_ = std::make_unique<World::World>(NextProcessWorldId(), generation_ + 1);
        published_ = false;
        auto* prep = gameInstance.QueryLevelPreparationHost();
        auto* additive = gameInstance.QueryAdditiveLevelHost();
        const auto levels = prep != nullptr ? prep->InitialLevels() : InitialLevelSet{};
        std::array<World::LevelId, 16> groups{};
        if (levels.count) {
            if (levels.count > 16 || !levels.levels[0].required) {
                world_.reset();
                return Rejected("Startup.Levels", "Invalid initial Level set.");
            }
            world_->DeferInitialPublication();
            groups[0] = world_->PersistentLevel();
            unsigned required = 1;
            for (std::uint32_t i = 1; i < levels.count; ++i)
                if (levels.levels[i].required) {
                    if (++required > 4) {
                        world_.reset();
                        return Rejected("Startup.Levels", "More than four required Levels.");
                    }
                    opened = world_->CreateLevel({}, groups[i]);
                    if (!opened) {
                        world_.reset();
                        return opened;
                    }
                }
        }
        levels_.Reset(operationDomain_, world_->Id().Value(), levels, groups,
                      contentRootKind_ == ContentRootKind::LevelDocument);
        candidate_ = true;
        Asset::AssetAccess worldAssets{};
        if (assets_) {
            opened = assets_->OpenScope(assetScope_);
            if (!opened) {
                world_.reset();
                return opened;
            }
            for (std::uint32_t i = 1; i < levels.count; ++i)
                if (groups[i].IsValid()) {
                    opened = assets_->OpenScope(levels_.slots[i].scope);
                    if (!opened)
                        break;
                }
            if (!opened) {
                (void)CloseCurrentWorld(gameInstance, objects, WorldCloseReason::StartupFailed);
                return opened;
            }
            worldAssets = assets_->Access(assetScope_);
        }
        populationIssued = true;
        opened = gameInstance.OnWorldOpening(*world_, desc, worldAssets);
        if (opened && assets_ && additive != nullptr) {
            additive->OnLevelAssetScope(world_->PersistentLevel(), assets_->Access(assetScope_));
            for (std::uint32_t i = 1; i < levels.count; ++i)
                if (groups[i].IsValid())
                    additive->OnLevelAssetScope(groups[i],
                                                assets_->Access(levels_.slots[i].scope));
        }
        if (opened && levels.count && prep != nullptr)
            opened = prep->OnInitialLevelGroups(*world_, groups);
        if (opened && levels.count) {
            if (prep == nullptr) {
                opened = Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                                      "Game.LevelOpening",
                                                      "No initial level adapter.",
                                                      Core::RuntimeResultSeverity::Recoverable);
            } else {
                for (std::uint32_t i = 0; i < levels.count; ++i)
                    if (levels.levels[i].required) {
                        opened = prep->OnInitialLevelOpening(*world_, groups[i], i);
                        if (!opened)
                            break;
                    }
            }
        }
        if (opened && prep != nullptr)
            opened = prep->OnInitialPopulationPrepared(*world_);
        if (opened)
            opened = world_->BeginPlay();
        if (opened) {
            world_->UpdateTransforms();
            opened = gameInstance.OnWorldReady(*world_);
        }
        if (opened && prep != nullptr) {
            world_->UpdateTransforms();
            opened = prep->OnInitialPopulationReady(*world_);
        }
        if (opened) {
            world_->UpdateTransforms();
            for (std::uint32_t i = 0; i < levels.count; ++i)
                if (groups[i].IsValid()) {
                    opened = world_->PublishLevel(groups[i]);
                    if (!opened)
                        break;
                }
        }
        if (opened) {
            generation_ = world_->Generation();
            published_ = true;
            candidate_ = false;
            ++candidateCommits_;
            levels_.CommitStaged();
            if (subsystems_ != nullptr) {
                subsystems_->NotifyWorldOpened(*world_);
                subsystemsNotified_ = true;
            }
            return Core::RuntimeResult::Success();
        }
    } catch (...) {
        opened = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "World.Open",
                                              "Opening, native settlement or readiness threw.");
    }
    candidate_ = false;
    levels_.DiscardStaged();
    pendingRequest_.reset(); // candidate-origin requests cannot survive rollback
    if (populationIssued) {
        (void)CloseCurrentWorld(gameInstance, objects, WorldCloseReason::StartupFailed);
    } else {
        world_.reset();
    }
    pendingRequest_.reset();
    return opened; // preserve the opening error over secondary cleanup errors
}

GameCleanupResult WorldContext::CloseCurrentWorld(IGameInstance& gameInstance,
                                                  ObjectRuntime::ObjectControl objects,
                                                  WorldCloseReason reason) {
    pendingRequest_.reset();
    if (!world_)
        return {};
    if (!closing_) {
        closing_ = true;
        published_ = false;
        closeReason_ = reason;
        cleanupReady_ = false;
        assetClosing_ = false;
        closeFailure_ = Core::RuntimeResult::Success();
        if (subsystemsNotified_ && subsystems_ != nullptr) {
            subsystems_->NotifyWorldClosing(*world_);
            subsystemsNotified_ = false;
        }
        if (world_->Phase() == World::WorldPhase::Playing)
            world_->EndPlay();
    }
    auto cancelled = CancelPreparations(gameInstance);
    if (!cancelled.releaseReady)
        return cancelled;
    auto remember = [this](const Core::RuntimeResult& result) {
        if (!result && closeFailure_)
            closeFailure_ = result;
    };
    if (assets_ && assetScope_.IsValid() && !assetClosing_) {
        auto begun = assets_->BeginCloseScope(assetScope_);
        remember(begun);
        if (!begun)
            return {closeFailure_, false};
        assetClosing_ = true;
    }
    auto scope = objects.OpenCloseScope();
    if (!scope.IsActive())
        return {Rejected("World.Close", "Native close scope unavailable."), false};
    if (!cleanupReady_) {
        GameCleanupResult cleanup;
        try {
            cleanup =
                gameInstance.OnWorldClosing(*world_, scope.CloseAccess(), closeReason_);
        } catch (...) {
            cleanup = {
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "World.Close",
                                             "Checked cleanup threw; release safety is unknown."),
                false};
        }
        remember(cleanup.result);
        cleanupReady_ = cleanup.releaseReady;
    }
    scope.ExpireCloseAccess(); // expire callback copies even on retained close
    if (!cleanupReady_)
        return {closeFailure_ ? Rejected("World.Close", "Protected cleanup is incomplete.")
                              : closeFailure_,
                false};
    if (!objects.FlushPendingDestroy())
        return {Rejected("World.Close", "Native release could not run."), false};
    for (auto& level : levels_.slots)
        if (assets_ && level.scope.IsValid()) {
            auto closed = assets_->CloseScope(level.scope);
            remember(closed);
            if (!closed)
                return {closeFailure_, false};
            level.scope = {};
        }
    if (assets_ && assetScope_.IsValid()) {
        auto closed = assets_->CloseScope(assetScope_);
        remember(closed);
        if (!closed)
            return {closeFailure_, false};
    }
    auto result = closeFailure_;
    lastCloseFailure_ = result;
    world_.reset();
    assetScope_ = {};
    closing_ = false;
    published_ = false;
    cleanupReady_ = false;
    assetClosing_ = false;
    unsafeLevel_ = candidate_ = false;
    levels_.Reset(operationDomain_, 0, {}, {});
    closeFailure_ = Core::RuntimeResult::Success();
    return {result, true};
}

void WorldContext::TickCurrentWorld(const Application::FrameTime& time) {
    if (CurrentWorld()) {
        world_->Tick(time);
    }
}

void WorldContext::FlushCurrentWorldRelease() {
    if (CurrentWorld()) {
        world_->FlushPendingRelease();
    }
}

void WorldContext::SettleCurrentWorldTransforms() {
    if (CurrentWorld()) {
        world_->UpdateTransforms();
    }
}

Core::RuntimeResult WorldContext::RequestLevel(std::uint32_t slot, LevelTarget target,
                                               LevelRequestReceipt& out) {
    if (candidate_ && !unsafeLevel_)
        return levels_.StageRequest(slot, target, out);
    if (travel_ || pendingRequest_ || unsafeLevel_)
        return Rejected("Level.Request", "No published World request seat.");
    if (!CurrentWorld())
        return Rejected("Level.Request", "No published World request seat.");
    return levels_.Request(slot, target, out);
}
Core::RuntimeResult WorldContext::RequestStreamLevel(Asset::AssetId asset, LevelTarget target,
                                                     LevelRequestReceipt& out) {
    if (candidate_ && !unsafeLevel_)
        return levels_.RequestAsset(asset, target, out, true);
    if (travel_ || pendingRequest_ || unsafeLevel_ || !CurrentWorld())
        return Rejected("Level.Request", "No published World request seat.");
    return levels_.RequestAsset(asset, target, out);
}
Core::RuntimeResult WorldContext::LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out,
                                                  std::uint64_t& rank) const {
    if (slot >= levels_.declarations.count || !levels_.declarations.levels[slot].asset.IsValid())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "Level.Descriptor",
                                            "No admitted Level.",
                                            Core::RuntimeResultSeverity::Recoverable);
    out = levels_.declarations.levels[slot];
    rank = levels_.slots[slot].rank;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult WorldContext::AdvanceLevelSlotPreparation(std::uint32_t index,
                                                              ILevelPreparationHost* prep,
                                                              IAdditiveLevelHost* additive,
                                                              bool& outReadyToActivate) {
    outReadyToActivate = false;
    auto& s = levels_.slots[index];
    if (s.closing)
        return Core::RuntimeResult::Success();
    auto cancelPrep = [&](ContentOperationId id) -> GameCleanupResult {
        return prep != nullptr ? prep->CancelLevelPreparation(id) : GameCleanupResult{};
    };
    auto fail = [&](Core::RuntimeResult r) {
        s.actual = LevelActualState::Failed;
        levels_.Finish(s.running >= 0 ? s.running : s.desired, ContentOperationState::Failed,
                       r.Code(), r.Stage());
        s.running = -1;
    };
    if (s.preparation.IsValid() &&
        (s.cancelling || (s.running >= 0 && s.running != s.desired) ||
         (levels_.Pending(s.desired) && s.target == LevelTarget::Unloaded))) {
        s.cancelling = true;
        auto cancelled = cancelPrep(s.preparation);
        if (!cancelled.releaseReady) {
            s.actual = LevelActualState::Unloading;
            if (!cancelled.result) {
                unsafeLevel_ = true;
                return cancelled.result;
            }
            return Core::RuntimeResult::Success();
        }
        if (assets_ && s.scope.IsValid()) {
            auto r = assets_->CloseScope(s.scope);
            if (!r) {
                unsafeLevel_ = true;
                return r;
            }
            s.scope = {};
        }
        levels_.Finish(s.running, ContentOperationState::Cancelled,
                       Core::RuntimeResultCode::Cancelled);
        s.running = -1;
        s.preparation = {};
        s.cancelling = false;
        s.actual = LevelActualState::Unloaded;
    }
    if (!levels_.Pending(s.desired))
        return Core::RuntimeResult::Success();
    auto& operation = levels_.operations[s.desired];
    if (operation.target == LevelTarget::Unloaded) {
        s.running = s.desired;
        if (!s.instance.IsValid()) {
            s.actual = LevelActualState::Unloaded;
            levels_.Finish(s.running, ContentOperationState::Succeeded);
            s.running = -1;
            return Core::RuntimeResult::Success();
        }
        auto closed = world_->BeginLevelClose(s.instance);
        if (!closed) {
            fail(closed);
            return Core::RuntimeResult::Success();
        }
        s.closing = true;
        s.actual = LevelActualState::Unloading;
        GameCleanupResult cleanup =
            additive == nullptr
                ? GameCleanupResult{Core::RuntimeResult::Failure(
                                        Core::RuntimeResultCode::Unsupported, "Game.LevelClosing",
                                        "No Level cleanup adapter.",
                                        Core::RuntimeResultSeverity::Recoverable),
                                    false}
                : additive->OnLevelClosingChecked(*world_, s.instance, false);
        s.cleanupReady = cleanup.releaseReady;
        s.failure = cleanup.result.Code();
        if (!cleanup.releaseReady) {
            unsafeLevel_ = true;
            return Rejected("Level.Close", "Uncertified selective cleanup.");
        }
        return Core::RuntimeResult::Success();
    }
    if (s.actual == LevelActualState::Active) {
        levels_.Finish(s.desired, ContentOperationState::Succeeded);
        return Core::RuntimeResult::Success();
    }
    if (s.running < 0) {
        if (!s.preparation.IsValid()) {
            unsigned retained = 0;
            for (const auto& other : levels_.slots)
                if (other.preparation.IsValid())
                    ++retained;
            if (retained >= 4)
                return Core::RuntimeResult::Success();
            if (assets_) {
                auto opened = assets_->OpenScope(s.scope);
                if (!opened) {
                    fail(opened);
                    return Core::RuntimeResult::Success();
                }
            }
            s.preparation = operation.operation;
            s.actual = LevelActualState::Loading;
        }
        s.running = s.desired;
        operation.state = ContentOperationState::Running;
    }
    LevelPreparationRequest request;
    request.operation = s.preparation;
    request.rootKind = contentRootKind_;
    request.world =
        contentRootKind_ == ContentRootKind::LevelDocument
            ? Asset::AssetId{}
            : (contentWorld_.IsValid()
                   ? contentWorld_
                   : (prep != nullptr ? prep->StartupContent().world : Asset::AssetId{}));
    request.level = levels_.declarations.levels[index].asset;
    request.target = operation.target;
    LevelOperationStatus status;
    status.operation = request.operation;
    status.actual = s.actual;
    Core::RuntimeResult prepared = Core::RuntimeResult::Success();
    try {
        if (s.actual != LevelActualState::Loaded) {
            if (additive == nullptr) {
                prepared = Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::Unsupported, "Game.LevelPrepare",
                    "No Level preparation adapter.", Core::RuntimeResultSeverity::Recoverable);
            } else {
                prepared = additive->AdvanceLevelPreparation(
                    request, assets_ ? assets_->Access(s.scope) : Asset::AssetAccess{}, status);
            }
        }
    } catch (...) {
        prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Level.Prepare", "Preparation threw.",
                                                Core::RuntimeResultSeverity::Recoverable);
    }
    if (prepared &&
        (status.operation != request.operation ||
         (status.actual != LevelActualState::Loading && status.actual != LevelActualState::Loaded)))
        prepared =
            Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Level.Prepare",
                                         "Mismatched operation or preparation state.",
                                         Core::RuntimeResultSeverity::Recoverable);
    if (prepared && prep != nullptr)
        prepared = ValidateContentMemory(prep->ContentMemory());
    if (!prepared) {
        auto released = cancelPrep(request.operation);
        if (!released.releaseReady) {
            unsafeLevel_ = true;
            return Rejected("Level.Prepare", "Failed preparation retained ownership.");
        }
        if (assets_ && s.scope.IsValid()) {
            auto closed = assets_->CloseScope(s.scope);
            if (!closed) {
                unsafeLevel_ = true;
                return closed;
            }
            s.scope = {};
        }
        s.preparation = {};
        fail(prepared);
        return Core::RuntimeResult::Success();
    }
    if (status.actual != LevelActualState::Loaded)
        return Core::RuntimeResult::Success();
    if (s.actual != LevelActualState::Loaded)
        levels_.Checkpoint(operation.operation, "Level.Prepared");
    s.actual = LevelActualState::Loaded;
    if (operation.target == LevelTarget::Loaded) {
        levels_.Finish(s.running, ContentOperationState::Succeeded);
        s.running = -1;
        return Core::RuntimeResult::Success();
    }
    outReadyToActivate = true;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WorldContext::ActivatePreparedLevelSlot(std::uint32_t index,
                                                            ILevelPreparationHost* prep,
                                                            IAdditiveLevelHost* additive) {
    auto& s = levels_.slots[index];
    const auto prepOperation = s.preparation;
    s.actual = LevelActualState::Activating;
    Core::RuntimeResult prepared = world_->CreateLevel({}, s.instance);
    candidate_ = true;
    if (prepared)
        try {
            if (additive == nullptr) {
                prepared = Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::Unsupported, "Game.LevelOpening",
                    "No additive level adapter.", Core::RuntimeResultSeverity::Recoverable);
            } else {
                if (assets_)
                    additive->OnLevelAssetScope(s.instance, assets_->Access(s.scope));
                prepared = additive->OnAdditiveLevelOpening(*world_, s.instance, index);
                if (prepared) {
                    world_->UpdateTransforms();
                    prepared = additive->OnAdditiveLevelReady(*world_, s.instance);
                }
                if (prepared) {
                    world_->UpdateTransforms();
                    prepared = world_->PublishLevel(s.instance);
                }
            }
        } catch (...) {
            prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Level.Activate", "Additive activation threw.",
                                                    Core::RuntimeResultSeverity::Recoverable);
        }
    candidate_ = false;
    auto released =
        prep != nullptr ? prep->CancelLevelPreparation(prepOperation) : GameCleanupResult{};
    if (!released.releaseReady) {
        levels_.DiscardStaged();
        unsafeLevel_ = true;
        return Rejected("Level.Activate", "Prepared storage is retained.");
    }
    s.preparation = {};
    if (prepared && !released.result)
        prepared = released.result;
    if (!prepared) {
        levels_.DiscardStaged();
        s.failure = prepared.Code();
        if (!s.instance.IsValid()) {
            if (assets_ && s.scope.IsValid()) {
                (void)assets_->CloseScope(s.scope);
                s.scope = {};
            }
            s.preparation = {};
            s.actual = LevelActualState::Failed;
            levels_.Finish(s.running >= 0 ? s.running : s.desired, ContentOperationState::Failed,
                           prepared.Code(), prepared.Stage());
            s.running = -1;
            return Core::RuntimeResult::Success();
        }
        auto closing = world_->BeginLevelClose(s.instance);
        if (!closing) {
            unsafeLevel_ = true;
            return closing;
        }
        s.closing = true;
        s.actual = LevelActualState::Unloading;
        GameCleanupResult cleanup =
            additive == nullptr
                ? GameCleanupResult{Core::RuntimeResult::Failure(
                                        Core::RuntimeResultCode::Unsupported, "Game.LevelClosing",
                                        "No Level cleanup adapter.",
                                        Core::RuntimeResultSeverity::Recoverable),
                                    false}
                : additive->OnLevelClosingChecked(*world_, s.instance, true);
        s.cleanupReady = cleanup.releaseReady;
        if (!cleanup.releaseReady) {
            unsafeLevel_ = true;
            return Rejected("Level.Rollback", "Candidate cleanup is retained.");
        }
        return Core::RuntimeResult::Success();
    }
    s.actual = LevelActualState::Active;
    levels_.Finish(s.running, ContentOperationState::Succeeded);
    s.running = -1;
    ++candidateCommits_;
    levels_.CommitStaged();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WorldContext::AdvanceLevels(IGameInstance& game) try {
    if (unsafeLevel_)
        return Rejected("Level.Cleanup", "Uncertified Level cleanup retains ownership.");
    if (!CurrentWorld() || pendingRequest_)
        return Core::RuntimeResult::Success();
    auto* prep = game.QueryLevelPreparationHost();
    auto* additive = game.QueryAdditiveLevelHost();
    world_->CommitLevelVisibility();
    bool activated = false;
    for (std::uint32_t n = 0; n < levels_.declarations.count; ++n) {
        const auto index = levels_.Next();
        bool readyToActivate = false;
        auto step = AdvanceLevelSlotPreparation(index, prep, additive, readyToActivate);
        if (!step)
            return step;
        if (!readyToActivate || activated)
            continue;
        activated = true;
        auto act = ActivatePreparedLevelSlot(index, prep, additive);
        if (!act)
            return act;
        if (levels_.slots[index].actual == LevelActualState::Active ||
            levels_.slots[index].closing)
            break; // cursor already points beyond the committed or rolled-back slot
    }
    levels_.ReclaimDrained();
    return Core::RuntimeResult::Success();
} catch (...) {
    candidate_ = false;
    levels_.DiscardStaged();
    unsafeLevel_ = true;
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Level.Transition",
                                        "Uncertified native/provider exception retains ownership.");
}
Core::RuntimeResult WorldContext::ReleaseLevels(IGameInstance& game) try {
    if (unsafeLevel_)
        return Rejected("Level.Release", "Uncertified ownership blocks native apply.");
    auto* additive = game.QueryAdditiveLevelHost();
    for (std::uint32_t i = 0; i < levels_.declarations.count; ++i) {
        auto& s = levels_.slots[i];
        if (!s.closing)
            continue;
        auto released = additive != nullptr ? additive->OnLevelReleaseChecked(*world_, s.instance)
                                            : GameCleanupResult{};
        if (!released.releaseReady) {
            unsafeLevel_ = true;
            return Rejected("Level.Release", "Managed/native members remain.");
        }
        if (s.failure == Core::RuntimeResultCode::Success && !released.result)
            s.failure = released.result.Code();
        if (assets_ && s.scope.IsValid()) {
            auto closed = assets_->CloseScope(s.scope);
            if (!closed) {
                unsafeLevel_ = true;
                return closed;
            }
            s.scope = {};
        }
        auto closed = world_->ReleaseLevel(s.instance);
        if (!closed) {
            unsafeLevel_ = true;
            return closed;
        }
        s.actual = s.failure == Core::RuntimeResultCode::Success ? LevelActualState::Unloaded
                                                                 : LevelActualState::Failed;
        levels_.Finish(s.running,
                       s.failure == Core::RuntimeResultCode::Success
                           ? ContentOperationState::Succeeded
                           : ContentOperationState::Failed,
                       s.failure);
        s.instance = {};
        s.closing = s.cleanupReady = s.scopeClosing = false;
        s.running = -1;
        s.failure = Core::RuntimeResultCode::Success;
    }
    levels_.ReclaimDrained();
    return Core::RuntimeResult::Success();
} catch (...) {
    unsafeLevel_ = true;
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Level.Release",
                                        "Native/provider release threw; ownership is retained.");
}

GameCleanupResult WorldContext::CancelPreparations(IGameInstance& game) try {
    levels_.DiscardStaged();
    auto* prep = game.QueryLevelPreparationHost();
    for (auto& s : levels_.slots) {
        if (s.closing)
            continue; // admitted populations close through the checked population path
        if (s.preparation.IsValid()) {
            s.cancelling = true;
            auto released = prep != nullptr ? prep->CancelLevelPreparation(s.preparation)
                                            : GameCleanupResult{};
            if (!released.releaseReady) {
                s.actual = LevelActualState::Unloading;
                return released;
            }
            levels_.Finish(s.running, ContentOperationState::Cancelled,
                           Core::RuntimeResultCode::Cancelled);
            s.running = -1;
            s.preparation = {};
            s.cancelling = false;
        }
        if (levels_.Pending(s.desired))
            levels_.Finish(s.desired, ContentOperationState::Cancelled,
                           Core::RuntimeResultCode::Cancelled);
        if (s.actual != LevelActualState::Active) {
            if (assets_ && s.scope.IsValid()) {
                auto closed = assets_->CloseScope(s.scope);
                if (!closed)
                    return {closed, false};
                s.scope = {};
            }
            s.actual = LevelActualState::Unloaded;
        }
    }
    return {};
} catch (...) {
    return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Level.Cancel",
                                         "Provider cancellation threw."),
            false};
}
Core::RuntimeResult WorldContext::RetryLevels(IGameInstance& game,
                                              ObjectRuntime::ObjectControl objects) try {
    if (!unsafeLevel_)
        return Core::RuntimeResult::Success();
    auto* prep = game.QueryLevelPreparationHost();
    auto* additive = game.QueryAdditiveLevelHost();
    auto closeLevelChecked = [&](World::LevelId id, bool failed) -> GameCleanupResult {
        if (additive == nullptr) {
            return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                                 "Game.LevelClosing", "No Level cleanup adapter.",
                                                 Core::RuntimeResultSeverity::Recoverable),
                    false};
        }
        return additive->OnLevelClosingChecked(*world_, id, failed);
    };
    for (auto& s : levels_.slots) {
        if (s.closing && !s.cleanupReady) {
            auto r = closeLevelChecked(s.instance, s.failure != Core::RuntimeResultCode::Success);
            s.cleanupReady = r.releaseReady;
            if (!r.releaseReady)
                return r.result ? Rejected("Level.Retry", "Cleanup remains uncertified.")
                                : r.result;
            if (s.failure == Core::RuntimeResultCode::Success && !r.result)
                s.failure = r.result.Code();
        }
        if (!s.closing && s.preparation.IsValid()) {
            auto r = prep != nullptr ? prep->CancelLevelPreparation(s.preparation)
                                     : GameCleanupResult{};
            if (!r.releaseReady)
                return r.result ? Rejected("Level.Retry", "Cancellation remains uncertified.")
                                : r.result;
            s.preparation = {};
            s.cancelling = false;
            if (s.instance.IsValid()) {
                // A published candidate whose plan release was retained must
                // roll back before any ordinary frame can observe it.
                (void)world_->BeginLevelClose(s.instance);
                s.closing = true;
                s.failure = Core::RuntimeResultCode::GameFailure;
                auto close = closeLevelChecked(s.instance, true);
                s.cleanupReady = close.releaseReady;
                if (!close.releaseReady)
                    return Rejected("Level.Retry", "Candidate rollback remains uncertified.");
            } else {
                if (assets_ && s.scope.IsValid()) {
                    auto closed = assets_->CloseScope(s.scope);
                    if (!closed)
                        return closed;
                    s.scope = {};
                }
                s.actual = LevelActualState::Failed;
                levels_.Finish(s.running, ContentOperationState::Failed,
                               Core::RuntimeResultCode::GameFailure);
                s.running = -1;
            }
        }
    }
    auto apply = objects.OpenApplyScope();
    if (!apply.IsActive())
        return Rejected("Level.Retry", "Apply scope unavailable.");
    if (!objects.FlushPendingDestroy())
        return Rejected("Level.Retry", "Native release unavailable.");
    world_->FlushPendingRelease();
    world_->UpdateTransforms();
    unsafeLevel_ = false;
    return ReleaseLevels(game);
} catch (...) {
    unsafeLevel_ = true;
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Level.Retry",
                                        "Cleanup threw; ownership remains retained.");
}

} // namespace JetEngine::EngineRuntime
