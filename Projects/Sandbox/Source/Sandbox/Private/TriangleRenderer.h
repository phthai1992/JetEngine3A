#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "IGraphicsDevice.h"
#include "RenderSurfaceDesc.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::Sandbox::Private {

// Sandbox-owned render proof. It is not part of the reusable Engine renderer.
class TriangleRenderer final {
public:
    TriangleRenderer() = default;
    ~TriangleRenderer();
    TriangleRenderer(const TriangleRenderer&) = delete;
    TriangleRenderer& operator=(const TriangleRenderer&) = delete;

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

} // namespace JetEngine::Sandbox::Private
