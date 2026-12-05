#include "GpuEnvironmentPool.h"

#include <algorithm>

namespace JetEngine::RenderCore::Private {

unsigned GpuEnvironmentPool::FindEnv(Asset::AssetId id) const noexcept {
    for (unsigned i = 0; i < 16; ++i) {
        if (environments_[i].active && environments_[i].descriptor.id == id)
            return i;
    }
    return 16;
}

GpuEnvironmentPool::EnvClaim* GpuEnvironmentPool::ScopedEnv(unsigned index,
                                                            Asset::AssetScope scope) noexcept {
    for (auto& c : envClaims_) {
        if (c.active && c.entry == index && SameScope(c.access.Scope(), scope))
            return &c;
    }
    return nullptr;
}

void GpuEnvironmentPool::ReleaseEnvCpu(EnvEntry& e) noexcept {
    if (e.demand.IsValid()) {
        (void)ctx_.UploadAccess().Release(e.demand);
        e.demand = {};
    }
}

bool GpuEnvironmentPool::EnvCancelled(EnvEntry& e) {
    if (!e.upload.IsValid())
        return true;
    RenderBackend::UploadStatus s{};
    if (!ctx_.uploads.PollUpload(e.upload, s))
        return false;
    if (s.state == RenderBackend::UploadState::Pending) {
        if (!ctx_.uploads.CancelUpload(e.upload) || !ctx_.uploads.PollUpload(e.upload, s) ||
            s.state == RenderBackend::UploadState::Pending)
            return false;
    }
    (void)ctx_.uploads.ReleaseUpload(e.upload);
    e.upload = {};
    return true;
}

void GpuEnvironmentPool::DropEnv(unsigned index) noexcept {
    auto& e = environments_[index];
    ReleaseEnvCpu(e);
    if (e.handle.IsValid())
        ctx_.resources.DestroyEnvironment(e.handle);
    e = {};
}

Core::RuntimeResult GpuEnvironmentPool::ProgressEnv(unsigned index, GpuEnvironmentView& out) {
    auto& e = environments_[index];
    out = {};
    if (e.error != Core::RuntimeResultCode::Success)
        return Fail(e.error);
    if (e.resident && e.handle.IsValid()) {
        out.state = GpuResidency::Resident;
        out.environment = e.handle;
        out.defaultIntensityLux = e.defaultIntensityLux;
        return Core::RuntimeResult::Success();
    }
    if (e.upload.IsValid()) {
        RenderBackend::UploadStatus s{};
        auto pr = ctx_.uploads.PollUpload(e.upload, s);
        if (!pr) {
            e.error = pr.Code();
            return pr;
        }
        if (s.state == RenderBackend::UploadState::Pending) {
            out.state = GpuResidency::Loading;
            return Core::RuntimeResult::Success();
        }
        (void)ctx_.uploads.ReleaseUpload(e.upload);
        e.upload = {};
        if (s.state == RenderBackend::UploadState::Completed) {
            e.resident = true;
            out.state = GpuResidency::Resident;
            out.environment = e.handle;
            out.defaultIntensityLux = e.defaultIntensityLux;
            return Core::RuntimeResult::Success();
        }
        e.error = s.result ? Core::RuntimeResultCode::GraphicsFailure : s.result.Code();
        return Fail(e.error);
    }
    if (!e.demand.IsValid()) {
        if (!ctx_.assets)
            return Fail(Core::RuntimeResultCode::Cancelled);
        auto req = ctx_.UploadAccess().Request(e.descriptor.id, e.demand);
        if (!req) {
            e.error = req.Code();
            return req;
        }
    }
    Asset::AssetRequestStatus st{};
    auto pr = ctx_.UploadAccess().Poll(e.demand, st);
    if (!pr) {
        e.error = pr.Code();
        return pr;
    }
    if (st.state != Asset::AssetRequestState::Ready) {
        if (st.state == Asset::AssetRequestState::Failed ||
            st.state == Asset::AssetRequestState::Cancelled) {
            ReleaseEnvCpu(e);
            e.error = st.result ? Core::RuntimeResultCode::DataInvalid : st.result.Code();
            return Fail(e.error);
        }
        out.state = GpuResidency::Loading;
        return Core::RuntimeResult::Success();
    }
    if (!st.payload) {
        ReleaseEnvCpu(e);
        e.error = Core::RuntimeResultCode::DataInvalid;
        return Fail(e.error);
    }
    Asset::CookedEnvironmentDesc cooked{};
    auto dr = Asset::DecodeCookedEnvironment(*st.payload, cooked);
    if (!dr) {
        ReleaseEnvCpu(e);
        e.error = dr.Code();
        return dr;
    }
    std::array<RenderBackend::CubemapFaceMipData, 16 * 6> iblFaces{};
    if (cooked.iblMipCount == 0 || cooked.iblMipCount > 16u) {
        ReleaseEnvCpu(e);
        e.error = Core::RuntimeResultCode::DataInvalid;
        return Fail(e.error);
    }
    std::size_t iblOff = 0;
    for (std::uint32_t m = 0; m < cooked.iblMipCount; ++m) {
        const std::uint32_t dim = std::max<std::uint32_t>(1u, cooked.iblSize >> m);
        const std::uint32_t rowBytes = dim * 4u;
        const std::size_t faceBytes = std::size_t(rowBytes) * dim;
        for (std::uint32_t f = 0; f < 6u; ++f) {
            iblFaces[m * 6u + f] = {cooked.iblMips.data + iblOff, faceBytes, rowBytes};
            iblOff += faceBytes;
        }
    }
    std::array<RenderBackend::CubemapFaceMipData, 6> skyFaces{};
    const std::uint32_t skyRow = cooked.skyboxSize * 4u;
    const std::size_t skyFaceBytes = std::size_t(skyRow) * cooked.skyboxSize;
    for (std::uint32_t f = 0; f < 6u; ++f) {
        skyFaces[f] = {cooked.skybox.data + f * skyFaceBytes, skyFaceBytes, skyRow};
    }
    RenderBackend::EnvironmentUploadDesc uploadDesc{};
    uploadDesc.format = RenderBackend::CubemapPixelFormat::R11G11B10F;
    uploadDesc.iblSize = cooked.iblSize;
    uploadDesc.iblMipCount = cooked.iblMipCount;
    uploadDesc.iblFaceMips = iblFaces.data();
    uploadDesc.skyboxSize = cooked.skyboxSize;
    uploadDesc.skyboxFaces = skyFaces.data();
    uploadDesc.defaultIntensityLux = cooked.defaultIntensityLux;
    for (std::size_t i = 0; i < 9; ++i) {
        uploadDesc.sh3Irradiance[i] =
            Math::Vec3(cooked.sh3Irradiance[i][0], cooked.sh3Irradiance[i][1],
                       cooked.sh3Irradiance[i][2]);
    }
    auto cr = ctx_.resources.CreateEnvironmentAsync(uploadDesc, e.handle, e.upload);
    if (!cr) {
        if (ctx_.IsFrameUploadDeferred(cr)) {
            out.state = GpuResidency::Loading;
            return Core::RuntimeResult::Success();
        }
        ReleaseEnvCpu(e);
        e.error = cr.Code();
        return cr;
    }
    e.defaultIntensityLux = cooked.defaultIntensityLux;
    e.gpuBytes = cooked.iblMips.size + cooked.skybox.size;
    e.decoded = true;
    ReleaseEnvCpu(e);

    RenderBackend::UploadStatus us{};
    if (ctx_.uploads.PollUpload(e.upload, us) &&
        us.state == RenderBackend::UploadState::Completed) {
        (void)ctx_.uploads.ReleaseUpload(e.upload);
        e.upload = {};
        e.resident = true;
        out.state = GpuResidency::Resident;
        out.environment = e.handle;
        out.defaultIntensityLux = e.defaultIntensityLux;
        return Core::RuntimeResult::Success();
    }
    out.state = GpuResidency::Loading;
    return Core::RuntimeResult::Success();
}

void GpuEnvironmentPool::RetireCompleted(std::uint64_t completedSerial) noexcept {
    for (auto& ec : envClaims_) {
        if (ec.active && (ctx_.closing || !ec.access.IsOpen())) {
            auto tk = ec.token;
            ec = {};
            (void)ledger_.envLedger.ReleaseClaim(tk);
        }
    }
    for (unsigned i = 0; i < 16; ++i) {
        auto& e = environments_[i];
        if (e.active && !e.resident && ledger_.envLedger.Unused(i, UINT64_MAX))
            e.retiring = true;
        if (!e.active || !e.retiring || !ledger_.envLedger.Unused(i, completedSerial))
            continue;
        ledger_.envLedger.Retire(i);
        if (EnvCancelled(e) && ledger_.envLedger.ReleaseEntry(i, completedSerial))
            DropEnv(i);
    }
}

void GpuEnvironmentPool::DropScope(Asset::AssetScope scope) noexcept {
    for (auto& ec : envClaims_) {
        if (ec.active && SameScope(ec.access.Scope(), scope)) {
            auto tk = ec.token;
            ec = {};
            (void)ledger_.envLedger.ReleaseClaim(tk);
        }
    }
}

void GpuEnvironmentPool::Trim() noexcept {
    for (unsigned i = 0; i < 16; ++i) {
        if (environments_[i].active && ledger_.envLedger.Unused(i, UINT64_MAX))
            environments_[i].retiring = true;
    }
}

void GpuEnvironmentPool::Close() noexcept {
    for (auto& e : environments_) {
        if (e.active)
            e.retiring = true;
    }
}

Core::RuntimeResult GpuEnvironmentPool::EnsureEnvironment(Asset::AssetId environmentId,
                                                          Asset::AssetAccess access,
                                                          GpuEnvironmentView& out) {
    out = {};
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (ctx_.closing || !ctx_.assets || !access.IsOpen() ||
        ctx_.epoch != ctx_.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    if (!environmentId.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    ctx_.RequestCollect();
    unsigned idx = FindEnv(environmentId);
    if (idx == 16) {
        Asset::CookedPayloadDesc desc{};
        auto lr = access.Descriptor(environmentId, desc);
        if (!lr)
            return lr;
        if (desc.ResolvedTypeId() != Asset::kAssetTypeEnvironment)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        for (unsigned i = 0; i < 16; ++i) {
            if (!environments_[i].active) {
                idx = i;
                break;
            }
        }
        if (idx == 16)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        auto& e = environments_[idx];
        e = {};
        e.active = true;
        e.descriptor = desc;
        ledger_.envLedger.SetResource(idx, ctx_.ownerStore);
    } else if (environments_[idx].retiring) {
        environments_[idx].retiring = false;
    }
    if (!ScopedEnv(idx, access.Scope())) {
        unsigned slot = 16;
        for (unsigned i = 0; i < 16; ++i) {
            if (!envClaims_[i].active) {
                slot = i;
                break;
            }
        }
        if (slot == 16)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token{};
        if (auto cr = ledger_.envLedger.Claim(idx, access.Scope(), token); !cr)
            return cr;
        envClaims_[slot] = {true, idx, access, token};
    }
    return ProgressEnv(idx, out);
}

Core::RuntimeResult GpuEnvironmentPool::ResolveEnvironment(Asset::AssetId environmentId,
                                                           GpuEnvironmentView& out) const {
    out = {};
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    const unsigned idx = FindEnv(environmentId);
    if (idx == 16)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto& e = environments_[idx];
    if (e.error != Core::RuntimeResultCode::Success)
        return Fail(e.error);
    if (e.resident && e.handle.IsValid()) {
        out.state = GpuResidency::Resident;
        out.environment = e.handle;
        out.defaultIntensityLux = e.defaultIntensityLux;
    } else {
        out.state = GpuResidency::Loading;
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuEnvironmentPool::PinEnvironment(Asset::AssetId environmentId,
                                                       Asset::AssetScope scope,
                                                       ContentPin& outPin) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    const unsigned idx = FindEnv(environmentId);
    auto* c = idx < 16 ? ScopedEnv(idx, scope) : nullptr;
    if (!c || !c->access.IsOpen())
        return Fail(Core::RuntimeResultCode::Cancelled);
    return ledger_.envLedger.PinMany(&c->token, 1, scope, outPin);
}

void GpuEnvironmentPool::FillStats(GpuContentStats& stats,
                                   std::uint64_t completedSerial) const noexcept {
    for (unsigned i = 0; i < 16; ++i) {
        if (environments_[i].active) {
            ++stats.environments;
            stats.heldUnclaimed += ledger_.envLedger.HeldWithoutClaim(i);
            stats.fencedUnclaimed += ledger_.envLedger.FenceWithoutClaim(i, completedSerial);
        }
    }
    for (const auto& c : envClaims_)
        stats.claims += c.active ? 1u : 0u;
}

std::uint32_t GpuEnvironmentPool::ActiveEnvironmentCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& e : environments_)
        count += e.active ? 1u : 0u;
    return count;
}

} // namespace JetEngine::RenderCore::Private
