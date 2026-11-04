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
    if (closing_) return Rejected("RequestOpenWorld", "A protected World is still closing.");
    if (!desc.IsUsable()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "RequestOpenWorld", "World descriptor is not usable.");
    }
    pendingRequest_ = std::move(desc);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WorldContext::ApplyPendingTransition(IGameInstance& gameInstance,
                                                       ObjectRuntime::ObjectControl objects) {
    if (closing_) return Rejected("WorldTransition", "Protected closing ownership is retained.");
    if (!pendingRequest_.has_value()) { return Core::RuntimeResult::Success(); }
    World::WorldDesc desc = std::move(*pendingRequest_);
    pendingRequest_.reset();
    lastCloseFailure_ = Core::RuntimeResult::Success();

    // Steps 1-3: end play on the current world, notify closing, destroy it.
    auto closed = CloseCurrentWorld(gameInstance, objects, WorldCloseReason::Replaced);
    if (!closed.result) return closed.result;
    if (!closed.releaseReady) return Rejected("World.Close", "Backing ownership is not release-ready.");

    // Step 4: create the replacement; the world generation advances only on
    // a successful open, so this candidate generation is provisional.
    // Own the candidate before any callback can retain a population binding.
    // It cannot fall out of a local unique_ptr on exception or unsafe close.
    Core::RuntimeResult opened = Core::RuntimeResult::Success();
    bool populationIssued = false;
    try {
        world_ = std::make_unique<World::World>(NextProcessWorldId(), generation_ + 1);
        published_ = false;
        const auto levels=gameInstance.InitialLevels();
        std::array<World::LevelId,16> groups{};
        if(levels.count){
            if(levels.count>16||!levels.levels[0].required){world_.reset();return Rejected("Startup.Levels","Invalid initial Level set.");}
            world_->DeferInitialPublication();groups[0]=world_->PersistentLevel();unsigned required=1;
            for(std::uint32_t i=1;i<levels.count;++i)if(levels.levels[i].required){
                if(++required>4){world_.reset();return Rejected("Startup.Levels","More than four required Levels.");}
                opened=world_->CreateLevel({},groups[i]);if(!opened){world_.reset();return opened;}
            }
        }
        if (assets_) {
            opened = assets_->OpenScope(assetScope_);
            if (!opened) { world_.reset(); return opened; }
            populationIssued = true;
            gameInstance.OnWorldAssetScope(assets_->Access(assetScope_));
        }
        populationIssued = true;
        opened = gameInstance.OnWorldOpening(*world_, desc);
        if(opened&&levels.count)opened=gameInstance.OnInitialLevelGroups(*world_,groups);
        if(opened&&levels.count)for(std::uint32_t i=0;i<levels.count;++i)if(levels.levels[i].required){opened=gameInstance.OnInitialLevelOpening(*world_,groups[i],i);if(!opened)break;}
        if(opened)opened=gameInstance.OnInitialPopulationPrepared(*world_);
        if (opened) opened = world_->BeginPlay();
        if (opened) {
            world_->UpdateTransforms();
            opened = gameInstance.OnWorldReady(*world_);
        }
        if (opened) {
            world_->UpdateTransforms();
            opened=gameInstance.OnInitialPopulationReady(*world_);
        }
        if(opened){
            world_->UpdateTransforms();
            for(std::uint32_t i=0;i<levels.count;++i)if(groups[i].IsValid()){opened=world_->PublishLevel(groups[i]);if(!opened)break;}
        }
        if(opened){
            generation_ = world_->Generation();
            published_ = true;
            return Core::RuntimeResult::Success();
        }
    } catch (...) {
        opened = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
            "World.Open", "Opening, native settlement or readiness threw.");
    }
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
    ObjectRuntime::ObjectControl objects, WorldCloseReason reason) {
    pendingRequest_.reset();
    if (!world_) return {};
    if (!closing_) {
        closing_ = true; published_ = false; closeReason_ = reason;
        cleanupReady_ = false; assetClosing_ = false;
        closeFailure_ = Core::RuntimeResult::Success();
        if (world_->Phase() == World::WorldPhase::Playing) world_->EndPlay();
    }
    auto remember = [this](const Core::RuntimeResult& result) {
        if (!result && closeFailure_) closeFailure_ = result;
    };
    if (assets_ && assetScope_.IsValid() && !assetClosing_) {
        auto begun = assets_->BeginCloseScope(assetScope_);
        remember(begun);
        if (!begun) return {closeFailure_, false};
        assetClosing_ = true;
    }
    auto scope = objects.OpenCloseScope();
    if (!scope.IsActive()) return {Rejected("World.Close", "Native close scope unavailable."), false};
    if (!cleanupReady_) {
        GameCleanupResult cleanup;
        try { cleanup = gameInstance.OnWorldClosingChecked(*world_, scope.CloseAccess(), closeReason_); }
        catch (...) {
            cleanup = {Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                "World.Close", "Checked cleanup threw; release safety is unknown."), false};
        }
        remember(cleanup.result);
        cleanupReady_ = cleanup.releaseReady;
    }
    scope.ExpireCloseAccess(); // expire callback copies even on retained close
    if (!cleanupReady_) return {closeFailure_ ? Rejected("World.Close", "Protected cleanup is incomplete.") : closeFailure_, false};
    if (!objects.FlushPendingDestroy()) return {Rejected("World.Close", "Native release could not run."), false};
    if (assets_ && assetScope_.IsValid()) {
        auto closed = assets_->CloseScope(assetScope_); remember(closed);
        if (!closed) return {closeFailure_, false};
    }
    auto result = closeFailure_;
    lastCloseFailure_ = result;
    world_.reset(); assetScope_ = {};
    closing_ = false; published_ = false; cleanupReady_ = false; assetClosing_ = false;
    closeFailure_ = Core::RuntimeResult::Success();
    return {result, true};
}

void WorldContext::TickCurrentWorld(const Application::FrameTime& time) {
    if (CurrentWorld()) { world_->Tick(time); }
}

void WorldContext::FlushCurrentWorldRelease() {
    if (CurrentWorld()) { world_->FlushPendingRelease(); }
}

void WorldContext::SettleCurrentWorldTransforms() {
    if (CurrentWorld()) { world_->UpdateTransforms(); }
}

} // namespace JetEngine::EngineRuntime
