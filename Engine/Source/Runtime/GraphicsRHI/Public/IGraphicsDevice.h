#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "RenderSurfaceDesc.h"
#include "RuntimeResult.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::GraphicsRHI {

// GraphicsRHI owns backend devices, queues, frame objects, and all native resource
// objects. A caller owns each returned BufferHandle/PipelineHandle and must destroy
// it on this same device before Shutdown. Frame-owned handles are borrowed only.
// All methods are main-thread-only in the initial runtime.
class IGraphicsDevice {
public:
    virtual ~IGraphicsDevice() = default;

    virtual Core::RuntimeResult Initialize() = 0;
    virtual Core::RuntimeResult WaitIdle() = 0;
    virtual void Shutdown() noexcept = 0;

    // In/out: caller supplies extent/generation; device supplies format/image count.
    // A zero-sized extent is not loadable and should be handled as a skipped surface.
    virtual Core::RuntimeResult LoadRenderSurface(RenderSurfaceDesc& surface) = 0;
    virtual void UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept = 0;

    // initialData is borrowed for this call and must contain exactly initialDataSize
    // readable bytes. The device completes/copies any required upload before it may
    // release the caller's data.
    virtual Core::RuntimeResult CreateBuffer(const BufferDesc& desc, const void* initialData,
                                             std::size_t initialDataSize,
                                             BufferHandle& outBuffer) = 0;
    virtual void DestroyBuffer(BufferHandle buffer) noexcept = 0;

    // Replaces the whole contents of a buffer created with
    // MemoryUsage::CpuToGpu. `data` is borrowed for this call and copied
    // before it returns; neither the pointer nor the bytes are retained.
    // Rejects a size that does not match the buffer's declared byte size, and
    // a buffer that was not created for CPU writes.
    virtual Core::RuntimeResult UpdateBuffer(BufferHandle buffer, const void* data,
                                             std::size_t byteSize) = 0;

    virtual Core::RuntimeResult CreateGraphicsPipeline(const GraphicsPipelineDesc& desc,
                                                       PipelineHandle& outPipeline) = 0;
    virtual void DestroyGraphicsPipeline(PipelineHandle pipeline) noexcept = 0;

    // Ready grants a lease in outFrame until SubmitFrame or DiscardFrame. Skipped is
    // normal for an unusable surface and leaves outFrame invalid. On Failed, the
    // returned result carries the named diagnostic and outFrame is invalid.
    virtual FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                            FrameContext& outFrame) = 0;
    virtual Core::RuntimeResult SubmitFrame(FrameContext& frame) = 0;
    virtual void DiscardFrame(FrameContext& frame) noexcept = 0;

protected:
    IGraphicsDevice() = default;
    IGraphicsDevice(const IGraphicsDevice&) = default;
    IGraphicsDevice& operator=(const IGraphicsDevice&) = default;
};

} // namespace JetEngine::GraphicsRHI
