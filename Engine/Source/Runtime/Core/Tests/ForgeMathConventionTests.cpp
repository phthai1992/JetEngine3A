#include "Core/Public/Math.h"
#include "TestFramework.h"

#include <array>
#include <cmath>
#include <cstddef>

namespace {

using JetEngine::Math::Mat4;
using JetEngine::Math::Quaternion;
using JetEngine::Math::Vec3;
using JetEngine::Math::Vec4;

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

void CheckVector(const Vec4& actual, const ExpectedScalars& expected) {
    JET_CHECK(expected.count == 4);
    CheckScalar(actual.getX(), expected.values[0]);
    CheckScalar(actual.getY(), expected.values[1]);
    CheckScalar(actual.getZ(), expected.values[2]);
    CheckScalar(actual.getW(), expected.values[3]);
}

void CheckMatrix(const Mat4& actual, const ExpectedScalars& expected) {
    JET_CHECK(expected.count == 16);
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            const std::size_t index = static_cast<std::size_t>(column * 4 + row);
            CheckScalar(actual.getElem(column, row), expected.values[index]);
        }
    }
}

Mat4 MakeTrs(const Vec3& translation, const Quaternion& rotation, const Vec3& scale) {
    return Mat4::translation(translation) * Mat4::rotation(rotation) * Mat4::scale(scale);
}

} // namespace

JET_TEST("Forge Math Convention - Identity") {
    const Mat4 identity = Mat4::identity();
    const Vec4 input(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 actual = identity * input;
    CheckVector(actual, kExpected[0]);
}

JET_TEST("Forge Math Convention - Translation") {
    const Mat4 translation = Mat4::translation(Vec3(2.0f, -3.0f, 4.0f));
    const Vec4 input(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 actual = translation * input;
    CheckVector(actual, kExpected[1]);
}

JET_TEST("Forge Math Convention - Quaternion Rotation") {
    const Quaternion rotation = Quaternion::rotationZ(kHalfPiRadians);
    const Mat4 rotationMatrix = Mat4::rotation(rotation);
    const Vec4 direction(1.0f, 0.0f, 0.0f, 0.0f);
    const Vec4 actual = rotationMatrix * direction;
    CheckVector(actual, kExpected[2]);
}

JET_TEST("Forge Math Convention - TRS") {
    const Vec3 translation(10.0f, 0.0f, 0.0f);
    const Quaternion rotation = Quaternion::rotationZ(kHalfPiRadians);
    const Vec3 scale(2.0f, 3.0f, 1.0f);
    const Mat4 trs = MakeTrs(translation, rotation, scale);
    const Vec4 input(1.0f, 0.0f, 0.0f, 1.0f);
    const Vec4 actual = trs * input;
    CheckVector(actual, kExpected[3]);
}

JET_TEST("Forge Math Convention - Inverse") {
    const Vec3 translation(3.0f, -2.0f, 5.0f);
    const Quaternion rotation = Quaternion::rotationZ(0.375f);
    const Vec3 scale(2.0f, 3.0f, 4.0f);
    const Mat4 trs = MakeTrs(translation, rotation, scale);
    const Mat4 actual = inverse(trs) * trs;
    CheckMatrix(actual, kExpected[4]);
}

JET_TEST("Forge Math Convention - Parent Child") {
    const Mat4 parentTranslation = Mat4::translation(Vec3(5.0f, 0.0f, 0.0f));
    const Quaternion parentRotation = Quaternion::rotationZ(kHalfPiRadians);
    const Mat4 parentWorld = parentTranslation * Mat4::rotation(parentRotation);
    const Mat4 childLocal = Mat4::translation(Vec3(2.0f, 0.0f, 0.0f));
    const Vec4 origin(0.0f, 0.0f, 0.0f, 1.0f);
    const Vec4 actual = (parentWorld * childLocal) * origin;
    CheckVector(actual, kExpected[5]);
}
