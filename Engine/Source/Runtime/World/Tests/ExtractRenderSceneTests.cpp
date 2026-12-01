#include "TestFramework.h"

#include "EntityId.h"
#include "EntityTransform.h"
#include "RenderScene.h"
#include "RenderSceneBuilder.h"
#include "World.h"
#include "DrawableStorage.h"
#include "WorldTestAccess.h"

#include <cmath>
#include <cstdint>
#include <vector>

// US1: the extraction pass. World appends one item per alive drawable entity,
// in slot order, into a builder it never stores -- and observably changes
// nothing about itself while doing it.

namespace {

using JetEngine::RenderCore::kMaxItems;
using JetEngine::RenderCore::RenderScene;
using JetEngine::RenderCore::RenderSceneBuilder;
using JetEngine::World::EntityId;
using JetEngine::World::WorldTestAccess;
using World = JetEngine::World::World;
using WorldId = JetEngine::World::WorldId;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;

Math::Transform MakeTranslation(float x, float y, float z) {
    Math::Transform value = Math::Transform::Identity();
    value.translation = Math::Vec3(x, y, z);
    return value;
}

void CheckMatricesMatch(const Math::Mat4& actual, const Math::Mat4& expected) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            JET_CHECK(std::fabs(actual.Elem(column, row) - expected.Elem(column, row)) <= kEpsilon);
        }
    }
}

} // namespace

JET_TEST("Extraction appends one item per alive drawable entity, in slot order") {
    World world(WorldId{20}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId first = world.CreateEntity();  // drawable
    const EntityId hidden = world.CreateEntity(); // never marked
    const EntityId second = world.CreateEntity(); // drawable
    const EntityId doomed = world.CreateEntity(); // drawable, then released
    JET_CHECK(world.SetLocalTransform(first, MakeTranslation(1.0f, 2.0f, 3.0f)));
    JET_CHECK(world.SetLocalTransform(second, MakeTranslation(-4.0f, 5.0f, -6.0f)));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(first, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(second, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(doomed, true));
    JET_CHECK(world.DestroyEntity(doomed));
    WorldTestAccess::FlushPendingRelease(world);
    world.UpdateTransforms();

    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);

    // The hidden entity and the released one contribute nothing.
    JET_CHECK(builder.ItemCount() == 2);
    JET_CHECK(builder.DroppedCount() == 0);

    // Slot order, and the identifier packs index low, generation high --
    // opaque and one-way, never resolved back.
    JET_CHECK(static_cast<std::uint32_t>(scene.items[0].objectId & 0xFFFFFFFFull) == first.index);
    JET_CHECK(static_cast<std::uint32_t>(scene.items[0].objectId >> 32U) == first.generation);
    JET_CHECK(static_cast<std::uint32_t>(scene.items[1].objectId & 0xFFFFFFFFull) == second.index);
    JET_CHECK(static_cast<std::uint32_t>(scene.items[1].objectId >> 32U) == second.generation);

    // Each item carries the entity's cached world placement.
    Math::Mat4 expected = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(first, expected));
    CheckMatricesMatch(scene.items[0].world, expected);
    JET_CHECK(world.GetWorldMatrix(second, expected));
    CheckMatricesMatch(scene.items[1].world, expected);
}

JET_TEST("A drawable mark in one world is invisible to another world's extraction") {
    World marked(WorldId{21}, 1);
    World other(WorldId{22}, 1);
    const EntityId entity = marked.CreateEntity();
    (void)other.CreateEntity();
    JET_CHECK(marked.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));
    // The foreign identity cannot mark the other world's slot either.
    JET_CHECK(!other.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));

    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    other.ExtractRenderScene(builder);
    JET_CHECK(builder.ItemCount() == 0);

    builder.Begin();
    marked.ExtractRenderScene(builder);
    JET_CHECK(builder.ItemCount() == 1);
}

JET_TEST("Extraction leaves the world observably unchanged") {
    World world(WorldId{23}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId parent = world.CreateEntity();
    const EntityId child = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(parent, MakeTranslation(7.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(child, MakeTranslation(0.0f, 2.0f, 0.0f)));
    JET_CHECK(world.SetParent(child, parent));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(parent, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(child, true));
    world.UpdateTransforms();

    const std::size_t aliveBefore = world.AliveEntityCount();
    Math::Mat4 parentWorldBefore = Math::Mat4::Identity();
    Math::Mat4 childWorldBefore = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(parent, parentWorldBefore));
    JET_CHECK(world.GetWorldMatrix(child, childWorldBefore));

    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);

    JET_CHECK(world.AliveEntityCount() == aliveBefore);
    JET_CHECK(world.PendingDestroyCount() == 0);
    JET_CHECK(world.IsAlive(parent));
    JET_CHECK(world.IsAlive(child));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(parent));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(child));
    EntityId childParent{};
    JET_CHECK(world.GetParent(child, childParent));
    JET_CHECK(childParent == parent);
    Math::Mat4 readBack = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(parent, readBack));
    CheckMatricesMatch(readBack, parentWorldBefore);
    JET_CHECK(world.GetWorldMatrix(child, readBack));
    CheckMatricesMatch(readBack, childWorldBefore);
}

JET_TEST("Extraction preserves every drawable beyond one renderer upload batch") {
    World world(WorldId{24}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const std::size_t total = kMaxItems + 2;
    for (std::size_t index = 0; index < total; ++index) {
        const EntityId entity = world.CreateEntity();
        JET_CHECK(entity.IsValid());
        JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));
    }
    world.UpdateTransforms();

    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);

    JET_CHECK(builder.ItemCount() == total);
    JET_CHECK(builder.DroppedCount() == 0);
    JET_CHECK(scene.items.size() == total);
    for (std::size_t index = 1; index < total; ++index)
        JET_CHECK(scene.items[index - 1].objectId != scene.items[index].objectId);
    // Extraction leaves the World unchanged, including the final two items.
    JET_CHECK(world.AliveEntityCount() == total);
}

JET_TEST("An empty or all-hidden world yields no items") {
    World empty(WorldId{25}, 1);
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    empty.ExtractRenderScene(builder);
    JET_CHECK(builder.ItemCount() == 0);

    World hidden(WorldId{26}, 1);
    (void)hidden.CreateEntity();
    (void)hidden.CreateEntity();
    builder.Begin();
    hidden.ExtractRenderScene(builder);
    JET_CHECK(builder.ItemCount() == 0);
    JET_CHECK(builder.DroppedCount() == 0);
}

JET_TEST("Drawable iteration preserves slot order after toggles batch release and slot reuse") {
    World world(WorldId{81}, 1);
    const auto first = world.CreateEntity(), middle = world.CreateEntity(),
               last = world.CreateEntity();
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(last, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(first, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(middle, true));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(first, false));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(first, true));
    JET_CHECK(world.DestroyEntity(middle));
    WorldTestAccess::FlushPendingRelease(world);
    const auto reused = world.CreateEntity();
    JET_CHECK(reused.index == middle.index && reused.generation != middle.generation);
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(reused));
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(reused, true));
    world.UpdateTransforms();
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(builder.ItemCount() == 3);
    const EntityId expected[] = {first, reused, last};
    for (unsigned i = 0; i < 3; ++i) {
        JET_CHECK(static_cast<std::uint32_t>(scene.items[i].objectId) == expected[i].index);
        JET_CHECK(static_cast<std::uint32_t>(scene.items[i].objectId >> 32U) ==
                  expected[i].generation);
    }
}
JET_TEST(
    "Four independent mesh parts extract existing content values without drawing their placement root twice") {
    World world(WorldId{82}, 1);
    const auto root = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(root, MakeTranslation(10, 0, 0)));
    std::array<EntityId, 4> parts{};
    JetEngine::RenderCore::RenderContent content;
    content.mesh.bytes[0] = 1;
    content.material.bytes[0] = 2;
    for (unsigned i = 0; i < parts.size(); ++i) {
        parts[i] = world.CreateEntity();
        JET_CHECK(world.SetParent(parts[i], root));
        JET_CHECK(world.SetLocalTransform(parts[i], MakeTranslation(0, static_cast<float>(i), 0)));
        JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(parts[i], content) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(parts[i], true));
    }
    world.UpdateTransforms();
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 4 && !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(root));
    for (unsigned i = 0; i < parts.size(); ++i) {
        const auto& item = scene.items[i];
        JET_CHECK(static_cast<std::uint32_t>(item.objectId) == parts[i].index);
        JET_CHECK(item.content.mesh == content.mesh && item.content.material == content.material);
        CheckMatricesMatch(item.world,
                           Math::Mat4::Translation(Math::Vec3(10, static_cast<float>(i), 0)));
    }
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(parts[1], false));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 3);
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(parts[1], content) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(parts[1], true));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 4 && scene.items[1].content.mesh == content.mesh);
}

JET_TEST(
    "Sectioned RenderSelectionId and None unbind emit one item per Entity while mixed/partial content rejects") {
    World world(WorldId{83}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId sectioned = world.CreateEntity();
    const EntityId plain = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(sectioned, MakeTranslation(2.0f, 3.0f, 4.0f)));
    JET_CHECK(world.SetLocalTransform(plain, MakeTranslation(-1.0f, 0.0f, 5.0f)));

    JetEngine::RenderCore::RenderContent sel{};
    sel.selection = {77ULL, 3U, 9U};
    JET_CHECK(sel.IsSelection());
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(sectioned, sel) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(sectioned, true));

    JetEngine::RenderCore::RenderContent legacy{};
    legacy.mesh.bytes[0] = 3;
    legacy.material.bytes[0] = 4;
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(plain, legacy) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(plain, true));

    // Mixed/partial content must reject without clobbering existing content
    JetEngine::RenderCore::RenderContent mixed = legacy;
    mixed.selection = {1ULL, 0U, 1U};
    JET_CHECK(mixed.IsMixedOrPartial());
    JET_CHECK(!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(sectioned, mixed));

    world.UpdateTransforms();
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 2);
    JET_CHECK(scene.items[0].content == sel &&
              static_cast<std::uint32_t>(scene.items[0].objectId) == sectioned.index);
    JET_CHECK(scene.items[1].content == legacy &&
              static_cast<std::uint32_t>(scene.items[1].objectId) == plain.index);

    // Nondrawable None clear must succeed cleanly and clear previous binding without dropping Entity
    JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(sectioned, JetEngine::RenderCore::RenderContent{}));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 2 && scene.items[0].content.IsNone() &&
              scene.items[1].content == legacy);
}
