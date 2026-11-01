#pragma once
#include "RuntimeResult.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::ForgeBackend::Private {
struct GpuUseId final {
    std::uint64_t epoch=0;
    std::uint32_t index=UINT32_MAX,generation=0;
    [[nodiscard]] bool IsValid() const noexcept{return epoch && generation && index!=UINT32_MAX;}
};
struct GpuUseLimits final {
    std::uint64_t allocationBytes=256ULL*1024*1024,retirementBytes=64ULL*1024*1024;
    std::uint64_t uploadBytesPerFrame=8ULL*1024*1024,maxSerial=UINT64_MAX;
    std::uint32_t resources=4096,maxGeneration=UINT32_MAX,maxNativeOwners=UINT32_MAX;
};
struct GpuUseStats final {
    std::uint64_t reservedBytes=0,allocatedBytes=0,residentBytes=0,uploadingBytes=0,retiringBytes=0;
    std::uint64_t retirementReservedBytes=0,uploadBytesThisFrame=0;
    std::uint64_t peakAllocatedBytes=0,peakRetiringBytes=0,peakRetirementReservedBytes=0;
    std::uint32_t resources=0;
};
// Tracks ownership only. No fake fence or native pointer lives here: the device
// calls SubmitConfirmed/ObserveCompletion only after checked native operations.
// One open recording lease; fixed4096 metadata slots. A potential retirement
// reservation bounds all pinned live allocations plus actual retired storage.
class GpuUseTracker final {
public:
    explicit GpuUseTracker(std::uint64_t epoch,GpuUseLimits limits={}) noexcept;
    Core::RuntimeResult Reserve(std::uint64_t bytes,GpuUseId& out) noexcept;
    Core::RuntimeResult Publish(GpuUseId id,bool uploading=false) noexcept;
    bool CancelReservation(GpuUseId id) noexcept;
    [[nodiscard]] bool IsLive(GpuUseId id) const noexcept;
    [[nodiscard]] bool IsResident(GpuUseId id) const noexcept;
    Core::RuntimeResult RetainNativeOwner(GpuUseId id) noexcept;
    bool ReleaseNativeOwner(GpuUseId id) noexcept;
    bool Invalidate(GpuUseId id) noexcept;
    Core::RuntimeResult BeginRecording(bool beginRenderedFrame=true) noexcept;
    Core::RuntimeResult RecordUse(GpuUseId id,bool upload=false) noexcept;
    Core::RuntimeResult FinishUpload(GpuUseId id) noexcept;
    Core::RuntimeResult AdmitUploadBytes(std::uint64_t bytes) noexcept;
    Core::RuntimeResult SubmitConfirmed(std::uint64_t& serial) noexcept;
    void SubmissionFailed() noexcept;
    void DiscardRecording() noexcept;
    Core::RuntimeResult ObserveCompletion(std::uint64_t serial) noexcept;
    void ConfirmIdleForTeardown() noexcept;
    void ConfirmDeviceLostForTeardown() noexcept;
    [[nodiscard]] bool ReadyToReclaim(GpuUseId id) const noexcept;
    bool Reclaim(GpuUseId id) noexcept;
    [[nodiscard]] GpuUseStats Stats() const noexcept{return stats_;}
    [[nodiscard]] std::uint64_t CompletedSerial() const noexcept{return completed_;}
    [[nodiscard]] std::uint64_t LastSubmittedSerial() const noexcept{return submitted_;}
    [[nodiscard]] bool Failed() const noexcept{return failed_;}
private:
    enum class Phase:std::uint8_t{Free,Reserved,Resident,Uploading,Retiring};
    struct Slot final{
        std::uint64_t bytes=0,lastUse=0,uploadFinal=0;
        std::uint32_t generation=1;
        std::uint32_t nativeOwners=0;
        Phase phase=Phase::Free;
        bool live=false,recorded=false,retirementReserved=false,finishUpload=false;
    };
    Slot* Find(GpuUseId id) noexcept;
    const Slot* Find(GpuUseId id) const noexcept;
    void FreeSlot(Slot& slot) noexcept;
    void ReleaseUnusedPin(Slot& slot) noexcept;
    void InvalidateAll() noexcept;
    std::array<Slot,4096> slots_{};
    GpuUseLimits limits_{};GpuUseStats stats_{};
    std::uint64_t epoch_=0,submitted_=0,completed_=0;
    bool recording_=false,failed_=false,lossCleanup_=false;
};
} // namespace JetEngine::ForgeBackend::Private
