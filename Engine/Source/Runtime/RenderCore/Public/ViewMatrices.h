#pragma once

#include "Core/Public/Math.h"
#include "RuntimeResult.h"

namespace JetEngine::RenderCore {

// Affine inverse of a viewpoint's world placement. Correct under non-uniform
// scale; a transpose-based inverse is not, and the difference is invisible
// until something is scaled.
[[nodiscard]] Core::RuntimeResult TryMakeViewFromWorld(const Math::Mat4& viewpointWorld,
                                                      Math::Mat4& output);

// Right-handed OpenGL clip-space perspective (+X right, +Y up, -Z camera
// forward, NDC z in [-1, 1]): the near plane (z = -nearPlane) maps to NDC -1
// and the far plane (z = -farPlane) maps to NDC +1, matching
// filament::Camera::setCustomProjection (ADR-0030 D2). Pinned by
// ViewMatrixConventionTests on both instruction sets.
//
// Callers state the conventional form: vertical field of view in radians and
// width-over-height aspect ratio.
//
// NV1 requires finite 0 < vertical FOV < pi, aspect > 0 and 0 < near < far.
// Both checked functions return InvalidArgument with unchanged output on
// failure. The view requires affine finite input and linear rcond > 2^-17;
// translation is excluded from conditioning. No identity fallback is provided.
[[nodiscard]] Core::RuntimeResult TryMakePerspective(float verticalFovRadians, float aspectRatio,
                                                     float nearPlane, float farPlane,
                                                     Math::Mat4& output);

} // namespace JetEngine::RenderCore
