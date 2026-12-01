#include "TestFramework.h"

#include "EntityId.h"
#include "FrameTime.h"
#include "World.h"
#include "DrawableStorage.h"
#include "WorldTestAccess.h"

#include <cmath>

namespace {

using JetEngine::World::EntityId;
using JetEngine::World::WorldTestAccess;
using World = JetEngine::World::World;
using WorldId = JetEngine::World::WorldId;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

// The math value types default-construct to garbage on purpose, so every
// fixture below is built explicitly from identity.
Math::Transform MakeTransform(float x, float y, float z) {
    Math::Transform value = Math::Transform::Identity();
    value.translation = Math::Vec3(x, y, z);
    return value;
}

void CheckTranslation(const Math::Transform& actual, float x, float y, float z) {
    CheckScalar(actual.translation.x, x);
    CheckScalar(actual.translation.y, y);
    CheckScalar(actual.translation.z, z);
}

// A rejected identity must be refused by every operation, observe nothing, and
// mutate nothing -- including the `out` parameter of a failed read.
void CheckRejectedByEveryOperation(World& world, EntityId rejected) {
    JET_CHECK(!world.IsAlive(rejected));
    JET_CHECK(!world.DestroyEntity(rejected));
    JET_CHECK(!world.SetLocalTransform(rejected, MakeTransform(99.0f, 99.0f, 99.0f)));
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(rejected, true));
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(rejected));

    Math::Transform out = MakeTransform(-1.0f, -2.0f, -3.0f);
    JET_CHECK(!world.GetLocalTransform(rejected, out));
    CheckTranslation(out, -1.0f, -2.0f, -3.0f);
}

JET_TEST("A world's very first entity is alive and carries a valid identity") {
    // Guards the generation-initialization rule: a newly appended slot starts
    // at generation 1, so the first identity ever issued is already valid. A
    // slot appended at 0 would issue the invalid identity instead.
    World world(WorldId{1}, 1);
    JET_CHECK(world.AliveEntityCount() == 0);

    const EntityId first = world.CreateEntity();
    JET_CHECK(first.IsValid());
    JET_CHECK(first.generation == 1);
    JET_CHECK(world.IsAlive(first));
    JET_CHECK(world.AliveEntityCount() == 1);
    JET_CHECK(world.PendingDestroyCount() == 0);
}

JET_TEST("Destruction is a request that only the release safe point applies") {
    World world(WorldId{2}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId doomed = world.CreateEntity();
    const EntityId survivor = world.CreateEntity();
    JET_CHECK(world.IsAlive(doomed));

    JET_CHECK(world.DestroyEntity(doomed));
    // Still alive: destruction is recorded now and applied at the safe point,
    // never during the update that requested it.
    JET_CHECK(world.IsAlive(doomed));
    JET_CHECK(world.PendingDestroyCount() == 1);
    JET_CHECK(world.AliveEntityCount() == 2);

    // Ticking the world does not apply the destruction either.
    JetEngine::Application::FrameTime time{};
    time.deltaSeconds = 0.5;
    WorldTestAccess::Tick(world, time);
    JET_CHECK(world.IsAlive(doomed));

    WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(doomed));
    JET_CHECK(world.PendingDestroyCount() == 0);
    JET_CHECK(world.AliveEntityCount() == 1);
    // The unrelated entity is untouched by another entity's release.
    JET_CHECK(world.IsAlive(survivor));

    CheckRejectedByEveryOperation(world, doomed);
}

JET_TEST("A destruction requested twice for one entity is a safe no-op applied once") {
    World world(WorldId{3}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId entity = world.CreateEntity();
    JET_CHECK(world.DestroyEntity(entity));
    // An already-pending entity is not a rejection: the destruction is and
    // remains scheduled, so the second request reports success and queues
    // nothing further.
    JET_CHECK(world.DestroyEntity(entity));
    JET_CHECK(world.PendingDestroyCount() == 1);
    JET_CHECK(world.IsAlive(entity));

    WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(entity));
    JET_CHECK(world.AliveEntityCount() == 0);

    // Requesting again after the release is a rejection: the identity is stale.
    JET_CHECK(!world.DestroyEntity(entity));
    JET_CHECK(world.PendingDestroyCount() == 0);
}

JET_TEST("A reused slot permanently rejects every identity of its previous occupancy") {
    World world(WorldId{4}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId original = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(original, MakeTransform(1.0f, 2.0f, 3.0f)));
    JET_CHECK(world.DestroyEntity(original));
    WorldTestAccess::FlushPendingRelease(world);

    const EntityId successor = world.CreateEntity();
    // The free list handed back the same slot, with the generation advanced by
    // the release -- not by the creation.
    JET_CHECK(successor.index == original.index);
    JET_CHECK(successor.generation == original.generation + 1);
    JET_CHECK(successor != original);
    JET_CHECK(world.IsAlive(successor));

    // The successor starts from a fresh identity placement, not the previous
    // occupant's leftovers.
    Math::Transform successorLocal = MakeTransform(7.0f, 7.0f, 7.0f);
    JET_CHECK(world.GetLocalTransform(successor, successorLocal));
    CheckTranslation(successorLocal, 0.0f, 0.0f, 0.0f);

    CheckRejectedByEveryOperation(world, original);

    // The stale identity's rejected write did not reach the successor.
    Math::Transform afterRejection = MakeTransform(7.0f, 7.0f, 7.0f);
    JET_CHECK(world.GetLocalTransform(successor, afterRejection));
    CheckTranslation(afterRejection, 0.0f, 0.0f, 0.0f);
    JET_CHECK(world.IsAlive(successor));
    JET_CHECK(world.AliveEntityCount() == 1);
}

JET_TEST("An identity issued by another world is rejected exactly like a stale one") {
    World first(WorldId{5}, 1);
    World second(WorldId{6}, 1);

    const EntityId fromFirst = first.CreateEntity();
    const EntityId fromSecond = second.CreateEntity();

    // Both worlds number slots from 0 and generations from 1, so only the world
    // tag separates these two identities.
    JET_CHECK(fromFirst.index == fromSecond.index);
    JET_CHECK(fromFirst.generation == fromSecond.generation);
    JET_CHECK(fromFirst != fromSecond);

    JET_CHECK(!second.IsAlive(fromFirst));
    JET_CHECK(!first.IsAlive(fromSecond));

    CheckRejectedByEveryOperation(second, fromFirst);
    CheckRejectedByEveryOperation(first, fromSecond);

    // Neither world's own entity was disturbed by the foreign identity.
    JET_CHECK(first.IsAlive(fromFirst));
    JET_CHECK(second.IsAlive(fromSecond));
    JET_CHECK(first.AliveEntityCount() == 1);
    JET_CHECK(second.AliveEntityCount() == 1);
    JET_CHECK(first.PendingDestroyCount() == 0);
    JET_CHECK(second.PendingDestroyCount() == 0);
}

JET_TEST("Entity creation is rejected once the world is ending play") {
    World world(WorldId{7}, 1);

    // Population during Created, before begin-play, is the documented path.
    const EntityId duringCreated = world.CreateEntity();
    JET_CHECK(duringCreated.IsValid());

    JET_CHECK(WorldTestAccess::BeginPlay(world));
    const EntityId duringPlaying = world.CreateEntity();
    JET_CHECK(duringPlaying.IsValid());

    WorldTestAccess::EndPlay(world);
    JET_CHECK(world.Phase() == JetEngine::World::WorldPhase::EndingPlay);

    const EntityId duringEndingPlay = world.CreateEntity();
    JET_CHECK(!duringEndingPlay.IsValid());
    JET_CHECK(world.AliveEntityCount() == 2);

    // Destruction requests and placement writes stay accepted while ending
    // play, so a closing callback needs no phase branch.
    JET_CHECK(world.SetLocalTransform(duringPlaying, MakeTransform(1.0f, 0.0f, 0.0f)));
    JET_CHECK(world.DestroyEntity(duringPlaying));
    JET_CHECK(world.PendingDestroyCount() == 1);
}

JET_TEST("World teardown releases every remaining entity without individual requests") {
    EntityId retained{};
    EntityId pending{};
    {
        World world(WorldId{8}, 1);
        JET_CHECK(WorldTestAccess::BeginPlay(world));

        retained = world.CreateEntity();
        pending = world.CreateEntity();
        const EntityId third = world.CreateEntity();
        JET_CHECK(world.DestroyEntity(pending));

        WorldTestAccess::EndPlay(world);
        // Teardown is reached with entities still alive and one destruction
        // still queued: no flush and no per-entity request precede it.
        JET_CHECK(world.AliveEntityCount() == 3);
        JET_CHECK(world.PendingDestroyCount() == 1);
        JET_CHECK(world.IsAlive(retained));
        JET_CHECK(world.IsAlive(third));
    }

    // The storage went with the World. Identities outliving it are inert
    // values -- they name nothing, and no successor world will honour them.
    World replacement(WorldId{9}, 2);
    const EntityId reissued = replacement.CreateEntity();
    JET_CHECK(reissued.index == retained.index);
    CheckRejectedByEveryOperation(replacement, retained);
    CheckRejectedByEveryOperation(replacement, pending);
    JET_CHECK(replacement.IsAlive(reissued));
}

JET_TEST(
    "The drawable record defaults off, follows the identity rules, and never survives a slot") {
    World world(WorldId{11}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    // Invisible until a game says otherwise: the record is the second
    // built-in, not a component system (ADR-0008's two-consumer condition).
    const EntityId entity = world.CreateEntity();
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));

    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, false));
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));

    // A foreign identity with the same index and generation is rejected
    // before it can observe or change this world's record.
    World other(WorldId{12}, 1);
    const EntityId foreign = other.CreateEntity();
    JET_CHECK(foreign.index == entity.index && foreign.generation == entity.generation);
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(foreign, false));
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(foreign));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));

    // An entity pending destruction is still alive, so the record stays
    // readable and writable until the release flush applies.
    JET_CHECK(world.DestroyEntity(entity));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));
    WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(entity));
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));

    // The recycled slot does not inherit the previous occupant's mark.
    const EntityId successor = world.CreateEntity();
    JET_CHECK(successor.index == entity.index);
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(successor));
}

JET_TEST("A placement write and a destruction request in one update both take effect") {
    World world(WorldId{10}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId entity = world.CreateEntity();

    // Same update: the write lands because the entity is still alive, and the
    // destruction is still queued for the safe point.
    JET_CHECK(world.SetLocalTransform(entity, MakeTransform(4.0f, -5.0f, 6.0f)));
    JET_CHECK(world.DestroyEntity(entity));

    JET_CHECK(world.IsAlive(entity));
    Math::Transform readBack = Math::Transform::Identity();
    JET_CHECK(world.GetLocalTransform(entity, readBack));
    CheckTranslation(readBack, 4.0f, -5.0f, 6.0f);

    // A write after the destruction request is equally valid while alive.
    JET_CHECK(world.SetLocalTransform(entity, MakeTransform(1.0f, 1.0f, 1.0f)));
    JET_CHECK(world.GetLocalTransform(entity, readBack));
    CheckTranslation(readBack, 1.0f, 1.0f, 1.0f);

    WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(entity));
    CheckRejectedByEveryOperation(world, entity);
}

} // namespace

JET_TEST("A saturated entity generation retires its slot permanently") {
    JetEngine::World::World world(JetEngine::World::WorldId{78}, 1);
    const auto first = world.CreateEntity();
    const auto last = JetEngine::World::WorldTestAccess::SaturateGeneration(world, first);
    JET_CHECK(world.IsAlive(last));
    JET_CHECK(world.DestroyEntity(last));
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    const auto next = world.CreateEntity();
    JET_CHECK(next.IsValid());
    JET_CHECK(next.index != last.index);
    JET_CHECK(!world.IsAlive(first));
    JET_CHECK(!world.IsAlive(last));
}

JET_TEST("Captured settlement independently revalidates each entity generation") {
    JetEngine::World::World world(JetEngine::World::WorldId{79}, 1);
    const auto id = world.CreateEntity();
    JetEngine::World::World::SettlementWork captured;
    JET_CHECK(world.CaptureSettlement(captured));
    const auto saturated = JetEngine::World::WorldTestAccess::SaturateGeneration(world, id);
    JetEngine::World::World::Prepare(captured);
    JET_CHECK(world.ApplySettlement(captured).Code() ==
              JetEngine::Core::RuntimeResultCode::Cancelled);
    JET_CHECK(world.IsAlive(saturated));
}
