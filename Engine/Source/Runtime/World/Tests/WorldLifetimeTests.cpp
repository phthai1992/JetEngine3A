#include "TestFramework.h"

#include "FrameTime.h"
#include "World.h"
#include "WorldTestAccess.h"

namespace {

using namespace JetEngine;

JET_TEST("World begins play only after population and ends play before any release") {
    World::World world(World::WorldId{1}, 1);
    JET_CHECK(world.Phase() == World::WorldPhase::Created);
    JET_CHECK(world.Id() == World::WorldId{1});
    JET_CHECK(world.Generation() == 1);

    // Population happens while the world is Created, before begin-play.
    const World::EntityId populated = world.CreateEntity();
    JET_CHECK(populated.IsValid());
    JET_CHECK(world.AliveEntityCount() == 1);

    JET_CHECK(World::WorldTestAccess::BeginPlay(world));
    JET_CHECK(world.Phase() == World::WorldPhase::Playing);

    Application::FrameTime time{};
    time.deltaSeconds = 0.5;
    World::WorldTestAccess::Tick(world, time);
    JET_CHECK(world.TimeSeconds() == 0.5);

    JET_CHECK(world.DestroyEntity(populated));
    JET_CHECK(world.PendingDestroyCount() == 1);
    JET_CHECK(world.IsAlive(populated));

    World::WorldTestAccess::EndPlay(world);
    JET_CHECK(world.Phase() == World::WorldPhase::EndingPlay);
    // End-play precedes any release: the request is still only pending.
    JET_CHECK(world.IsAlive(populated));
    JET_CHECK(world.PendingDestroyCount() == 1);

    World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(populated));
    JET_CHECK(world.PendingDestroyCount() == 0);
    JET_CHECK(world.AliveEntityCount() == 0);
}

JET_TEST("A release requested twice in one frame for the same object is a safe no-op") {
    World::World world(World::WorldId{2}, 1);
    JET_CHECK(World::WorldTestAccess::BeginPlay(world));

    const World::EntityId entity = world.CreateEntity();
    JET_CHECK(world.DestroyEntity(entity));
    JET_CHECK(world.DestroyEntity(entity));
    JET_CHECK(world.PendingDestroyCount() == 1);

    World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(entity));

    // Requesting release again after it already happened mutates nothing; the
    // identity is now stale, so the request is refused rather than absorbed.
    JET_CHECK(!world.DestroyEntity(entity));
    JET_CHECK(world.PendingDestroyCount() == 0);
    JET_CHECK(!world.IsAlive(entity));
}

JET_TEST("A World never returns to an earlier phase") {
    World::World world(World::WorldId{3}, 1);
    JET_CHECK(World::WorldTestAccess::BeginPlay(world));
    JET_CHECK(world.Phase() == World::WorldPhase::Playing);
    World::WorldTestAccess::EndPlay(world);
    JET_CHECK(world.Phase() == World::WorldPhase::EndingPlay);
}

} // namespace
