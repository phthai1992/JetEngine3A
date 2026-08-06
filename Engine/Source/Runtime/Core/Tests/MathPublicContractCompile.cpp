#include "Core/Public/Math.h"
#include "TestFramework.h"

#include <cmath>
#include <type_traits>

using JetEngine::Math::Mat3;
using JetEngine::Math::Mat4;
using JetEngine::Math::MatrixTransform;
using JetEngine::Math::Quaternion;
using JetEngine::Math::Transform;
using JetEngine::Math::Vec2;
using JetEngine::Math::Vec3;
using JetEngine::Math::Vec4;

static_assert(std::is_same_v<Vec2, ::vec2>);
static_assert(std::is_same_v<Vec3, ::vec3>);
static_assert(std::is_same_v<Vec4, ::vec4>);
static_assert(std::is_same_v<Quaternion, ::Quat>);
static_assert(std::is_same_v<Mat3, ::mat3>);
static_assert(std::is_same_v<Mat4, ::mat4>);
static_assert(std::is_same_v<MatrixTransform, ::Transform3>);
static_assert(std::is_same_v<Transform, ::AffineTransform>);

namespace {

[[maybe_unused]] float CompileEveryAliasAndInlineOperation() {
    const Vec2 vector2(1.0f, 2.0f);
    const Vec2 vector2Result = vector2 + Vec2(3.0f, 4.0f);

    const Vec3 vector3(1.0f, 2.0f, 3.0f);
    const Vec3 vector3Result = vector3 * 2.0f;

    const Vec4 vector4(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 vector4Result = vector4 + Vec4(4.0f, 3.0f, 2.0f, 0.0f);

    const Quaternion quaternion = Quaternion::rotationZ(0.25f);
    const Quaternion quaternionResult = quaternion * Quaternion::identity();

    const Mat3 matrix3 = Mat3::rotation(quaternion);
    const Vec3 matrix3Result = matrix3 * vector3;

    const Mat4 matrix4 = Mat4::translation(Vec3(2.0f, -3.0f, 4.0f));
    const Vec4 matrix4Result = matrix4 * vector4;

    const MatrixTransform matrixTransform =
        MatrixTransform::translation(Vec3(2.0f, -3.0f, 4.0f));
    const Vec3 matrixTransformResult = matrixTransform * vector3;

    Transform transform = Transform::identity();
    transform.translation = Vec3(2.0f, -3.0f, 4.0f);
    transform.rotation = quaternion;
    transform.scale = Vec3(2.0f, 3.0f, 1.0f);
    const Mat4 transformResult = Mat4(transform.rotation, transform.translation) *
                                 Mat4::scale(transform.scale);

    return vector2Result.getX() + vector3Result.getY() + vector4Result.getW() +
           quaternionResult.getW() + matrix3Result.getZ() +
           matrix4Result.getW() + matrixTransformResult.getX() +
           transformResult.getCol3().getW();
}

} // namespace

JET_TEST("Forge Math Quickstart Consumer") {
    constexpr float epsilon = 1e-5f;
    constexpr float halfPiRadians = 1.57079632679489661923f;

    const Mat4 identity = Mat4::identity();
    const Mat4 translation = Mat4::translation(Vec3(10.0f, 0.0f, 0.0f));
    const Quaternion rotation = Quaternion::rotationZ(halfPiRadians);
    const Mat4 scale = Mat4::scale(Vec3(2.0f, 3.0f, 1.0f));
    const Mat4 trs = translation * Mat4::rotation(rotation) * scale;

    const Vec4 identityResult = identity * Vec4(1.0f, 2.0f, 3.0f, 1.0f);
    const Vec4 trsResult = trs * Vec4(1.0f, 0.0f, 0.0f, 1.0f);

    JET_CHECK(std::fabs(identityResult.getX() - 1.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.getY() - 2.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.getZ() - 3.0f) <= epsilon);
    JET_CHECK(std::fabs(identityResult.getW() - 1.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.getX() - 10.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.getY() - 2.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.getZ() - 0.0f) <= epsilon);
    JET_CHECK(std::fabs(trsResult.getW() - 1.0f) <= epsilon);
}
