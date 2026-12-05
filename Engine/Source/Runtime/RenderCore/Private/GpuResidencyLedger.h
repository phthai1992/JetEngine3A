#pragma once

#include "AssetSessionService.h"
#include "ContentPin.h"
#include "GpuContentStore.h"
#include "IGpuResourcePool.h"
#include "IRenderDiagnostics.h"
#include "IRenderResourceService.h"
#include "IRenderUploadService.h"
#include "RenderContentObservation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace JetEngine::RenderCore::Private {

inline Core::RuntimeResult Fail(Core::RuntimeResultCode c) {
    return RenderBackend::BackendFailure(c, "RenderCore.Residency");
}

inline bool SameScope(Asset::AssetScope a, Asset::AssetScope b) noexcept {
    return a.domain == b.domain && a.index == b.index && a.generation == b.generation;
}

inline bool SameContent(RenderContent a, RenderContent b) noexcept {
    return a == b;
}

inline std::uint32_t ReadU32(const std::uint8_t* p) noexcept {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}

inline std::uint64_t ReadU64(const std::uint8_t* p) noexcept {
    return ReadU32(p) | (std::uint64_t(ReadU32(p + 4)) << 32);
}

struct GpuResourceSlot final {
    bool active = false;
    bool decoded = false;
    unsigned users = 0;
    Asset::CookedPayloadDesc descriptor{};
    Asset::AssetDemand demand{};
    RenderBackend::MeshHandle meshHandle{};
    RenderBackend::TextureHandle textureHandle{};
    RenderBackend::MaterialInstanceHandle materialInstance{};
    RenderBackend::UploadTicket upload{};
    std::array<unsigned, Asset::kCookedMaterialTextureSlots> textureIndices{64, 64, 64, 64, 64};
    unsigned templateIndex = Asset::kMaxMaterialPackages;
    unsigned indexCount = 0;
    unsigned indexStride = 2;
    Asset::CookedMaterialDesc materialDesc{};
    std::uint64_t gpuBytes = 0;
    Core::RuntimeResultCode error = Core::RuntimeResultCode::Success;
};

struct GpuStoreContext final {
    RenderBackend::IRenderResourceService& resources;
    RenderBackend::IRenderUploadService& uploads;
    const RenderBackend::IRenderDiagnostics* diagnostics = nullptr;
    Asset::AssetSessionService* assets = nullptr;
    Asset::AssetScope uploadScope{};
    std::uint64_t epoch = 0;
    const std::thread::id owner = std::this_thread::get_id();
    bool collecting = false;
    bool closing = false;
    RenderObservationStage stage = RenderObservationStage::Admission;
    std::uint32_t failingSlot = 0xFFFFFFFFu;
    std::uint32_t failingSection = 0xFFFFFFFFu;
    Asset::AssetId failingMaterial{};
    GpuContentStore* ownerStore = nullptr;
    void (*collectFn)(void*) noexcept = nullptr;
    void (*trimFn)(void*) noexcept = nullptr;

    GpuStoreContext(RenderBackend::IRenderResourceService& r, RenderBackend::IRenderUploadService& u,
                    const RenderBackend::IRenderDiagnostics* d) noexcept
        : resources(r), uploads(u), diagnostics(d), epoch(r.DeviceEpoch()) {
    }

    [[nodiscard]] Asset::AssetAccess UploadAccess() const;
    [[nodiscard]] std::uint64_t CompletedSerial() const noexcept;
    [[nodiscard]] bool IsFrameUploadDeferred(const Core::RuntimeResult& r) const noexcept;
    void RequestCollect() noexcept {
        if (collectFn && ownerStore)
            collectFn(ownerStore);
    }
    void RequestTrim() noexcept {
        if (trimFn && ownerStore)
            trimFn(ownerStore);
    }
};

class GpuResidencyLedger final {
public:
    explicit GpuResidencyLedger(GpuStoreContext& ctx) noexcept : ctx_(ctx) {
    }

    void BindOwner(GpuContentStore* store, void (*onRelease)(void*) noexcept) noexcept;
    [[nodiscard]] bool HasPins() const noexcept;

    [[nodiscard]] Core::RuntimeResult Submitted(const ContentPin& pin, std::uint64_t serial);
    [[nodiscard]] Core::RuntimeResult Retain(const ContentPin& pin, ContentPin& out);

    [[nodiscard]] Core::RuntimeResult AcquireResourceSlot(std::array<GpuResourceSlot, 64>& pool,
                                                          Asset::AssetId id, Asset::AssetTypeId typeId,
                                                          Asset::AssetAccess caller, unsigned& out,
                                                          bool requestImmediately = true);
    [[nodiscard]] Core::RuntimeResult EnsureRequested(GpuResourceSlot& r);
    [[nodiscard]] Core::RuntimeResult PollCpuPayload(GpuResourceSlot& r,
                                                     Asset::AssetRequestStatus& out);
    void ReleaseCpuPayload(GpuResourceSlot& r) noexcept;
    [[nodiscard]] Core::RuntimeResult PollResourceUpload(GpuResourceSlot& r, bool& pending);
    [[nodiscard]] bool CancelResourceUpload(GpuResourceSlot& r);

    ContentPinLedger tupleLedger;
    ContentPinLedger envLedger;

private:
    GpuStoreContext& ctx_;
};

} // namespace JetEngine::RenderCore::Private
