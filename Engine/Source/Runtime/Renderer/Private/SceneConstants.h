#pragma once

#include "RenderScene.h"

#include <cstddef>

namespace JetEngine::Renderer::Private {

// The CPU mirror of the shader's PerFrame constant block
// (Projects/Sandbox/Content/Shaders/Triangle/Triangle.srt.h). Private to
// Renderer; it is not a contract and no other module may see it.
//
// One view-projection matrix composed once per frame, plus one world matrix
// per snapshot item in snapshot order; the shader selects its row by instance
// index. 8,256 bytes -- inside Vulkan's guaranteed 16 KiB uniform range
// (research R2).
struct SceneConstants {
    // Explicit initialization: the SIMD-aligned math types deliberately leave
    // garbage in a default-constructed value (ADR-0006).
    SceneConstants() {
        viewProjection = Math::Mat4::identity();
        for (Math::Mat4& matrix : world) { matrix = Math::Mat4::identity(); }
    }

    Math::Mat4 viewProjection;
    Math::Mat4 world[RenderCore::kMaxItems];
};

// The two modules cannot drift apart silently: the array length is bound to
// the builder's cap, and the block's size to the exact layout the shader
// declares (129 tightly packed float4x4).
static_assert(sizeof(SceneConstants) / sizeof(Math::Mat4) - 1 == RenderCore::kMaxItems,
              "SceneConstants must carry exactly one world matrix per RenderCore item slot.");
static_assert(sizeof(SceneConstants) == (RenderCore::kMaxItems + 1) * sizeof(Math::Mat4),
              "SceneConstants must stay tightly packed to mirror the shader block.");

} // namespace JetEngine::Renderer::Private
