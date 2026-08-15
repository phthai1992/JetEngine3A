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

using JetEngine::RenderCore::MakePerspective;
using JetEngine::RenderCore::MakeViewFromWorld;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;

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

JET_TEST("A non-positive field of view returns identity, not a plausible wrong matrix") {
    CheckMatrixIsIdentity(MakePerspective(0.0f, 16.0f / 9.0f, 0.1f, 100.0f));
    CheckMatrixIsIdentity(MakePerspective(-1.0f, 16.0f / 9.0f, 0.1f, 100.0f));
    CheckMatrixIsIdentity(
        MakePerspective(std::numeric_limits<float>::quiet_NaN(), 16.0f / 9.0f, 0.1f, 100.0f));
}

JET_TEST("An inverted or degenerate depth range returns identity") {
    CheckMatrixIsIdentity(MakePerspective(1.0f, 16.0f / 9.0f, 100.0f, 0.1f));
    CheckMatrixIsIdentity(MakePerspective(1.0f, 16.0f / 9.0f, 1.0f, 1.0f));
    CheckMatrixIsIdentity(
        MakePerspective(1.0f, 16.0f / 9.0f, std::numeric_limits<float>::quiet_NaN(), 100.0f));
}

JET_TEST("A zero-sized view extent returns identity in every form a minimized window produces") {
    // Zero width: aspect divides to 0.
    CheckMatrixIsIdentity(MakePerspective(1.0f, 0.0f, 0.1f, 100.0f));
    // Zero height: aspect divides to infinity -- finite-ness, not sign, is
    // what catches this.
    CheckMatrixIsIdentity(
        MakePerspective(1.0f, std::numeric_limits<float>::infinity(), 0.1f, 100.0f));
    // Zero-by-zero: 0/0 is NaN, which no sign check catches either.
    CheckMatrixIsIdentity(
        MakePerspective(1.0f, std::numeric_limits<float>::quiet_NaN(), 0.1f, 100.0f));
    // Negative aspect cannot arise from an extent, but reject it anyway.
    CheckMatrixIsIdentity(MakePerspective(1.0f, -1.0f, 0.1f, 100.0f));
}
