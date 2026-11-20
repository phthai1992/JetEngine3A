#include "Core/Public/Math.h"
#include "TestFramework.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

using JetEngine::Math::Mat3;
using JetEngine::Math::Mat4;
using JetEngine::Math::Quaternion;
using JetEngine::Math::Transform;
using JetEngine::Math::Vec2;
using JetEngine::Math::Vec3;
using JetEngine::Math::Vec4;

static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == 16);
static_assert(sizeof(Quaternion) == 16 && alignof(Quaternion) == 16);
static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16);

constexpr float kEpsilon = 1e-5f;
constexpr float kHalfPiRadians = 1.57079632679489661923f;

struct ExpectedScalars final {
    const char* name;
    std::array<float, 16> values;
    std::size_t count;
};

constexpr std::array<ExpectedScalars, 6> kExpected = {{
    {"Identity", {1.0f, 2.0f, 3.0f, 1.0f}, 4},
    {"Translation", {3.0f, -1.0f, 7.0f, 1.0f}, 4},
    {"Quaternion Rotation", {0.0f, 1.0f, 0.0f, 0.0f}, 4},
    {"TRS", {10.0f, 2.0f, 0.0f, 1.0f}, 4},
    {"Inverse", {1.0f, 0.0f, 0.0f, 0.0f,
                  0.0f, 1.0f, 0.0f, 0.0f,
                  0.0f, 0.0f, 1.0f, 0.0f,
                  0.0f, 0.0f, 0.0f, 1.0f}, 16},
    {"Parent Child", {5.0f, 2.0f, 0.0f, 1.0f}, 4},
}};

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

void CheckVec3(const Vec3& actual, float ex, float ey, float ez) {
    CheckScalar(actual.x, ex);
    CheckScalar(actual.y, ey);
    CheckScalar(actual.z, ez);
}

void CheckVector(const Vec4& actual, const ExpectedScalars& expected) {
    JET_CHECK(expected.count == 4);
    CheckScalar(actual.x, expected.values[0]);
    CheckScalar(actual.y, expected.values[1]);
    CheckScalar(actual.z, expected.values[2]);
    CheckScalar(actual.w, expected.values[3]);
}

void CheckMatrix(const Mat4& actual, const ExpectedScalars& expected) {
    JET_CHECK(expected.count == 16);
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            const std::size_t index = static_cast<std::size_t>(column * 4 + row);
            CheckScalar(actual.Elem(column, row), expected.values[index]);
        }
    }
}

Mat4 MakeTrs(const Vec3& translation, const Quaternion& rotation, const Vec3& scale) {
    return Mat4::Translation(translation) * Mat4::Rotation(rotation) * Mat4::Scale(scale);
}

} // namespace

JET_TEST("Core Math Convention - Default Initialization") {
    const Vec2 v2{};
    CheckScalar(v2.x, 0.0f);
    CheckScalar(v2.y, 0.0f);

    const Vec3 v3{};
    CheckVec3(v3, 0.0f, 0.0f, 0.0f);

    const Vec4 v4{};
    CheckScalar(v4.x, 0.0f);
    CheckScalar(v4.y, 0.0f);
    CheckScalar(v4.z, 0.0f);
    CheckScalar(v4.w, 0.0f);

    const Quaternion q{};
    CheckScalar(q.x, 0.0f);
    CheckScalar(q.y, 0.0f);
    CheckScalar(q.z, 0.0f);
    CheckScalar(q.w, 1.0f);

    const Mat3 m3{};
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) {
            CheckScalar(m3.Elem(col, row), col == row ? 1.0f : 0.0f);
        }
    }

    const Mat4 m4{};
    CheckMatrix(m4, kExpected[4]);

    const Transform t{};
    CheckVec3(t.translation, 0.0f, 0.0f, 0.0f);
    CheckScalar(t.rotation.x, 0.0f);
    CheckScalar(t.rotation.y, 0.0f);
    CheckScalar(t.rotation.z, 0.0f);
    CheckScalar(t.rotation.w, 1.0f);
    CheckVec3(t.scale, 1.0f, 1.0f, 1.0f);
}

JET_TEST("Core Math Convention - Identity") {
    const Mat4 identity = Mat4::Identity();
    const Vec4 input(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 actual = identity * input;
    CheckVector(actual, kExpected[0]);
}

JET_TEST("Core Math Convention - Translation") {
    const Mat4 translation = Mat4::Translation(Vec3(2.0f, -3.0f, 4.0f));
    const Vec4 input(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 actual = translation * input;
    CheckVector(actual, kExpected[1]);
    CheckScalar(translation.Data()[12], 2.0f);
    CheckScalar(translation.Data()[13], -3.0f);
    CheckScalar(translation.Data()[14], 4.0f);
    CheckScalar(translation.Data()[15], 1.0f);
}

JET_TEST("Core Math Convention - Right Handed Rotations") {
    const Vec3 crossXY = Vec3::Cross(Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
    CheckVec3(crossXY, 0.0f, 0.0f, 1.0f);

    const Quaternion rotZ = Quaternion::RotationZ(kHalfPiRadians);
    const Mat4 rotZMatrix = Mat4::Rotation(rotZ);
    const Vec4 direction(1.0f, 0.0f, 0.0f, 0.0f);
    CheckVector(rotZMatrix * direction, kExpected[2]);
    CheckVec3(Quaternion::Rotate(rotZ, Vec3(1.0f, 0.0f, 0.0f)), 0.0f, 1.0f, 0.0f);

    const Quaternion rotX = Quaternion::RotationX(kHalfPiRadians);
    CheckVec3(Quaternion::Rotate(rotX, Vec3(0.0f, 1.0f, 0.0f)), 0.0f, 0.0f, 1.0f);
    CheckVec3(Quaternion::Rotate(rotX, Vec3(0.0f, 0.0f, 1.0f)), 0.0f, -1.0f, 0.0f);

    const Quaternion rotY = Quaternion::RotationY(kHalfPiRadians);
    CheckVec3(Quaternion::Rotate(rotY, Vec3(0.0f, 0.0f, 1.0f)), 1.0f, 0.0f, 0.0f);
    CheckVec3(Quaternion::Rotate(rotY, Vec3(1.0f, 0.0f, 0.0f)), 0.0f, 0.0f, -1.0f);

    const Quaternion rotAxis = Quaternion::RotationAxisAngle(Vec3(0.0f, 0.0f, 2.0f), kHalfPiRadians);
    CheckVec3(Quaternion::Rotate(rotAxis, Vec3(1.0f, 0.0f, 0.0f)), 0.0f, 1.0f, 0.0f);
}

JET_TEST("Core Math Convention - TRS") {
    const Vec3 translation(10.0f, 0.0f, 0.0f);
    const Quaternion rotation = Quaternion::RotationZ(kHalfPiRadians);
    const Vec3 scale(2.0f, 3.0f, 1.0f);
    const Mat4 trs = MakeTrs(translation, rotation, scale);
    const Vec4 input(1.0f, 0.0f, 0.0f, 1.0f);
    const Vec4 actual = trs * input;
    CheckVector(actual, kExpected[3]);
}

JET_TEST("Core Math Convention - Inverse") {
    const Vec3 translation(3.0f, -2.0f, 5.0f);
    const Quaternion rotation = Quaternion::RotationZ(0.375f);
    const Vec3 scale(2.0f, 3.0f, 4.0f);
    const Mat4 trs = MakeTrs(translation, rotation, scale);
    const Mat4 inv = Mat4::Inverse(trs);
    CheckMatrix(inv * trs, kExpected[4]);
    CheckMatrix(trs * inv, kExpected[4]);

    // Singular matrices and non-finite inputs/overflows fall back safely to identity.
    const Mat4 zeroScale = Mat4::Scale(Vec3(1.0f, 0.0f, 1.0f));
    CheckMatrix(Mat4::Inverse(zeroScale), kExpected[4]);

    Mat4 nanOffDiagonal = Mat4::Identity();
    nanOffDiagonal.SetElem(3, 0, std::numeric_limits<float>::quiet_NaN());
    CheckMatrix(Mat4::Inverse(nanOffDiagonal), kExpected[4]);

    Mat4 overflowInverse = Mat4::Scale(Vec3(1e-20f, 1e-20f, 1e-20f));
    overflowInverse.SetElem(3, 0, 1e30f);
    CheckMatrix(Mat4::Inverse(overflowInverse), kExpected[4]);
}

JET_TEST("Core Math Convention - Parent Child") {
    const Mat4 parentTranslation = Mat4::Translation(Vec3(5.0f, 0.0f, 0.0f));
    const Quaternion parentRotation = Quaternion::RotationZ(kHalfPiRadians);
    const Mat4 parentWorld = parentTranslation * Mat4::Rotation(parentRotation);
    const Mat4 childLocal = Mat4::Translation(Vec3(2.0f, 0.0f, 0.0f));
    const Vec4 origin(0.0f, 0.0f, 0.0f, 1.0f);
    const Vec4 actual = (parentWorld * childLocal) * origin;
    CheckVector(actual, kExpected[5]);
}
