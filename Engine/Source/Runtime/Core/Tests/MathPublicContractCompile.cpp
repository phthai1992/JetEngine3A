#include "Core/Public/Math.h"
#include "TestFramework.h"

#include <cmath>
#include <type_traits>

using JetEngine::Math::Mat3;
using JetEngine::Math::Mat4;
using JetEngine::Math::Quaternion;
using JetEngine::Math::Transform;
using JetEngine::Math::Vec2;
using JetEngine::Math::Vec3;
using JetEngine::Math::Vec4;

static_assert(std::is_default_constructible_v<Vec2>);
static_assert(std::is_default_constructible_v<Vec3>);
static_assert(std::is_default_constructible_v<Vec4>);
static_assert(std::is_default_constructible_v<Quaternion>);
static_assert(std::is_default_constructible_v<Mat3>);
static_assert(std::is_default_constructible_v<Mat4>);
static_assert(std::is_default_constructible_v<Transform>);
static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == 16);
static_assert(sizeof(Quaternion) == 16 && alignof(Quaternion) == 16);
static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16);

namespace {

[[maybe_unused]] float CompileEveryTypeAndInlineOperation() {
    const Vec2 vector2(1.0f, 2.0f);
    const Vec2 vector2Result = (vector2 + Vec2(3.0f, 4.0f)).Normalize();

    const Vec3 vector3(1.0f, 2.0f, 3.0f);
    const Vec3 vector3Result = Vec3::Cross(vector3 * 2.0f, Vec3(0.0f, 1.0f, 0.0f));

    const Vec4 vector4(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 vector4Result = vector4 + Vec4(4.0f, 3.0f, 2.0f, 0.0f);

    const Quaternion quaternion = Quaternion::RotationZ(0.25f);
    const Quaternion quaternionResult = (quaternion * Quaternion::Identity()).Normalize();
    const Vec3 rotated = Quaternion::Rotate(quaternionResult, vector3);

    const Mat3 matrix3 = Mat3::Rotation(quaternion);
    const Vec3 matrix3Result = matrix3 * vector3;

    const Mat4 matrix4 = Mat4::Translation(Vec3(2.0f, -3.0f, 4.0f));
    const Vec4 matrix4Result = matrix4 * vector4;

    Transform transform = Transform::Identity();
    transform.translation = Vec3(2.0f, -3.0f, 4.0f);
    transform.rotation = quaternion;
    transform.scale = Vec3(2.0f, 3.0f, 1.0f);
    const Mat4 transformResult = Mat4::Translation(transform.translation) *
                                 Mat4::Rotation(transform.rotation) *
                                 Mat4::Scale(transform.scale);

    return vector2Result.x + vector3Result.y + vector4Result.w +
           quaternionResult.w + rotated.x + matrix3Result.z +
           matrix4Result.w + transformResult.Col(3).w;
}

} // namespace

JET_TEST("Core Math Quickstart Consumer") {
    constexpr float epsilon = 1e-5f;
    constexpr float halfPiRadians = 1.57079632679489661923f;

    const Mat4 identity = Mat4::Identity();
    const Mat4 translation = Mat4::Translation(Vec3(10.0f, 0.0f, 0.0f));
    const Quaternion rotation = Quaternion::RotationZ(halfPiRadians);
    const Mat4 scale = Mat4::Scale(Vec3(2.0f, 3.0f, 1.0f));
    const Mat4 trs = translation * Mat4::Rotation(rotation) * scale;

    const Vec4 identityResult = identity * Vec4(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 trsResult = trs * Vec4(1.0f, 0.0f, 0.0f, 1.0f);

    JET_CHECK(std::fabs(identityResult.x - 1.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.y - 2.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.z - 3.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.w - 1.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.x - 10.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.y - 2.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.z - 0.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.w - 1.0f) <= epsilon);
}
