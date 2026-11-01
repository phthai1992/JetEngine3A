#pragma once

#include "Core/Public/Math.h"
#include "RuntimeResult.h"

namespace JetEngine::RenderCore {

// Affine inverse of a viewpoint's world placement. Correct under non-uniform
// scale; a transpose-based inverse is not, and the difference is invisible
// until something is scaled.
[[nodiscard]] Core::RuntimeResult TryMakeViewFromWorld(const Math::Mat4& viewpointWorld,
                                                      Math::Mat4& output);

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
// NV1 requires finite 0 < vertical FOV < pi, aspect > 0 and 0 < near < far.
// Both checked functions return InvalidArgument with unchanged output on
// failure. The view requires affine finite input and linear rcond > 2^-17;
// translation is excluded from conditioning. No identity fallback is provided.
[[nodiscard]] Core::RuntimeResult TryMakePerspective(float verticalFovRadians, float aspectRatio,
                                                     float nearPlane, float farPlane,
                                                     Math::Mat4& output);

} // namespace JetEngine::RenderCore
