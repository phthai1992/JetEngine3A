#include "World.h"

#include "FrameTime.h"

namespace JetEngine::World {

World::World(WorldId id, WorldGeneration generation) noexcept
    : id_(id), generation_(generation) {}

Core::RuntimeResult World::BeginPlay() {
    phase_ = WorldPhase::Playing;
    timeSeconds_ = 0.0;
    return Core::RuntimeResult::Success();
}

void World::Tick(const Application::FrameTime& time) {
    timeSeconds_ += time.deltaSeconds;
}

void World::RequestRelease(ReleaseToken token) {
    if (released_.find(token) != released_.end()) { return; }
    pendingRelease_.insert(token);
}

bool World::WasReleased(ReleaseToken token) const noexcept {
    return released_.find(token) != released_.end();
}

std::size_t World::PendingReleaseCount() const noexcept { return pendingRelease_.size(); }

void World::FlushPendingRelease() {
    for (ReleaseToken token : pendingRelease_) { released_.insert(token); }
    pendingRelease_.clear();
}

void World::EndPlay() noexcept { phase_ = WorldPhase::EndingPlay; }

} // namespace JetEngine::World
