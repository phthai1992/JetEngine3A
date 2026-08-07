#include "TestFramework.h"

#include "FrameTime.h"
#include "World.h"

namespace JetEngine::World {

// Test-only access point to World's engine-only lifecycle operations. See the
// friend declaration and comment on World in World/Public/World.h.
struct WorldTestAccess final {
    static Core::RuntimeResult BeginPlay(World& world) { return world.BeginPlay(); }
    static void Tick(World& world, const Application::FrameTime& time) { world.Tick(time); }
    static void FlushPendingRelease(World& world) { world.FlushPendingRelease(); }
    static void EndPlay(World& world) noexcept { world.EndPlay(); }
};

} // namespace JetEngine::World

namespace {

using namespace JetEngine;

JET_TEST("World begins play only after population and ends play before any release") {
    World::World world(World::WorldId{1}, 1);
    JET_CHECK(world.Phase() == World::WorldPhase::Created);
    JET_CHECK(world.Id() == World::WorldId{1});
    JET_CHECK(world.Generation() == 1);

    // Population happens while the world is Created, before begin-play.
    JET_CHECK(World::WorldTestAccess::BeginPlay(world));
    JET_CHECK(world.Phase() == World::WorldPhase::Playing);

    Application::FrameTime time{};
    time.deltaSeconds = 0.5;
    World::WorldTestAccess::Tick(world, time);
    JET_CHECK(world.TimeSeconds() == 0.5);

    world.RequestRelease(42);
    JET_CHECK(world.PendingReleaseCount() == 1);
    JET_CHECK(!world.WasReleased(42));

    World::WorldTestAccess::EndPlay(world);
    JET_CHECK(world.Phase() == World::WorldPhase::EndingPlay);
    // End-play precedes any release: the request is still only pending.
    JET_CHECK(!world.WasReleased(42));
    JET_CHECK(world.PendingReleaseCount() == 1);

    World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(world.WasReleased(42));
    JET_CHECK(world.PendingReleaseCount() == 0);
}

JET_TEST("A release requested twice in one frame for the same object is a safe no-op") {
    World::World world(World::WorldId{2}, 1);
    JET_CHECK(World::WorldTestAccess::BeginPlay(world));

    world.RequestRelease(7);
    world.RequestRelease(7);
    JET_CHECK(world.PendingReleaseCount() == 1);

    World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(world.WasReleased(7));

    // Requesting release again after it already happened is a safe no-op.
    world.RequestRelease(7);
    JET_CHECK(world.PendingReleaseCount() == 0);
    JET_CHECK(world.WasReleased(7));
}

JET_TEST("A World never returns to an earlier phase") {
    World::World world(World::WorldId{3}, 1);
    JET_CHECK(World::WorldTestAccess::BeginPlay(world));
    JET_CHECK(world.Phase() == World::WorldPhase::Playing);
    World::WorldTestAccess::EndPlay(world);
    JET_CHECK(world.Phase() == World::WorldPhase::EndingPlay);
}

} // namespace
