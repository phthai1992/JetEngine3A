#pragma once

#include "GraphicsTypes.h"

#include <cstdint>

namespace JetEngine::GraphicsRHI {

// Borrowed through FrameContext for one frame. Implementations own all native
// command objects. Callers may record commands but must not retain this interface.
class ICommandList {
public:
    virtual ~ICommandList() = default;

    virtual void SetRenderTarget(RenderTargetHandle renderTarget) = 0;
    virtual void ClearRenderTarget(RenderTargetHandle renderTarget, const Color& color) = 0;
    virtual void BindGraphicsPipeline(PipelineHandle pipeline) = 0;
    virtual void BindVertexBuffer(BufferHandle buffer, std::uint32_t stride,
                                  std::uint64_t byteOffset = 0) = 0;
    virtual void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex = 0) = 0;

protected:
    ICommandList() = default;
    ICommandList(const ICommandList&) = default;
    ICommandList& operator=(const ICommandList&) = default;
};

} // namespace JetEngine::GraphicsRHI
