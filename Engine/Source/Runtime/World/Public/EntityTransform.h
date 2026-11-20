#pragma once

#include "Core/Public/Math.h"

namespace JetEngine::World {

// Composes a local placement into a matrix using the pinned convention
// (ADR-0030): translation * rotation * scale, rotation as a
// quaternion in radians. The same expectations are asserted in
// Core/Tests/CoreMathConventionTests.cpp and mirrored by WorldTests.
//
// All JetEngine::Math value types have deterministic safe default
// initialization (Math::Transform defaults to identity, Math::Mat4 to identity).
// Compare floats with an epsilon.
[[nodiscard]] inline Math::Mat4 ToWorldMatrix(const Math::Transform& local) {
    return Math::Mat4::Translation(local.translation) * Math::Mat4::Rotation(local.rotation) *
           Math::Mat4::Scale(local.scale);
}

} // namespace JetEngine::World
