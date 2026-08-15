#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "IGraphicsDevice.h"
#include "RenderScene.h"
#include "RenderSurfaceDesc.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <memory>

namespace JetEngine::Renderer {

// Turns the frame's RenderScene snapshot into draw commands. Deliberately the
// same lifecycle shape as the BuiltinTriangle it replaces, so the migration is
// a change of data source rather than of structure, and the existing
// presentation-surface lifecycle tests keep applying unchanged.
//
// Owns its GPU resources and must release them before the graphics device is
// shut down. `device` is borrowed for the object's whole life; `frame` is
// borrowed for one Render call and is invalid after submission or discard.
// The snapshot is borrowed for one Render call within its validity window
// (start of Extract to end of Render, same frame).
class SceneRenderer final {
public:
    SceneRenderer();
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(GraphicsRHI::IGraphicsDevice& device,
                                                 const GraphicsRHI::RenderSurfaceDesc& surface);
    [[nodiscard]] Core::RuntimeResult LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface);
    void UnloadSurface(std::uint64_t surfaceGeneration) noexcept;

    // Reads the snapshot only. Never touches World, never mutates the scene.
    // Composes projection * view once per frame, not once per item -- the
    // column-vector order the pinned math library uses; SceneRendererTests
    // asserts the composed result against a CPU-computed expectation.
    [[nodiscard]] Core::RuntimeResult Render(const RenderCore::RenderScene& scene,
                                             GraphicsRHI::FrameContext& frame);

    void Shutdown() noexcept;

private:
    struct Constants; // the CPU mirror of the shader constant block (private)

    GraphicsRHI::IGraphicsDevice* device_ = nullptr;
    GraphicsRHI::BufferHandle vertexBuffer_{};
    GraphicsRHI::BufferHandle sceneConstants_{};
    GraphicsRHI::PipelineHandle pipeline_{};
    std::unique_ptr<Constants> constants_;
    std::uint64_t surfaceGeneration_ = 0;
};

} // namespace JetEngine::Renderer
