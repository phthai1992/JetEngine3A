#include "GpuUseTracker.h"
#include <algorithm>

namespace JetEngine::ForgeBackend::Private {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return Core::RuntimeResult::Failure(code,"Gpu.Lifetime","Rejected",Core::RuntimeResultSeverity::Recoverable);}
}
GpuUseTracker::GpuUseTracker(std::uint64_t epoch,GpuUseLimits limits) noexcept:limits_(limits),epoch_(epoch){
    failed_=!epoch || !limits.resources || limits.resources>slots_.size() || !limits.maxGeneration || !limits.maxSerial ||
        limits.retirementBytes>limits.allocationBytes;
}
GpuUseTracker::Slot* GpuUseTracker::Find(GpuUseId id) noexcept{
    if(id.epoch!=epoch_ || !id.IsValid() || id.index>=limits_.resources)return nullptr;
    auto& slot=slots_[id.index];
    return slot.phase!=Phase::Free && slot.generation==id.generation?&slot:nullptr;
}
const GpuUseTracker::Slot* GpuUseTracker::Find(GpuUseId id)const noexcept{return const_cast<GpuUseTracker*>(this)->Find(id);}
Core::RuntimeResult GpuUseTracker::Reserve(std::uint64_t bytes,GpuUseId& output) noexcept{
    if(failed_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(stats_.allocatedBytes>limits_.allocationBytes || stats_.reservedBytes>limits_.allocationBytes-stats_.allocatedBytes ||
        bytes>limits_.allocationBytes-stats_.allocatedBytes-stats_.reservedBytes || stats_.resources>=limits_.resources)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    for(std::uint32_t i=0;i<limits_.resources;++i){auto& slot=slots_[i];
        if(slot.phase!=Phase::Free || !slot.generation)continue;
        slot.bytes=bytes;slot.phase=Phase::Reserved;stats_.reservedBytes+=bytes;++stats_.resources;
        output={epoch_,i,slot.generation};return Core::RuntimeResult::Success();
    }
    return Fail(Core::RuntimeResultCode::CapacityExceeded);
}
Core::RuntimeResult GpuUseTracker::Publish(GpuUseId id,bool uploading)noexcept{
    auto* slot=Find(id);if(failed_ || !slot || slot->phase!=Phase::Reserved)return Fail(Core::RuntimeResultCode::InvalidTransition);
    stats_.reservedBytes-=slot->bytes;stats_.allocatedBytes+=slot->bytes;
    stats_.peakAllocatedBytes=std::max(stats_.peakAllocatedBytes,stats_.allocatedBytes);
    slot->live=true;slot->phase=uploading?Phase::Uploading:Phase::Resident;
    if(uploading)stats_.uploadingBytes+=slot->bytes;else stats_.residentBytes+=slot->bytes;
    return Core::RuntimeResult::Success();
}
void GpuUseTracker::FreeSlot(Slot& slot)noexcept{
    if(slot.phase==Phase::Reserved)stats_.reservedBytes-=slot.bytes;
    else{
        stats_.allocatedBytes-=slot.bytes;
        if(slot.phase==Phase::Resident)stats_.residentBytes-=slot.bytes;
        else if(slot.phase==Phase::Uploading)stats_.uploadingBytes-=slot.bytes;
        else if(slot.phase==Phase::Retiring)stats_.retiringBytes-=slot.bytes;
    }
    if(slot.retirementReserved)stats_.retirementReservedBytes-=slot.bytes;
    --stats_.resources;
    const auto generation=slot.generation>=limits_.maxGeneration?0:slot.generation+1;
    slot={};slot.generation=generation;
}
bool GpuUseTracker::CancelReservation(GpuUseId id)noexcept{
    auto* slot=Find(id);if(!slot || slot->phase!=Phase::Reserved)return false;FreeSlot(*slot);return true;
}
bool GpuUseTracker::IsLive(GpuUseId id)const noexcept{const auto* slot=Find(id);return !failed_ && slot && slot->live;}
bool GpuUseTracker::IsResident(GpuUseId id)const noexcept{const auto* slot=Find(id);return !failed_&&slot&&slot->live&&slot->phase==Phase::Resident;}
Core::RuntimeResult GpuUseTracker::RetainNativeOwner(GpuUseId id)noexcept{
    auto* slot=Find(id);if(failed_||!slot||!slot->live)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(slot->nativeOwners>=limits_.maxNativeOwners)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if(!slot->retirementReserved){
        if(slot->bytes>limits_.retirementBytes-stats_.retirementReservedBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        stats_.retirementReservedBytes+=slot->bytes;slot->retirementReserved=true;
        stats_.peakRetirementReservedBytes=std::max(stats_.peakRetirementReservedBytes,stats_.retirementReservedBytes);
    }
    ++slot->nativeOwners;return Core::RuntimeResult::Success();
}
bool GpuUseTracker::ReleaseNativeOwner(GpuUseId id)noexcept{
    auto* slot=Find(id);if(!slot||!slot->nativeOwners)return false;--slot->nativeOwners;ReleaseUnusedPin(*slot);return true;
}
bool GpuUseTracker::Invalidate(GpuUseId id)noexcept{
    auto* slot=Find(id);if(!slot || !slot->live)return false;slot->live=false;
    if(slot->recorded || slot->nativeOwners || slot->lastUse>completed_){
        if(slot->phase==Phase::Resident)stats_.residentBytes-=slot->bytes;
        else if(slot->phase==Phase::Uploading)stats_.uploadingBytes-=slot->bytes;
        slot->phase=Phase::Retiring;stats_.retiringBytes+=slot->bytes;
        stats_.peakRetiringBytes=std::max(stats_.peakRetiringBytes,stats_.retiringBytes);
    }
    return true;
}
Core::RuntimeResult GpuUseTracker::BeginRecording(bool beginRenderedFrame)noexcept{
    if(failed_ || recording_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    recording_=true;if(beginRenderedFrame)stats_.uploadBytesThisFrame=0;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUseTracker::RecordUse(GpuUseId id,bool upload)noexcept{
    auto* slot=Find(id);
    if(failed_ || !recording_ || !slot || !slot->live)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(slot->phase==Phase::Uploading && !upload)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(slot->phase!=Phase::Resident && slot->phase!=Phase::Uploading)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(slot->recorded)return Core::RuntimeResult::Success();
    if(!slot->retirementReserved){
        if(slot->bytes>limits_.retirementBytes-stats_.retirementReservedBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        stats_.retirementReservedBytes+=slot->bytes;slot->retirementReserved=true;
        stats_.peakRetirementReservedBytes=std::max(stats_.peakRetirementReservedBytes,stats_.retirementReservedBytes);
    }
    slot->recorded=true;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUseTracker::FinishUpload(GpuUseId id)noexcept{
    auto* slot=Find(id);if(failed_ || !recording_ || !slot || !slot->live || !slot->recorded || slot->phase!=Phase::Uploading)
        return Fail(Core::RuntimeResultCode::InvalidTransition);
    slot->finishUpload=true;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUseTracker::AdmitUploadBytes(std::uint64_t bytes)noexcept{
    if(failed_ || !recording_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(bytes>limits_.uploadBytesPerFrame-stats_.uploadBytesThisFrame)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    stats_.uploadBytesThisFrame+=bytes;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUseTracker::SubmitConfirmed(std::uint64_t& output)noexcept{
    if(failed_ || !recording_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(submitted_>=limits_.maxSerial){SubmissionFailed();return Fail(Core::RuntimeResultCode::CapacityExceeded);}
    const auto serial=++submitted_;
    for(auto& slot:slots_)if(slot.recorded){
        slot.lastUse=serial;slot.recorded=false;
        if(slot.finishUpload){slot.uploadFinal=serial;slot.finishUpload=false;}
    }
    recording_=false;output=serial;return Core::RuntimeResult::Success();
}
void GpuUseTracker::InvalidateAll()noexcept{
    for(std::uint32_t i=0;i<limits_.resources;++i){auto& slot=slots_[i];
        if(slot.phase==Phase::Reserved){FreeSlot(slot);continue;}
        if(slot.live)(void)Invalidate({epoch_,i,slot.generation});
    }
}
void GpuUseTracker::SubmissionFailed()noexcept{
    // Keep the current recording references: execution may have been accepted
    // even though its signal/submit result could not be confirmed.
    failed_=true;recording_=false;InvalidateAll();
}
void GpuUseTracker::ReleaseUnusedPin(Slot& slot)noexcept{
    // Actual retired native storage keeps its reservation until physical
    // reclamation, even if a fence has just made it eligible for destruction.
    if(slot.retirementReserved && !slot.recorded && !slot.nativeOwners && slot.lastUse<=completed_ && slot.phase!=Phase::Retiring){
        slot.retirementReserved=false;stats_.retirementReservedBytes-=slot.bytes;
    }
}
void GpuUseTracker::DiscardRecording()noexcept{
    if(failed_)return; // An ambiguous submission is not an unsubmitted discard.
    for(auto& slot:slots_)if(slot.recorded){slot.recorded=false;slot.finishUpload=false;ReleaseUnusedPin(slot);}
    recording_=false;
}
Core::RuntimeResult GpuUseTracker::ObserveCompletion(std::uint64_t serial)noexcept{
    if(serial>submitted_)return Fail(Core::RuntimeResultCode::InvalidArgument);
    completed_=std::max(completed_,serial);
    for(auto& slot:slots_){
        if(!failed_ && slot.phase==Phase::Uploading && slot.uploadFinal && slot.uploadFinal<=completed_){
            stats_.uploadingBytes-=slot.bytes;stats_.residentBytes+=slot.bytes;slot.phase=Phase::Resident;
        }
        ReleaseUnusedPin(slot);
    }
    return Core::RuntimeResult::Success();
}
void GpuUseTracker::ConfirmIdleForTeardown()noexcept{
    InvalidateAll();completed_=submitted_;
    for(auto& slot:slots_){slot.recorded=false;slot.finishUpload=false;ReleaseUnusedPin(slot);}
    recording_=false;
}
void GpuUseTracker::ConfirmDeviceLostForTeardown()noexcept{
    failed_=true;InvalidateAll();lossCleanup_=true;
    for(auto& slot:slots_){slot.recorded=false;slot.finishUpload=false;}
    recording_=false; // Deliberately do not report any fence completion.
}
bool GpuUseTracker::ReadyToReclaim(GpuUseId id)const noexcept{
    const auto* slot=Find(id);return slot && slot->phase!=Phase::Reserved && !slot->live && !slot->recorded && !slot->nativeOwners &&
        (lossCleanup_ || slot->lastUse<=completed_);
}
bool GpuUseTracker::Reclaim(GpuUseId id)noexcept{
    if(!ReadyToReclaim(id))return false;FreeSlot(*Find(id));return true;
}
} // namespace JetEngine::ForgeBackend::Private
