#include "GpuResidencyLedger.h"

#include <string>

namespace JetEngine::RenderCore::Private {

Asset::AssetAccess GpuStoreContext::UploadAccess() const {
    return assets ? assets->Access(uploadScope) : Asset::AssetAccess{};
}

std::uint64_t GpuStoreContext::CompletedSerial() const noexcept {
    if (diagnostics) {
        RenderBackend::RenderResourceStats stats{};
        if (diagnostics->QueryResourceStats(stats))
            return stats.completedSerial;
    }
    return uploads.CompletedSubmissionSerial();
}

bool GpuStoreContext::IsFrameUploadDeferred(const Core::RuntimeResult& r) const noexcept {
    if (r.Code() != Core::RuntimeResultCode::CapacityExceeded || !diagnostics)
        return false;
    if (r.Stage().find("FrameUploadBudget") == std::string::npos)
        return false;
    RenderBackend::RenderResourceStats stats{};
    return diagnostics->QueryResourceStats(stats) && stats.uploadBytesThisFrame > 0;
}

void GpuResidencyLedger::BindOwner(GpuContentStore* store,
                                   void (*onRelease)(void*) noexcept) noexcept {
    tupleLedger.SetDefaultResource(store);
    tupleLedger.SetReleaseObserver(onRelease, store);
    envLedger.SetDefaultResource(store);
    envLedger.SetReleaseObserver(onRelease, store);
}

bool GpuResidencyLedger::HasPins() const noexcept {
    return tupleLedger.HasPins() || envLedger.HasPins();
}

Core::RuntimeResult GpuResidencyLedger::Submitted(const ContentPin& pin, std::uint64_t serial) {
    auto r = tupleLedger.Submit(pin, serial);
    if (!r)
        r = envLedger.Submit(pin, serial);
    return r;
}

Core::RuntimeResult GpuResidencyLedger::Retain(const ContentPin& pin, ContentPin& out) {
    auto r = tupleLedger.Duplicate(pin, out);
    if (!r)
        r = envLedger.Duplicate(pin, out);
    return r;
}

Core::RuntimeResult GpuResidencyLedger::AcquireResourceSlot(std::array<GpuResourceSlot, 64>& pool,
                                                            Asset::AssetId id,
                                                            Asset::AssetTypeId typeId,
                                                            Asset::AssetAccess caller,
                                                            unsigned& out,
                                                            bool requestImmediately) {
    Asset::CookedPayloadDesc descriptor{};
    auto r = caller.Descriptor(id, descriptor);
    if (!r)
        return r;
    if (descriptor.ResolvedTypeId() != typeId)
        return Fail(Core::RuntimeResultCode::DataInvalid);
    for (unsigned i = 0; i < 64; ++i) {
        if (pool[i].active && pool[i].descriptor.id == id &&
            pool[i].descriptor.key == descriptor.key) {
            ++pool[i].users;
            out = i;
            return Core::RuntimeResult::Success();
        }
    }
    for (unsigned i = 0; i < 64; ++i) {
        if (!pool[i].active) {
            auto& value = pool[i];
            value = {};
            value.active = true;
            value.users = 1;
            value.descriptor = descriptor;
            if (requestImmediately) {
                r = ctx_.UploadAccess().Request(id, value.demand);
                if (!r) {
                    value = {};
                    return r;
                }
            }
            out = i;
            return Core::RuntimeResult::Success();
        }
    }
    return Fail(Core::RuntimeResultCode::CapacityExceeded);
}

Core::RuntimeResult GpuResidencyLedger::EnsureRequested(GpuResourceSlot& r) {
    if (!r.decoded && !r.demand.IsValid() && r.error == Core::RuntimeResultCode::Success)
        return ctx_.UploadAccess().Request(r.descriptor.id, r.demand);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuResidencyLedger::PollCpuPayload(GpuResourceSlot& r,
                                                       Asset::AssetRequestStatus& out) {
    if (r.error != Core::RuntimeResultCode::Success)
        return Fail(r.error);
    auto req = EnsureRequested(r);
    if (!req)
        return req;
    ctx_.stage = RenderObservationStage::CpuPoll;
    auto result = ctx_.UploadAccess().Poll(r.demand, out);
    if (!result)
        return result;
    if (out.state == Asset::AssetRequestState::Failed ||
        out.state == Asset::AssetRequestState::Cancelled)
        return out.result ? Fail(Core::RuntimeResultCode::DataInvalid) : out.result;
    return result;
}

void GpuResidencyLedger::ReleaseCpuPayload(GpuResourceSlot& r) noexcept {
    if (r.demand.IsValid()) {
        (void)ctx_.UploadAccess().Release(r.demand);
        r.demand = {};
    }
}

Core::RuntimeResult GpuResidencyLedger::PollResourceUpload(GpuResourceSlot& r, bool& pending) {
    ctx_.stage = RenderObservationStage::UploadCompletion;
    if (r.upload.IsValid()) {
        RenderBackend::UploadStatus s{};
        auto result = ctx_.uploads.PollUpload(r.upload, s);
        if (!result)
            return result;
        if (s.state == RenderBackend::UploadState::Pending) {
            pending = true;
            return Core::RuntimeResult::Success();
        }
        if (s.state != RenderBackend::UploadState::Completed)
            return s.result ? Fail(Core::RuntimeResultCode::GraphicsFailure) : s.result;
        result = ctx_.uploads.ReleaseUpload(r.upload);
        if (!result)
            return result;
        r.upload = {};
    }
    return Core::RuntimeResult::Success();
}

bool GpuResidencyLedger::CancelResourceUpload(GpuResourceSlot& r) {
    if (r.upload.IsValid()) {
        (void)ctx_.uploads.CancelUpload(r.upload);
        RenderBackend::UploadStatus s{};
        auto result = ctx_.uploads.PollUpload(r.upload, s);
        if (!result || s.state == RenderBackend::UploadState::Pending)
            return false;
        if (!ctx_.uploads.ReleaseUpload(r.upload))
            return false;
        r.upload = {};
    }
    return true;
}

} // namespace JetEngine::RenderCore::Private
