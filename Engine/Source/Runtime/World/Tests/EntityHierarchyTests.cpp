#include "TestFramework.h"

#include "EntityId.h"
#include "EntityTransform.h"
#include "World.h"
#include "WorldTestAccess.h"

#include <cmath>
#include <initializer_list>

namespace {

using JetEngine::World::EntityId;
using JetEngine::World::ToWorldMatrix;
using JetEngine::World::WorldTestAccess;
using World = JetEngine::World::World;
using WorldId = JetEngine::World::WorldId;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;
constexpr float kHalfPiRadians = 1.57079632679489661923f;

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

void CheckMatricesMatch(const Math::Mat4& actual, const Math::Mat4& expected) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CheckScalar(actual.Elem(column, row), expected.Elem(column, row));
        }
    }
}

bool MatricesAreBitIdentical(const Math::Mat4& lhs, const Math::Mat4& rhs) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (lhs.Elem(column, row) != rhs.Elem(column, row)) {
                return false;
            }
        }
    }
    return true;
}

void CheckVector(const Math::Vec4& actual, float x, float y, float z, float w) {
    CheckScalar(actual.x, x);
    CheckScalar(actual.y, y);
    CheckScalar(actual.z, z);
    CheckScalar(actual.w, w);
}

// Every math value is built explicitly from identity: the SIMD-aligned types
// default-construct to garbage on purpose.
Math::Transform MakeTrs(const Math::Vec3& translation, const Math::Quaternion& rotation,
                        const Math::Vec3& scale) {
    Math::Transform value = Math::Transform::Identity();
    value.translation = translation;
    value.rotation = rotation;
    value.scale = scale;
    return value;
}

Math::Transform MakeTranslation(float x, float y, float z) {
    return MakeTrs(Math::Vec3(x, y, z), Math::Quaternion::Identity(), Math::Vec3(1.0f, 1.0f, 1.0f));
}

void CheckTranslation(const Math::Transform& actual, float x, float y, float z) {
    CheckScalar(actual.translation.x, x);
    CheckScalar(actual.translation.y, y);
    CheckScalar(actual.translation.z, z);
}

Math::Mat4 WorldMatrixOf(const World& world, EntityId id) {
    Math::Mat4 matrix = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(id, matrix));
    return matrix;
}

EntityId ParentOf(const World& world, EntityId child) {
    EntityId parent{};
    JET_CHECK(world.GetParent(child, parent));
    return parent;
}

JET_TEST("Parent assignment, query, and clearing round-trip") {
    World world(WorldId{30}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId parent = world.CreateEntity();
    const EntityId child = world.CreateEntity();

    // A new entity is a root: its parent is the invalid identity.
    const EntityId initialParent = ParentOf(world, child);
    JET_CHECK(!initialParent.IsValid());

    JET_CHECK(world.SetParent(child, parent));
    JET_CHECK(ParentOf(world, child) == parent);
    // The relationship is one-directional: the parent did not gain one.
    JET_CHECK(!ParentOf(world, parent).IsValid());

    JET_CHECK(world.ClearParent(child));
    JET_CHECK(!ParentOf(world, child).IsValid());

    // Clearing an already-root entity is accepted and changes nothing.
    JET_CHECK(world.ClearParent(child));
    JET_CHECK(!ParentOf(world, child).IsValid());
}

JET_TEST("Parenting rejects self, invalid, stale, and foreign participants unchanged") {
    World world(WorldId{31}, 1);
    World other(WorldId{32}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId parent = world.CreateEntity();
    const EntityId child = world.CreateEntity();
    JET_CHECK(world.SetParent(child, parent));

    const EntityId stale = world.CreateEntity();
    JET_CHECK(world.DestroyEntity(stale));
    WorldTestAccess::FlushPendingRelease(world);

    const EntityId foreign = other.CreateEntity();
    const EntityId invalid{};

    // Self-parenting.
    JET_CHECK(!world.SetParent(child, child));
    JET_CHECK(ParentOf(world, child) == parent);

    // Any rejected participant leaves the existing relationship intact.
    for (const EntityId bad : {invalid, stale, foreign}) {
        JET_CHECK(!world.SetParent(child, bad));  // bad parent
        JET_CHECK(!world.SetParent(bad, parent)); // bad child
        JET_CHECK(!world.ClearParent(bad));

        EntityId out = parent;
        JET_CHECK(!world.GetParent(bad, out));
        JET_CHECK(out == parent); // `out` untouched by a rejected read

        JET_CHECK(ParentOf(world, child) == parent);
    }

    JET_CHECK(world.IsAlive(child));
    JET_CHECK(world.IsAlive(parent));
}

JET_TEST("Parenting rejects direct and transitive cycles unchanged") {
    World world(WorldId{33}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId root = world.CreateEntity();
    const EntityId middle = world.CreateEntity();
    const EntityId leaf = world.CreateEntity();
    JET_CHECK(world.SetParent(middle, root));
    JET_CHECK(world.SetParent(leaf, middle));

    // Direct cycle: the immediate parent becomes a child of its own child.
    JET_CHECK(!world.SetParent(root, middle));
    // Transitive cycle: root would descend from its own grandchild.
    JET_CHECK(!world.SetParent(root, leaf));
    // Two levels down on the other side.
    JET_CHECK(!world.SetParent(middle, leaf));

    // Every relationship survived every rejection.
    JET_CHECK(!ParentOf(world, root).IsValid());
    JET_CHECK(ParentOf(world, middle) == root);
    JET_CHECK(ParentOf(world, leaf) == middle);

    // A legal reparent inside the same chain still works.
    JET_CHECK(world.SetParent(leaf, root));
    JET_CHECK(ParentOf(world, leaf) == root);
}

JET_TEST("A three-level chain composes each level's world placement from its parent's") {
    World world(WorldId{34}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId root = world.CreateEntity();
    const EntityId middle = world.CreateEntity();
    const EntityId leaf = world.CreateEntity();

    const Math::Transform rootLocal =
        MakeTrs(Math::Vec3(5.0f, 0.0f, 0.0f), Math::Quaternion::RotationZ(kHalfPiRadians),
                Math::Vec3(1.0f, 1.0f, 1.0f));
    const Math::Transform middleLocal = MakeTranslation(2.0f, 0.0f, 0.0f);
    const Math::Transform leafLocal = MakeTrs(
        Math::Vec3(0.0f, 1.0f, 0.0f), Math::Quaternion::Identity(), Math::Vec3(2.0f, 2.0f, 2.0f));

    JET_CHECK(world.SetLocalTransform(root, rootLocal));
    JET_CHECK(world.SetLocalTransform(middle, middleLocal));
    JET_CHECK(world.SetLocalTransform(leaf, leafLocal));
    JET_CHECK(world.SetParent(middle, root));
    JET_CHECK(world.SetParent(leaf, middle));

    world.UpdateTransforms();

    const Math::Mat4 expectedRoot = ToWorldMatrix(rootLocal);
    const Math::Mat4 expectedMiddle = expectedRoot * ToWorldMatrix(middleLocal);
    const Math::Mat4 expectedLeaf = expectedMiddle * ToWorldMatrix(leafLocal);

    CheckMatricesMatch(WorldMatrixOf(world, root), expectedRoot);
    CheckMatricesMatch(WorldMatrixOf(world, middle), expectedMiddle);
    CheckMatricesMatch(WorldMatrixOf(world, leaf), expectedLeaf);

    // The pinned parent-child expectation from ForgeMathConventionTests: a
    // child translated (2,0,0) under a parent at (5,0,0) rotated 90 degrees
    // about Z lands at (5,2,0).
    CheckVector(WorldMatrixOf(world, middle) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 5.0f, 2.0f, 0.0f,
                1.0f);
}

JET_TEST("A parent's placement change recomputes descendants and spares independent entities") {
    World world(WorldId{35}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId root = world.CreateEntity();
    const EntityId middle = world.CreateEntity();
    const EntityId leaf = world.CreateEntity();
    const EntityId independent = world.CreateEntity();

    JET_CHECK(world.SetLocalTransform(root, MakeTranslation(1.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(middle, MakeTranslation(2.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(leaf, MakeTranslation(4.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(independent, MakeTranslation(0.0f, 9.0f, 0.0f)));
    JET_CHECK(world.SetParent(middle, root));
    JET_CHECK(world.SetParent(leaf, middle));

    world.UpdateTransforms();
    const Math::Mat4 independentBefore = WorldMatrixOf(world, independent);
    CheckVector(WorldMatrixOf(world, leaf) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 7.0f, 0.0f, 0.0f,
                1.0f);

    // Move only the root; the whole subtree below it must follow.
    JET_CHECK(world.SetLocalTransform(root, MakeTranslation(10.0f, 0.0f, 0.0f)));
    world.UpdateTransforms();

    CheckVector(WorldMatrixOf(world, root) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 10.0f, 0.0f, 0.0f,
                1.0f);
    CheckVector(WorldMatrixOf(world, middle) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 12.0f, 0.0f,
                0.0f, 1.0f);
    CheckVector(WorldMatrixOf(world, leaf) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 16.0f, 0.0f, 0.0f,
                1.0f);

    // The entity in no way related to the change was not recomputed: its
    // cached matrix is bit-identical, not merely equal within tolerance.
    JET_CHECK(MatricesAreBitIdentical(WorldMatrixOf(world, independent), independentBefore));
}

JET_TEST("Reparenting dirties the moved subtree") {
    World world(WorldId{36}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId first = world.CreateEntity();
    const EntityId second = world.CreateEntity();
    const EntityId moved = world.CreateEntity();
    const EntityId movedChild = world.CreateEntity();

    JET_CHECK(world.SetLocalTransform(first, MakeTranslation(1.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(second, MakeTranslation(100.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(moved, MakeTranslation(2.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(movedChild, MakeTranslation(4.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetParent(moved, first));
    JET_CHECK(world.SetParent(movedChild, moved));

    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, movedChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 7.0f, 0.0f,
                0.0f, 1.0f);

    // Only the parent link changes -- no local placement is touched -- and the
    // whole moved subtree must still be recomputed.
    JET_CHECK(world.SetParent(moved, second));
    world.UpdateTransforms();

    CheckVector(WorldMatrixOf(world, moved) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 102.0f, 0.0f,
                0.0f, 1.0f);
    CheckVector(WorldMatrixOf(world, movedChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 106.0f, 0.0f,
                0.0f, 1.0f);

    // Detaching to a root also dirties the subtree.
    JET_CHECK(world.ClearParent(moved));
    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, moved) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 2.0f, 0.0f, 0.0f,
                1.0f);
    CheckVector(WorldMatrixOf(world, movedChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 6.0f, 0.0f,
                0.0f, 1.0f);
}

JET_TEST("Releasing a parent detaches its surviving children to roots keeping their placement") {
    World world(WorldId{37}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId parent = world.CreateEntity();
    const EntityId firstChild = world.CreateEntity();
    const EntityId secondChild = world.CreateEntity();
    const EntityId grandchild = world.CreateEntity();

    JET_CHECK(world.SetLocalTransform(parent, MakeTranslation(10.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(firstChild, MakeTranslation(2.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(secondChild, MakeTranslation(3.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(grandchild, MakeTranslation(5.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetParent(firstChild, parent));
    JET_CHECK(world.SetParent(secondChild, parent));
    JET_CHECK(world.SetParent(grandchild, firstChild));

    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, firstChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 12.0f, 0.0f,
                0.0f, 1.0f);

    JET_CHECK(world.DestroyEntity(parent));
    // Still attached while the parent is merely pending.
    JET_CHECK(ParentOf(world, firstChild) == parent);

    WorldTestAccess::FlushPendingRelease(world);

    // Both direct children became roots; neither was destroyed.
    JET_CHECK(world.IsAlive(firstChild));
    JET_CHECK(world.IsAlive(secondChild));
    JET_CHECK(!ParentOf(world, firstChild).IsValid());
    JET_CHECK(!ParentOf(world, secondChild).IsValid());
    // The grandchild's own relationship is untouched: only direct children of
    // the released entity are detached.
    JET_CHECK(ParentOf(world, grandchild) == firstChild);

    // Local placements are kept exactly as they were.
    Math::Transform firstLocal = Math::Transform::Identity();
    JET_CHECK(world.GetLocalTransform(firstChild, firstLocal));
    CheckTranslation(firstLocal, 2.0f, 0.0f, 0.0f);

    // The next update computes the detached children from their local
    // placement alone -- the released parent contributes nothing.
    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, firstChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 2.0f, 0.0f,
                0.0f, 1.0f);
    CheckVector(WorldMatrixOf(world, secondChild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 3.0f, 0.0f,
                0.0f, 1.0f);
    CheckVector(WorldMatrixOf(world, grandchild) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 7.0f, 0.0f,
                0.0f, 1.0f);
}

JET_TEST("A child may attach to a parent whose destruction is already pending") {
    World world(WorldId{38}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId parent = world.CreateEntity();
    const EntityId child = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(parent, MakeTranslation(10.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetLocalTransform(child, MakeTranslation(1.0f, 0.0f, 0.0f)));

    // The parent is doomed but still alive, so the attachment is accepted.
    JET_CHECK(world.DestroyEntity(parent));
    JET_CHECK(world.IsAlive(parent));
    JET_CHECK(world.SetParent(child, parent));
    JET_CHECK(ParentOf(world, child) == parent);

    // While the parent lives, the child is still composed against it.
    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, child) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 11.0f, 0.0f, 0.0f,
                1.0f);

    WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!world.IsAlive(parent));
    JET_CHECK(world.IsAlive(child));
    JET_CHECK(!ParentOf(world, child).IsValid());

    world.UpdateTransforms();
    CheckVector(WorldMatrixOf(world, child) * Math::Vec4(0.0f, 0.0f, 0.0f, 1.0f), 1.0f, 0.0f, 0.0f,
                1.0f);
}

JET_TEST("Updating transforms on an empty or already-clean world is a no-op") {
    World empty(WorldId{39}, 1);
    // No entities at all: completes without error and creates nothing.
    empty.UpdateTransforms();
    empty.UpdateTransforms();
    JET_CHECK(empty.AliveEntityCount() == 0);

    World world(WorldId{40}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));
    const EntityId root = world.CreateEntity();
    const EntityId child = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(root, MakeTranslation(3.0f, 0.0f, 0.0f)));
    JET_CHECK(world.SetParent(child, root));

    world.UpdateTransforms();
    const Math::Mat4 rootAfterFirst = WorldMatrixOf(world, root);
    const Math::Mat4 childAfterFirst = WorldMatrixOf(world, child);

    // Nothing was dirtied in between: the second and third calls must leave
    // every cached matrix bit-identical.
    world.UpdateTransforms();
    world.UpdateTransforms();
    JET_CHECK(MatricesAreBitIdentical(WorldMatrixOf(world, root), rootAfterFirst));
    JET_CHECK(MatricesAreBitIdentical(WorldMatrixOf(world, child), childAfterFirst));
}

} // namespace

JET_TEST("Deep reverse-slot hierarchy settles iteratively and batch release detaches survivors") {
    JetEngine::World::World world(JetEngine::World::WorldId{45}, 1);
    std::vector<JetEngine::World::EntityId> ids;
    for (unsigned i = 0; i < 4096; ++i)
        ids.push_back(world.CreateEntity());
    auto local = Math::Transform::Identity();
    local.translation = Math::Vec3(1, 0, 0);
    for (unsigned i = 0; i < ids.size(); ++i) {
        JET_CHECK(world.SetLocalTransform(ids[i], local));
        if (i + 1 < ids.size())
            JET_CHECK(world.SetParent(ids[i], ids[i + 1]));
    }
    world.UpdateTransforms();
    auto matrix = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(ids[0], matrix));
    JET_CHECK(std::abs(float(matrix.Col(3).x) - 4096.f) < 0.01f);
    for (unsigned i = 1; i < ids.size(); i += 2)
        JET_CHECK(world.DestroyEntity(ids[i]));
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    world.UpdateTransforms();
    JET_CHECK(world.AliveEntityCount() == 2048);
    for (unsigned i = 0; i < ids.size(); i += 2) {
        JET_CHECK(world.GetWorldMatrix(ids[i], matrix));
        JET_CHECK(std::abs(float(matrix.Col(3).x) - 1.f) < 0.01f);
    }
}
