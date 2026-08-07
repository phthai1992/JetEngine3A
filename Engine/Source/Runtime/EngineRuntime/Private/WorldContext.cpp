#include "WorldContext.h"

#include "FrameTime.h"

#include <utility>

namespace JetEngine::EngineRuntime {

Core::RuntimeResult WorldContext::RequestOpenWorld(World::WorldDesc desc) {
    if (!desc.IsUsable()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "RequestOpenWorld", "World descriptor is not usable.");
    }
    pendingRequest_ = std::move(desc);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WorldContext::ApplyPendingTransition(IGameInstance& gameInstance) {
    if (!pendingRequest_.has_value()) { return Core::RuntimeResult::Success(); }
    World::WorldDesc desc = std::move(*pendingRequest_);
    pendingRequest_.reset();

    // Steps 1-3: end play on the current world, notify closing, destroy it.
    CloseCurrentWorld(gameInstance);

    // Step 4: create the replacement; the world generation advances only on
    // a successful open, so this candidate generation is provisional.
    const World::WorldId id = nextWorldId_;
    nextWorldId_ = World::WorldId{nextWorldId_.Value() + 1};
    auto world = std::make_unique<World::World>(id, generation_ + 1);

    // Step 5: ask the play session to populate it.
    auto populate = gameInstance.OnWorldOpening(*world, desc);
    if (!populate) {
        // The world never began play; it is destroyed but not ended.
        gameInstance.OnWorldClosing(*world);
        return populate;
    }

    // Step 6: begin play.
    auto beginPlay = world->BeginPlay();
    if (!beginPlay) {
        world->EndPlay();
        gameInstance.OnWorldClosing(*world);
        return beginPlay;
    }

    generation_ = world->Generation();
    world_ = std::move(world);
    return Core::RuntimeResult::Success();
}

void WorldContext::CloseCurrentWorld(IGameInstance& gameInstance) noexcept {
    if (!world_) { return; }
    world_->EndPlay();
    gameInstance.OnWorldClosing(*world_);
    world_.reset();
}

void WorldContext::TickCurrentWorld(const Application::FrameTime& time) {
    if (world_) { world_->Tick(time); }
}

void WorldContext::FlushCurrentWorldRelease() {
    if (world_) { world_->FlushPendingRelease(); }
}

} // namespace JetEngine::EngineRuntime
