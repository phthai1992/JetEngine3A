#pragma once

#include "Core/Public/Math.h"

namespace JetEngine::RenderCore {

// Affine inverse of a viewpoint's world placement. Correct under non-uniform
// scale; a transpose-based inverse is not, and the difference is invisible
// until something is scaled.
[[nodiscard]] Math::Mat4 MakeViewFromWorld(const Math::Mat4& viewpointWorld);

// Left-handed perspective, no reverse-Z: JetEngine has no depth buffer yet.
// Converts to the foundation's horizontal-field-of-view and inverse-aspect
// parameters internally (research R1), so callers state the conventional form:
// vertical field of view and width-over-height aspect.
//
// Returns identity -- a visible failure rather than an undefined image -- for
// a non-finite or non-positive field of view, a non-finite or non-positive
// aspect ratio, a non-finite plane, or a near plane at or beyond the far
// plane. Non-finite matters: a zero-height extent divides to an infinite
// aspect and a zero-size extent to NaN, and neither is caught by a
// non-positive check alone.
[[nodiscard]] Math::Mat4 MakePerspective(float verticalFovRadians, float aspectRatio,
                                         float nearPlane, float farPlane);

} // namespace JetEngine::RenderCore
