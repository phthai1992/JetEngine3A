#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "IGraphicsDevice.h"
#include "RenderSurfaceDesc.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::EngineRuntime::Private {

// TEMPORARY. Draws the sample content engine-side so the public game contract
// (IGameInstance) can drop its graphics device, frame, and render-surface
// members (ADR-0007; see EngineRuntime/README.md for the removal strategy).
// EngineRuntime does not architecturally own GPU resources; this exists only
// because no Renderer module exists yet and the sample must keep rendering
// identically while the contract changes. Do not add scope here -- it must
// stay exactly what TriangleRenderer already did.
class BuiltinTriangle final {
public:
    BuiltinTriangle() = default;
    ~BuiltinTriangle();
    BuiltinTriangle(const BuiltinTriangle&) = delete;
    BuiltinTriangle& operator=(const BuiltinTriangle&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(GraphicsRHI::IGraphicsDevice& device,
                                                 const GraphicsRHI::RenderSurfaceDesc& surface);
    [[nodiscard]] Core::RuntimeResult LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface);
    void UnloadSurface(std::uint64_t surfaceGeneration) noexcept;
    [[nodiscard]] Core::RuntimeResult Render(GraphicsRHI::FrameContext& frame);
    void Shutdown() noexcept;

private:
    GraphicsRHI::IGraphicsDevice* device_ = nullptr;
    GraphicsRHI::BufferHandle vertexBuffer_{};
    GraphicsRHI::PipelineHandle pipeline_{};
    std::uint64_t surfaceGeneration_ = 0;
};

} // namespace JetEngine::EngineRuntime::Private
