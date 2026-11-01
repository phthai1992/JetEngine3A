#pragma once

#include "GraphicsTypes.h"
#include "GraphicsContent.h"

#include <cstdint>

namespace JetEngine::GraphicsRHI {

// Borrowed through FrameContext for one frame. Implementations own all native
// command objects. Callers may record commands but must not retain this interface.
class ICommandList {
public:
    virtual ~ICommandList() = default;

    // Signature unchanged. Binds the frame's depth target beside colour
    // whenever the current frame carries one; colour-only frames bind exactly
    // as today. The command list knows its own frame's targets, so depth is
    // never a caller parameter here.
    virtual void SetRenderTarget(RenderTargetHandle renderTarget) = 0;
    // Clears colour to `color`. When depthTarget is valid, also clears depth to
    // the far-plane value of the engine's depth convention. The depth clear
    // value is deliberately NOT a parameter: per-call choice is how a
    // convention gets violated once, silently, in one code path. An invalid
    // depthTarget is exactly today's colour-only clear. The defaults are part
    // of the interface and bind statically at the ICommandList call site;
    // implementations must not redeclare them with different values.
    virtual void ClearRenderTarget(RenderTargetHandle renderTarget, const Color& color,
                                   RenderTargetHandle depthTarget = {}) = 0;
    virtual void BindGraphicsPipeline(PipelineHandle pipeline) = 0;
    virtual void BindVertexBuffer(BufferHandle buffer, std::uint32_t stride,
                                  std::uint64_t byteOffset = 0) = 0;
    // Binds the buffer holding this frame's scene constants. Borrowed: the
    // buffer stays owned by its creator and must outlive the frame. Named for
    // what it is to the engine; the backend's descriptor-set machinery stays
    // private. May be recorded before or after BindGraphicsPipeline within a
    // frame -- the order is deterministic (commands apply as recorded), and a
    // call outside a frame lease records nothing.
    virtual void BindConstantBuffer(BufferHandle buffer) = 0;
    // instanceCount == 0 records nothing. The defaults are part of the
    // interface and are bound statically at the ICommandList call site;
    // implementations must not redeclare them with different values.
    virtual void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex = 0,
                      std::uint32_t instanceCount = 1) = 0;
    virtual Core::RuntimeResult BindIndexBuffer(BufferHandle,IndexFormat,std::uint64_t=0) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.BindIndexBuffer");
    }
    virtual Core::RuntimeResult BindBindingSet(BindingSetHandle) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.BindBindingSet");
    }
    virtual Core::RuntimeResult DrawIndexed(std::uint32_t,std::uint32_t=0,std::int32_t=0,std::uint32_t=1) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.DrawIndexed");
    }

protected:
    ICommandList() = default;
    ICommandList(const ICommandList&) = default;
    ICommandList& operator=(const ICommandList&) = default;
};

} // namespace JetEngine::GraphicsRHI
