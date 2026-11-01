#pragma once
#include "GraphicsContent.h"
#include "GpuUseTracker.h"
#include "UploadMemoryBlock.h"
#include <array>

namespace JetEngine::ForgeBackend::Private {
struct GpuUploadLimits final {
    std::uint64_t copyBytes=64ULL*1024*1024,maxTicket=UINT64_MAX;
    std::uint32_t tickets=64,maxTextureDimension=4096;
};
struct GpuUploadStats final {std::uint64_t copyBytes=0,peakCopyBytes=0;std::uint32_t tickets=0,pending=0;};
enum class UploadResourceKind:std::uint8_t{Buffer,Texture};
struct UploadCopyPlan final {
    GpuUseId resource{};
    std::uint64_t ticket=0,sourceOffset=0,destinationOffset=0,stagingOffset=0,stagedBytes=0,admittedBytes=0;
    const std::uint8_t* source=nullptr;
    std::uint32_t mip=0,row=0,rows=0,width=0,height=0,rowBytes=0,stagingRowBytes=0;
    UploadResourceKind kind=UploadResourceKind::Buffer;
    bool first=false,last=false;
};
// CPU copies and ticket ownership only. The device records each proposed chunk,
// then Commit only after a checked native submit. Copies can be released once
// staged; GPU residency still requires the final real fence through the tracker.
class GpuUploadQueue final {
public:
    GpuUploadQueue(std::uint64_t epoch,GpuUploadLimits limits={}) noexcept;
    Core::RuntimeResult Buffer(const GraphicsRHI::BufferDesc&,const void*,std::size_t,GpuUseId,GraphicsRHI::UploadTicket&);
    Core::RuntimeResult Texture(const GraphicsRHI::Texture2DDesc&,const GraphicsRHI::TextureMipData*,std::size_t,GpuUseId,GraphicsRHI::UploadTicket&);
    bool HasUnsubmitted() const noexcept;
    bool Next(std::uint64_t& visited,std::uint64_t remaining,std::uint64_t stagingOffset,
              std::uint64_t offsetAlignment,std::uint64_t rowAlignment,UploadCopyPlan&) const noexcept;
    Core::RuntimeResult Commit(const UploadCopyPlan&);
    void Observe(const GpuUseTracker&) noexcept;
    Core::RuntimeResult Poll(GraphicsRHI::UploadTicket,GraphicsRHI::UploadStatus&) const;
    Core::RuntimeResult Cancel(GraphicsRHI::UploadTicket);
    Core::RuntimeResult Release(GraphicsRHI::UploadTicket);
    void CancelResource(GpuUseId) noexcept;
    void FailAll() noexcept;
    GpuUploadStats Stats() const noexcept{return stats_;}
private:
    enum class State:std::uint8_t{Free,Pending,Submitted,Completed,Cancelled,Failed};
    struct Job final {
        UploadMemoryBlock copy;
        GpuUseId resource{};std::uint64_t ticket=0,offset=0,total=0;
        std::array<std::uint64_t,16> mipOffsets{};
        GraphicsRHI::Texture2DDesc texture{};
        UploadResourceKind kind=UploadResourceKind::Buffer;State state=State::Free;
    };
    Job* Find(GraphicsRHI::UploadTicket) noexcept;
    const Job* Find(GraphicsRHI::UploadTicket) const noexcept;
    Core::RuntimeResult Begin(std::uint64_t,GpuUseId,Job*&);
    void DropCopy(Job&) noexcept;
    void CancelJob(Job&,State) noexcept;
    std::array<Job,64> jobs_{};
    GpuUploadLimits limits_{};GpuUploadStats stats_{};
    std::uint64_t epoch_=0,issuer_=0;bool valid_=false;
};
}
