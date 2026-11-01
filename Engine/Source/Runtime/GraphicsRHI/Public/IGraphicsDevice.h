#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "GraphicsContent.h"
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
    // Per-frame replacements require the active recording lease, after its
    // slot fence has completed. Creation-time bytes use CreateBuffer instead.
    virtual Core::RuntimeResult UpdateBuffer(BufferHandle buffer, const void* data,
                                             std::size_t byteSize) = 0;

    virtual Core::RuntimeResult CreateGraphicsPipeline(const GraphicsPipelineDesc& desc,
                                                       PipelineHandle& outPipeline) = 0;
    virtual void DestroyGraphicsPipeline(PipelineHandle pipeline) noexcept = 0;

    // Declared content capabilities fail explicitly until implemented. Default
    // stubs allocate nothing and preserve all caller outputs (ADR0015 / EO1).
    virtual GraphicsCapabilities Capabilities() const noexcept { return {}; }
    virtual std::uint64_t DeviceEpoch() const noexcept { return 0; }
    // Lost is native-confirmed failure, never a completed upload. A successful
    // teardown wait may certify safe native release on a lost device while
    // Health remains Lost and completion tickets remain failed.
    virtual DeviceHealth Health() const noexcept { return DeviceHealth::Unknown; }
    virtual Core::RuntimeResult QueryResourceStats(GraphicsResourceStats&)const {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.ResourceStats");
    }
    virtual Core::RuntimeResult CreateBindingLayout(const BindingLayoutDesc& desc,BindingLayoutHandle&) {
        if(auto valid=ValidateBindingLayout(desc);!valid){return valid;}
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreateBindingLayout");
    }
    virtual Core::RuntimeResult CreateBindingSet(const BindingSetDesc&,BindingSetHandle&) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreateBindingSet");
    }
    virtual Core::RuntimeResult CreateSampler(const SamplerDesc&,SamplerHandle&) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreateSampler");
    }
    virtual Core::RuntimeResult CreateTexture2D(const Texture2DDesc&,const TextureMipData*,std::size_t,
                                               TextureHandle&,UploadTicket&) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreateTexture2D");
    }
    virtual Core::RuntimeResult UploadBuffer(const BufferDesc&,const void*,std::size_t,BufferHandle&,UploadTicket&) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.UploadBuffer");
    }
    // Upload inputs are copied before the creation call returns. Resource and
    // ticket ownership are separate: retain each ticket until terminal, then
    // ReleaseUpload. Cancel stops unsubmitted copies; resource destruction is
    // explicit and submission-pinned storage still waits for native completion.
    virtual Core::RuntimeResult PollUpload(UploadTicket,UploadStatus&) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.PollUpload");
    }
    virtual Core::RuntimeResult CancelUpload(UploadTicket) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CancelUpload");
    }
    virtual Core::RuntimeResult ReleaseUpload(UploadTicket) {
        return ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.ReleaseUpload");
    }
    virtual void DestroyTexture(TextureHandle) noexcept {}
    virtual void DestroySampler(SamplerHandle) noexcept {}
    virtual void DestroyBindingLayout(BindingLayoutHandle) noexcept {}
    virtual void DestroyBindingSet(BindingSetHandle) noexcept {}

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
