#pragma once

#include "Core/Public/Math.h"

namespace JetEngine::World {

// Composes a local placement into a matrix using the pinned convention
// (ADR-0006, roadmap 003.05): translation * rotation * scale, rotation as a
// quaternion in radians. The same expectations are asserted in
// Core/Tests/ForgeMathConventionTests.cpp and mirrored by WorldTests so the
// convention is measured, not assumed, on both SSE and NEON.
//
// WARNING: the math value types are SIMD-aligned and their default constructors
// deliberately leave garbage. Every Math::Transform and Math::Mat4 in this
// module -- storage, locals, and test fixtures alike -- must be explicitly
// initialized (Math::Transform::identity(), Math::Mat4::identity(), ...).
// Never assume a Math::Vec3 is 12 bytes; compare floats with an epsilon.
[[nodiscard]] inline Math::Mat4 ToWorldMatrix(const Math::Transform& local) {
    return Math::Mat4::translation(local.translation) * Math::Mat4::rotation(local.rotation) *
           Math::Mat4::scale(local.scale);
}

} // namespace JetEngine::World
