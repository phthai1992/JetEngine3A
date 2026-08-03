#include "World.h"

namespace JetEngine::GameFramework {

World::World(WorldId id) noexcept : id_(id) {}

void World::BeginPlay() noexcept {
    isPlaying_ = true;
}

void World::EndPlay() noexcept {
    isPlaying_ = false;
}

} // namespace JetEngine::GameFramework
