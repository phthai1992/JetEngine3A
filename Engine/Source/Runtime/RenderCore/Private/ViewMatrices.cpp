#include "ViewMatrices.h"

#include <cmath>

namespace JetEngine::RenderCore {

Math::Mat4 MakeViewFromWorld(const Math::Mat4& viewpointWorld) {
    // The full inverse, not the foundation's affineInverse or orthoInverse:
    // orthoInverse is transpose-based and wrong under scale, and affineInverse
    // divides by an approximate reciprocal (sseRecipf) whose ~6e-5 error
    // fails the pinned round-trip epsilon. The general inverse divides
    // exactly, and a world placement's bottom row is (0,0,0,1), so it yields
    // the affine inverse. Once per frame, so the extra cost is irrelevant.
    return inverse(viewpointWorld);
}

Math::Mat4 MakePerspective(float verticalFovRadians, float aspectRatio, float nearPlane,
                           float farPlane) {
    if (!std::isfinite(verticalFovRadians) || verticalFovRadians <= 0.0F ||
        !std::isfinite(aspectRatio) || aspectRatio <= 0.0F || !std::isfinite(nearPlane) ||
        !std::isfinite(farPlane) || nearPlane >= farPlane) {
        return Math::Mat4::identity();
    }
    // The pinned foundation's perspectiveLH_ReverseZ takes a horizontal field
    // of view and the inverse (height-over-width) aspect, exactly as
    // perspectiveLH does; USE_VERTICAL_FIELD_OF_VIEW is 0 in the pinned
    // revision. The conversion is pinned by ViewMatrixConventionTests rather
    // than trusted (research R1), and reverse-Z touches only the two Z-column
    // cells, so the conversion is untouched by the switch.
    const float horizontalFovRadians =
        2.0F * std::atan(std::tan(verticalFovRadians * 0.5F) * aspectRatio);
    return Math::Mat4::perspectiveLH_ReverseZ(horizontalFovRadians, 1.0F / aspectRatio, nearPlane,
                                              farPlane);
}

} // namespace JetEngine::RenderCore
