#pragma once
#include "ForgeResourceRegistry.h"
#include "GpuUploadQueue.h"
#include "NativeGpuQueue.h"
#include "Common_3/Utilities/RingBuffer.h"
namespace JetEngine::ForgeBackend::Private {
// One graphics queue; private upload command pools/fences and persistent
// staging slots. No World, asset identity, producer pointer or worker callback.
class ForgeUploadService final {
public:
    ForgeUploadService(ForgeResourceRegistry&,GpuUseLimits,GpuUploadLimits);
    Core::RuntimeResult Initialize(Renderer*,Queue*);
    void ShutdownAfterIdle() noexcept;
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&,const void*,std::size_t,GraphicsRHI::BufferHandle&,GraphicsRHI::UploadTicket&);
    Core::RuntimeResult CreateTexture(const GraphicsRHI::Texture2DDesc&,const GraphicsRHI::TextureMipData*,std::size_t,GraphicsRHI::TextureHandle&,GraphicsRHI::UploadTicket&);
    Core::RuntimeResult PumpForFrame();
    NativeGpuResult PollCompletions();
    void ObserveIdle() noexcept;
    void DeviceFailed() noexcept {uploads_.FailAll();}
    Core::RuntimeResult Poll(GraphicsRHI::UploadTicket ticket,GraphicsRHI::UploadStatus& status){uploads_.Observe(resources_.Usage());return uploads_.Poll(ticket,status);}
    Core::RuntimeResult Cancel(GraphicsRHI::UploadTicket ticket){return uploads_.Cancel(ticket);}
    Core::RuntimeResult Release(GraphicsRHI::UploadTicket ticket){return uploads_.Release(ticket);}
    void CancelResource(GpuUseId id) noexcept{uploads_.CancelResource(id);}
    bool HasUnsubmitted()const noexcept{return uploads_.HasUnsubmitted();}
    GpuUploadStats Stats()const noexcept{return uploads_.Stats();}
    std::uint64_t MappedStagingBytes()const noexcept{std::uint64_t bytes=0;for(const auto& slot:staging_)bytes+=slot.bytes;return bytes;}
    NativeGpuResult LastFailure()const noexcept{return failure_;}
private:
    struct Staging final {Buffer* buffer=nullptr;GpuUseId use{};std::uint64_t bytes=0;};
    Core::RuntimeResult NativeError(const char*,NativeGpuResult);
    bool Record(Cmd*,Buffer*,const UploadCopyPlan&);
    ForgeResourceRegistry& resources_;GpuUseLimits limits_;GpuUploadQueue uploads_;
    Renderer* renderer_=nullptr;Queue* queue_=nullptr;GpuCmdRing ring_{};
    std::array<Staging,kFramesInFlight> staging_{};
    std::array<std::uint64_t,kFramesInFlight> serials_{};
    NativeGpuResult failure_{NativeGpuStatus::Success,0};bool initialized_=false;
};
}
