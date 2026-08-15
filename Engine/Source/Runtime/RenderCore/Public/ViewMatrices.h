#pragma once

#include "Core/Public/Math.h"

namespace JetEngine::RenderCore {

// Affine inverse of a viewpoint's world placement. Correct under non-uniform
// scale; a transpose-based inverse is not, and the difference is invisible
// until something is scaled.
[[nodiscard]] Math::Mat4 MakeViewFromWorld(const Math::Mat4& viewpointWorld);

// Left-handed REVERSE-Z perspective: the near plane maps to NDC depth 1 and
// the far plane to 0, spending float precision at distance where a uniform
// mapping wastes it. Same inputs, same vertical-FOV/aspect conversion, same
// rejection rules as before; only the produced Z mapping changes. Pinned by
// ViewMatrixConventionTests on both instruction sets: near -> 1 and far -> 0
// asserted through the matrix.
//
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
