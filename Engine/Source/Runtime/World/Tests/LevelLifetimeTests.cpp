#include "WorldTestAccess.h"
#include "DrawableStorage.h"
#include "LevelDesc.h"
#include "TestFramework.h"
#include "RenderSceneBuilder.h"
using namespace JetEngine;
JET_TEST("Levels preserve root compatibility and full world qualification") {
    static_assert(sizeof(World::EntityId) == 12, "EntityId layout stays unchanged.");
    World::World w(World::WorldId{900}, 1), foreign(World::WorldId{900}, 2);
    auto root = w.PersistentLevel();
    auto entity = w.CreateEntity();
    JET_CHECK(w.EntityLevel(entity) == root);
    JET_CHECK(!foreign.IsLevelAlive(root));
    JET_CHECK(!World::WorldTestAccess::CloseLevel(w, root));
}
JET_TEST("Level candidates publish as a group and cannot parent across groups") {
    World::World w(World::WorldId{901}, 1);
    World::LevelId a, b;
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, a));
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, b));
    auto x = w.CreateEntity(a), y = w.CreateEntity(b), z = w.CreateEntity(a);
    JET_CHECK(!w.SetParent(x, y));
    JET_CHECK(w.SetParent(z, x));
    JET_CHECK(w.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(x, true));
    w.UpdateTransforms();
    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    w.ExtractRenderScene(builder);
    JET_CHECK(scene.items.empty());
    JET_CHECK(World::WorldTestAccess::PublishLevel(w, a));
    builder.Begin();
    w.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 1);
}
JET_TEST("Level close keeps survivors and retires only after native deferred release") {
    World::World w(World::WorldId{902}, 1);
    auto common = w.CreateEntity();
    World::LevelId a;
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, a));
    auto old = w.CreateEntity(a);
    JET_CHECK(World::WorldTestAccess::CloseLevel(w, a));
    JET_CHECK(!w.CreateEntity(a).IsValid());
    JET_CHECK(w.IsAlive(old));
    JET_CHECK(!World::WorldTestAccess::ReleaseLevel(w, a));
    World::WorldTestAccess::FlushPendingRelease(w);
    JET_CHECK(World::WorldTestAccess::ReleaseLevel(w, a));
    JET_CHECK(w.IsAlive(common) && !w.IsAlive(old) && !w.IsLevelAlive(a));
    World::LevelId next;
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, next));
    JET_CHECK(next != a);
    JET_CHECK(!w.CreateEntity(a).IsValid());
}
JET_TEST("Saturated Level generations retire without alias or partial admission") {
    World::World w(World::WorldId{903}, 1);
    World::LevelId a;
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, a));
    a = World::WorldTestAccess::SaturateLevel(w, a);
    JET_CHECK(World::WorldTestAccess::CloseLevel(w, a));
    JET_CHECK(World::WorldTestAccess::ReleaseLevel(w, a));
    World::LevelId next;
    JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, next));
    JET_CHECK(next.index != a.index);
    for (unsigned i = 0; i < 13; ++i) {
        World::LevelId id;
        JET_CHECK(World::WorldTestAccess::CreateLevel(w, {}, id));
    }
    auto sentinel = next;
    JET_CHECK(!World::WorldTestAccess::CreateLevel(w, {}, sentinel));
    JET_CHECK(sentinel == next);
}
