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

void CheckVector(const Math::Vec4& actual, float x, float y, float z, float w) {
    CheckScalar(actual.getX(), x);
    CheckScalar(actual.getY(), y);
    CheckScalar(actual.getZ(), z);
    CheckScalar(actual.getW(), w);
}

void CheckMatrixIsIdentity(const Math::Mat4& actual) {
    const Math::Mat4 expected = Math::Mat4::identity();
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CheckScalar(actual.getElem(column, row), expected.getElem(column, row));
        }
    }
}

// Bit-identical, not epsilon-equal: used where a value must be provably
// untouched rather than merely recomputed to the same number.
bool MatricesAreBitIdentical(const Math::Mat4& lhs, const Math::Mat4& rhs) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (lhs.getElem(column, row) != rhs.getElem(column, row)) { return false; }
        }
    }
    return true;
}

void CheckMatricesMatch(const Math::Mat4& actual, const Math::Mat4& expected) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CheckScalar(actual.getElem(column, row), expected.getElem(column, row));
        }
    }
}

// Every math value is built explicitly from identity: the SIMD-aligned types
// default-construct to garbage on purpose.
Math::Transform MakeTrs(const Math::Vec3& translation, const Math::Quaternion& rotation,
                        const Math::Vec3& scale) {
    Math::Transform value = Math::Transform::identity();
    value.translation = translation;
    value.rotation = rotation;
    value.scale = scale;
    return value;
}

Math::Transform MakeTranslation(float x, float y, float z) {
    return MakeTrs(Math::Vec3(x, y, z), Math::Quaternion::identity(), Math::Vec3(1.0f, 1.0f, 1.0f));
}

void CheckTransformsMatch(const Math::Transform& actual, const Math::Transform& expected) {
    CheckScalar(actual.translation.getX(), expected.translation.getX());
    CheckScalar(actual.translation.getY(), expected.translation.getY());
    CheckScalar(actual.translation.getZ(), expected.translation.getZ());
    CheckScalar(actual.rotation.getX(), expected.rotation.getX());
    CheckScalar(actual.rotation.getY(), expected.rotation.getY());
    CheckScalar(actual.rotation.getZ(), expected.rotation.getZ());
    CheckScalar(actual.rotation.getW(), expected.rotation.getW());
    CheckScalar(actual.scale.getX(), expected.scale.getX());
    CheckScalar(actual.scale.getY(), expected.scale.getY());
    CheckScalar(actual.scale.getZ(), expected.scale.getZ());
}

// ---------------------------------------------------------------------------
// ToWorldMatrix: the pinned convention, mirroring the expectations asserted in
// Core/Tests/ForgeMathConventionTests.cpp so the shipped helper -- not a
// duplicated composition -- is what gets measured, on SSE and NEON alike.
// ---------------------------------------------------------------------------

JET_TEST("ToWorldMatrix convention - Identity") {
    const Math::Mat4 actual = ToWorldMatrix(Math::Transform::identity());
    CheckVector(actual * Math::Vec4(1.0f, 2.0f, 3.0f, 1.0f), 1.0f, 2.0f, 3.0f, 1.0f);
    CheckMatrixIsIdentity(actual);
}

JET_TEST("ToWorldMatrix convention - Translation") {
    const Math::Mat4 actual = ToWorldMatrix(MakeTranslation(2.0f, -3.0f, 4.0f));
    CheckVector(actual * Math::Vec4(1.0f, 2.0f, 3.0f, 1.0f), 3.0f, -1.0f, 7.0f, 1.0f);
}

JET_TEST("ToWorldMatrix convention - Quaternion Rotation") {
    const Math::Transform local =
        MakeTrs(Math::Vec3(0.0f, 0.0f, 0.0f), Math::Quaternion::rotationZ(kHalfPiRadians),
                Math::Vec3(1.0f, 1.0f, 1.0f));
    const Math::Mat4 actual = ToWorldMatrix(local);
    // A direction (w = 0) is rotated but not translated.
    CheckVector(actual * Math::Vec4(1.0f, 0.0f, 0.0f, 0.0f), 0.0f, 1.0f, 0.0f, 0.0f);
}

JET_TEST("ToWorldMatrix convention - TRS composition order") {
    const Math::Transform local =
        MakeTrs(Math::Vec3(10.0f, 0.0f, 0.0f), Math::Quaternion::rotationZ(kHalfPiRadians),
                Math::Vec3(2.0f, 3.0f, 1.0f));
    const Math::Mat4 actual = ToWorldMatrix(local);
    // Translation * rotation * scale: the point is scaled, then rotated, then
    // translated. Any other order gives a different answer here.
    CheckVector(actual * Math::Vec4(1.0f, 0.0f, 0.0f, 1.0f), 10.0f, 2.0f, 0.0f, 1.0f);
}

// ---------------------------------------------------------------------------
// Per-entity placement storage
// ---------------------------------------------------------------------------

JET_TEST("A new entity's local and world placements are both the identity") {
    World world(WorldId{20}, 1);
    const EntityId entity = world.CreateEntity();

    Math::Transform local = MakeTranslation(9.0f, 9.0f, 9.0f);
    JET_CHECK(world.GetLocalTransform(entity, local));
    CheckTransformsMatch(local, Math::Transform::identity());

    Math::Mat4 worldMatrix = Math::Mat4::scale(Math::Vec3(9.0f, 9.0f, 9.0f));
    JET_CHECK(world.GetWorldMatrix(entity, worldMatrix));
    CheckMatrixIsIdentity(worldMatrix);
}

JET_TEST("A non-identity local placement round-trips within tolerance") {
    World world(WorldId{21}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));
    const EntityId entity = world.CreateEntity();

    const Math::Transform written =
        MakeTrs(Math::Vec3(1.5f, -2.25f, 3.75f), Math::Quaternion::rotationZ(0.375f),
                Math::Vec3(2.0f, 3.0f, 0.5f));
    JET_CHECK(world.SetLocalTransform(entity, written));

    Math::Transform readBack = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(entity, readBack));
    CheckTransformsMatch(readBack, written);

    // Reading twice yields the same value: the read is not consuming state.
    Math::Transform readAgain = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(entity, readAgain));
    CheckTransformsMatch(readAgain, written);
}

JET_TEST("A world matrix read hands back a copy, not a view into storage") {
    World world(WorldId{22}, 1);
    const EntityId entity = world.CreateEntity();
    JET_CHECK(world.SetLocalTransform(entity, MakeTranslation(4.0f, 0.0f, 0.0f)));
    world.UpdateTransforms();

    Math::Mat4 first = Math::Mat4::identity();
    JET_CHECK(world.GetWorldMatrix(entity, first));

    // Mutating the caller's value cannot reach World-owned storage: the API
    // exchanges copies, never a pointer or reference into the slot vector.
    first = Math::Mat4::scale(Math::Vec3(100.0f, 100.0f, 100.0f));

    Math::Mat4 second = Math::Mat4::identity();
    JET_CHECK(world.GetWorldMatrix(entity, second));
    CheckMatricesMatch(second, ToWorldMatrix(MakeTranslation(4.0f, 0.0f, 0.0f)));

    // Same for the local placement.
    Math::Transform local = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(entity, local));
    local.translation = Math::Vec3(-50.0f, -50.0f, -50.0f);

    Math::Transform storedLocal = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(entity, storedLocal));
    CheckTransformsMatch(storedLocal, MakeTranslation(4.0f, 0.0f, 0.0f));
}

JET_TEST("Placement reads and writes reject invalid, stale, and foreign identities") {
    World world(WorldId{23}, 1);
    World other(WorldId{24}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId stale = world.CreateEntity();
    JET_CHECK(world.DestroyEntity(stale));
    WorldTestAccess::FlushPendingRelease(world);

    const EntityId foreign = other.CreateEntity();
    JET_CHECK(other.SetLocalTransform(foreign, MakeTranslation(5.0f, 5.0f, 5.0f)));

    // The slot `stale` used is now reoccupied; the witness proves no rejected
    // operation reached it.
    const EntityId witness = world.CreateEntity();
    JET_CHECK(witness.index == stale.index);
    JET_CHECK(world.SetLocalTransform(witness, MakeTranslation(1.0f, 2.0f, 3.0f)));
    world.UpdateTransforms();

    Math::Mat4 witnessBefore = Math::Mat4::identity();
    JET_CHECK(world.GetWorldMatrix(witness, witnessBefore));

    const EntityId invalid{};
    const Math::Transform poison = MakeTranslation(-99.0f, -99.0f, -99.0f);
    for (const EntityId rejected : {invalid, stale, foreign}) {
        JET_CHECK(!world.SetLocalTransform(rejected, poison));

        // `out` stays exactly as the caller left it on a rejected read.
        Math::Transform localOut = MakeTranslation(-1.0f, -2.0f, -3.0f);
        JET_CHECK(!world.GetLocalTransform(rejected, localOut));
        CheckTransformsMatch(localOut, MakeTranslation(-1.0f, -2.0f, -3.0f));

        Math::Mat4 matrixOut = Math::Mat4::scale(Math::Vec3(7.0f, 7.0f, 7.0f));
        JET_CHECK(!world.GetWorldMatrix(rejected, matrixOut));
        JET_CHECK(MatricesAreBitIdentical(matrixOut,
                                          Math::Mat4::scale(Math::Vec3(7.0f, 7.0f, 7.0f))));
    }

    // Nothing the rejections touched changed the entity occupying that slot.
    Math::Transform witnessLocal = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(witness, witnessLocal));
    CheckTransformsMatch(witnessLocal, MakeTranslation(1.0f, 2.0f, 3.0f));

    Math::Mat4 witnessAfter = Math::Mat4::identity();
    JET_CHECK(world.GetWorldMatrix(witness, witnessAfter));
    JET_CHECK(MatricesAreBitIdentical(witnessAfter, witnessBefore));

    // The other world's entity is likewise untouched.
    Math::Transform foreignLocal = Math::Transform::identity();
    JET_CHECK(other.GetLocalTransform(foreign, foreignLocal));
    CheckTransformsMatch(foreignLocal, MakeTranslation(5.0f, 5.0f, 5.0f));
}

JET_TEST("A root entity's world placement is its local placement alone") {
    World world(WorldId{25}, 1);
    JET_CHECK(WorldTestAccess::BeginPlay(world));

    const EntityId entity = world.CreateEntity();
    const Math::Transform local =
        MakeTrs(Math::Vec3(10.0f, 0.0f, 0.0f), Math::Quaternion::rotationZ(kHalfPiRadians),
                Math::Vec3(2.0f, 3.0f, 1.0f));
    JET_CHECK(world.SetLocalTransform(entity, local));

    world.UpdateTransforms();

    Math::Mat4 actual = Math::Mat4::identity();
    JET_CHECK(world.GetWorldMatrix(entity, actual));
    CheckMatricesMatch(actual, ToWorldMatrix(local));
}

} // namespace
