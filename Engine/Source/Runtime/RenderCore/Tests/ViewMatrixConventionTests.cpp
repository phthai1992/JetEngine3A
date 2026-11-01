#include "TestFramework.h"

#include "ViewMatrices.h"

#include <cmath>
#include <limits>

// Pins the view and projection conventions on both instruction sets: this
// suite runs on Windows (SSE) and Android arm64 (NEON) through the same
// sources, in the same shape as the transform-convention tests from feature
// 003. An unpinned matrix produces an image that looks plausible and is
// wrong (research R1).

namespace {

using JetEngine::RenderCore::TryMakePerspective;
using JetEngine::RenderCore::TryMakeViewFromWorld;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;

Math::Mat4 MakePerspective(float fov, float aspect, float nearPlane, float farPlane) {
    auto output = Math::Mat4::identity();
    JET_CHECK(TryMakePerspective(fov, aspect, nearPlane, farPlane, output));
    return output;
}

Math::Mat4 MakeViewFromWorld(const Math::Mat4& placement) {
    auto output = Math::Mat4::identity();
    JET_CHECK(TryMakeViewFromWorld(placement, output));
    return output;
}

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

void CheckMatricesMatch(const Math::Mat4& actual, const Math::Mat4& expected) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CheckScalar(actual.getElem(column, row), expected.getElem(column, row));
        }
    }
}

void CheckMatrixIsIdentity(const Math::Mat4& actual) {
    CheckMatricesMatch(actual, Math::Mat4::identity());
}

// A placement with translation, rotation, and non-uniform scale. Non-uniform
// scale is the case that separates a correct affine inverse from a
// transpose-based one, so a fixture without it proves nothing.
Math::Mat4 MakeScaledPlacement() {
    return Math::Mat4::translation(Math::Vec3(2.5f, -3.25f, 4.75f)) *
           Math::Mat4::rotation(Math::Quaternion::rotationZ(0.7f)) *
           Math::Mat4::scale(Math::Vec3(2.0f, 3.0f, 0.5f));
}

} // namespace

JET_TEST("MakeViewFromWorld round-trips translation, rotation, and non-uniform scale") {
    const Math::Mat4 world = MakeScaledPlacement();
    const Math::Mat4 view = MakeViewFromWorld(world);

    CheckMatrixIsIdentity(view * world);
    CheckMatrixIsIdentity(world * view);

    // A world-space point maps into view space and back to itself.
    const Math::Vec4 point(1.0f, -2.0f, 3.0f, 1.0f);
    const Math::Vec4 roundTripped = world * (view * point);
    CheckScalar(roundTripped.getX(), point.getX());
    CheckScalar(roundTripped.getY(), point.getY());
    CheckScalar(roundTripped.getZ(), point.getZ());
    CheckScalar(roundTripped.getW(), point.getW());
}

JET_TEST("MakePerspective matches the hand-computed left-handed reverse-Z matrix") {
    const float verticalFov = 1.0f;
    const float aspect = 16.0f / 9.0f;
    const float nearPlane = 0.1f;
    const float farPlane = 100.0f;
    const Math::Mat4 actual = MakePerspective(verticalFov, aspect, nearPlane, farPlane);

    // Left-handed reverse-Z, computed from the conventional inputs. The
    // horizontal scale is cot(halfVerticalFov) / aspect and the vertical scale
    // cot(halfVerticalFov) -- which is exactly what the foundation's
    // horizontal-FOV, inverse-aspect parameters must reduce back to; this
    // assertion is what pins the conversion (research R1).
    //
    // These two framing expressions are the 006 expectations, unchanged
    // character for character: reverse-Z rewrites only the Z column, so a
    // change here would mean the switch disturbed the framing.
    const float tanHalfVertical = std::tan(verticalFov * 0.5f);
    const float expectedColumn0Row0 = 1.0f / (tanHalfVertical * aspect);
    const float expectedColumn1Row1 = 1.0f / tanHalfVertical;

    // The two cells reverse-Z rewrites, recomputed from the research R1
    // algebra -- never from the function's own output:
    //     col2.z := col2.w - col2.z = 1 - zFar/(zFar-zNear) = -zNear/(zFar-zNear)
    //     col3.z := -col3.z         =                       +zNear*zFar/(zFar-zNear)
    // In 006 these were +zFar/(zFar-zNear) and -zNear*zFar/(zFar-zNear); the
    // sign of each flips and the numerator of the first becomes zNear.
    const float expectedColumn2Row2 = -nearPlane / (farPlane - nearPlane);
    const float expectedColumn3Row2 = nearPlane * farPlane / (farPlane - nearPlane);

    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float expected = 0.0f;
            if (column == 0 && row == 0) { expected = expectedColumn0Row0; }
            if (column == 1 && row == 1) { expected = expectedColumn1Row1; }
            if (column == 2 && row == 2) { expected = expectedColumn2Row2; }
            if (column == 2 && row == 3) { expected = 1.0f; }
            if (column == 3 && row == 2) { expected = expectedColumn3Row2; }
            CheckScalar(actual.getElem(column, row), expected);
        }
    }
}

// The projection half of the convention pin (research R5). If MakePerspective
// ever returns to a forward-Z mapping while the backend still compares
// GreaterEqual, the far item wins every overlap on screen -- an image that
// looks plausible and is wrong. This test fails first, and by name.
JET_TEST("The near plane projects to NDC depth 1 and the far plane to 0") {
    const float nearPlane = 0.1f;
    const float farPlane = 100.0f;
    const Math::Mat4 projection = MakePerspective(1.0f, 16.0f / 9.0f, nearPlane, farPlane);

    // Off-axis on purpose: the depth mapping must not depend on where in the
    // frame the point sits. View space is left-handed, so the view-space Z of
    // a point on a depth plane is that plane's distance.
    const Math::Vec4 atNear(0.37f, -0.21f, nearPlane, 1.0f);
    const Math::Vec4 atFar(-1.9f, 4.5f, farPlane, 1.0f);

    const Math::Vec4 nearClip = projection * atNear;
    const Math::Vec4 farClip = projection * atFar;

    // Clip w is the view-space depth itself (col2.w == 1), so the perspective
    // divide is by the distance -- asserted here rather than assumed, because
    // it is what makes the NDC depths below meaningful.
    CheckScalar(nearClip.getW(), nearPlane);
    CheckScalar(farClip.getW(), farPlane);

    CheckScalar(nearClip.getZ() / nearClip.getW(), 1.0f);
    CheckScalar(farClip.getZ() / farClip.getW(), 0.0f);
}

JET_TEST("NV1 projection rejects invalid domains with unchanged output") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const float cases[][4] = {
        {0,1,0.1f,100}, {-1,1,0.1f,100}, {3.14159274f,1,0.1f,100},
        {4,1,0.1f,100}, {nan,1,0.1f,100}, {inf,1,0.1f,100},
        {1,0,0.1f,100}, {1,-1,0.1f,100}, {1,nan,0.1f,100}, {1,inf,0.1f,100},
        {1,1,0,100}, {1,1,-1,100}, {1,1,1,1}, {1,1,100,1},
        {1,1,nan,100}, {1,1,inf,100}, {1,1,0.1f,nan}, {1,1,0.1f,inf}
    };
    const auto sentinel = Math::Mat4::translation(Math::Vec3(7,8,9));
    for (const auto& values : cases) {
        auto output = sentinel;
        const auto result = TryMakePerspective(values[0], values[1], values[2], values[3], output);
        JET_CHECK(!result);
        JET_CHECK(result.Code() == JetEngine::Core::RuntimeResultCode::InvalidArgument);
        CheckMatricesMatch(output, sentinel);
    }
}

JET_TEST("NV1 affine view rejects singular non-affine and non-finite inputs unchanged") {
    const auto sentinel = Math::Mat4::translation(Math::Vec3(7,8,9));
    for (int kind = 0; kind < 5; ++kind) {
        auto input = Math::Mat4::identity();
        if (kind == 0) { input.setElem(0,0,0.0f); }
        if (kind == 1) { input.setElem(0,3,2e-6f); }
        if (kind == 2) { input.setElem(3,1,std::numeric_limits<float>::quiet_NaN()); }
        if (kind == 3) { input.setElem(1,1,std::numeric_limits<float>::infinity()); }
        if (kind == 4) {
            input = Math::Mat4::scale(Math::Vec3(1e-20f,1e-20f,1e-20f));
            input.setElem(3,0,1e30f); // inverse translation overflows float32
        }
        auto output = sentinel;
        JET_CHECK(!TryMakeViewFromWorld(input, output));
        CheckMatricesMatch(output, sentinel);
    }
}

JET_TEST("NV1 rcond exact boundary and uniform scales follow the binary64 oracle") {
    for (int exponent : {-20, 20}) {
        const float scale = std::ldexp(1.0f, exponent);
        const auto view = MakeViewFromWorld(Math::Mat4::scale(Math::Vec3(scale,scale,scale)));
        for (int axis = 0; axis < 3; ++axis) {
            const float expected = std::ldexp(1.0f, -exponent);
            JET_CHECK(std::fabs(static_cast<float>(view.getElem(axis,axis)) - expected) <=
                      1e-6f + 2e-5f * std::fabs(expected));
        }
    }
    for (int exponent : {-16,-17,-18}) {
        auto output = Math::Mat4::identity();
        const auto input = Math::Mat4::scale(Math::Vec3(1,1,std::ldexp(1.0f,exponent)));
        const auto result = TryMakeViewFromWorld(input, output);
        JET_CHECK(result.Succeeded() == (exponent == -16));
    }
    const auto large = Math::Mat4::translation(Math::Vec3(1e30f,-1e30f,1e30f));
    const auto view = MakeViewFromWorld(large);
    JET_CHECK(static_cast<float>(view.getElem(3,0)) == -1e30f);
}

JET_TEST("NV1 projection avoids intermediate overflow for finite representable output") {
    const auto projection = MakePerspective(1.0f, 1.0f, 1e20f, 2e20f);
    JET_CHECK(std::isfinite(static_cast<float>(projection.getElem(3,2))));
    JET_CHECK(std::fabs(static_cast<float>(projection.getElem(3,2)) / 2e20f - 1.0f) < 2e-5f);
}
