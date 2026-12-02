#pragma once
#include "RenderContent.h"
#include "MeshSections.h"
#include "ContentPin.h"
#include "AssetSessionService.h"
#include "IRenderDiagnostics.h"
#include "IRenderResourceService.h"
#include "IRenderUploadService.h"
#include "RenderContentObservation.h"
#include <array>
#include <memory>
namespace JetEngine::RenderCore {
enum class GpuResidency : std::uint8_t { Loading, Resident };
struct GpuSectionView final {
    std::uint32_t firstIndex = 0, indexCount = 0, slotIndex = 0;
    std::uint32_t materialResource = 64;
    RenderBackend::MaterialInstanceHandle materialInstance{};
};
struct GpuContentView final {
    GpuResidency state = GpuResidency::Loading;
    RenderBackend::MeshHandle mesh{};
    RenderBackend::MaterialInstanceHandle materialInstance{};
    std::uint32_t indexCount = 0, vertexStride = 32;
    bool isSectioned = false;
    std::uint32_t layoutRevision = 0, slotCount = 0, usedSlotMask = 0, sectionCount = 0;
    std::array<std::uint8_t, Asset::kMaxMeshSlots> slotMaterials{};
    std::array<GpuSectionView, Asset::kMaxMeshSections> sections{};
};
struct GpuSelectionSpec final {
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t layoutRevision = Asset::kJetCook3MeshLayoutVersion;
    std::uint32_t slotCount = 0, usedSlotMask = 0;
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> materials{};
    const Asset::MeshSectionsView* layout = nullptr;
};
struct GpuSelectionTicket final {
    std::uint64_t domain = 0;
    std::uint32_t entry = UINT32_MAX;
    std::uint64_t entryGeneration = 0, ticketGeneration = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return domain != 0 && entry < 64 && entryGeneration != 0 && ticketGeneration != 0;
    }
    [[nodiscard]] constexpr bool operator==(const GpuSelectionTicket& o) const noexcept {
        return domain == o.domain && entry == o.entry && entryGeneration == o.entryGeneration &&
               ticketGeneration == o.ticketGeneration;
    }
    [[nodiscard]] constexpr bool operator!=(const GpuSelectionTicket& o) const noexcept {
        return !(*this == o);
    }
};
struct GpuSelectionInfo final {
    RenderSelectionId id{};
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t meshResource = 64, layoutRevision = 0, slotCount = 0, usedSlotMask = 0;
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> materialIds{};
    std::array<Asset::ContentKey, Asset::kMaxMeshSlots> materialKeys{};
    std::array<std::uint8_t, Asset::kMaxMeshSlots> materialResources{};
    RenderResidencyObservation observation{};
};
struct GpuEnvironmentView final {
    GpuResidency state = GpuResidency::Loading;
    RenderBackend::EnvironmentHandle environment{};
    float defaultIntensityLux = 30000.0F;
};
struct GpuContentStats {
    std::uint32_t tuples = 0, meshes = 0, materials = 0, textures = 0, environments = 0,
                  claims = 0, heldUnclaimed = 0, fencedUnclaimed = 0;
    std::uint64_t peakTuples = 0;
};
enum class GpuRetentionReason : std::uint32_t {
    None = 0,
    ScopeClaim = 1u << 0,
    HeldPacket = 1u << 1,
    IncompleteFence = 1u << 2,
    ReusableCache = 1u << 3,
    Retiring = 1u << 4,
    PendingUpload = 1u << 5,
};
inline constexpr GpuRetentionReason operator|(GpuRetentionReason a, GpuRetentionReason b) noexcept {
    return static_cast<GpuRetentionReason>(static_cast<std::uint32_t>(a) |
                                           static_cast<std::uint32_t>(b));
}
inline constexpr GpuRetentionReason& operator|=(GpuRetentionReason& a,
                                                GpuRetentionReason b) noexcept {
    return a = (a | b);
}
inline constexpr bool HasReason(std::uint32_t mask, GpuRetentionReason bit) noexcept {
    return (mask & static_cast<std::uint32_t>(bit)) != 0u;
}
inline constexpr bool HasReason(GpuRetentionReason mask, GpuRetentionReason bit) noexcept {
    return HasReason(static_cast<std::uint32_t>(mask), bit);
}
struct GpuRetentionEntry final {
    RenderContent content{};
    std::uint32_t entryIndex = 64, entryGeneration = 0;
    std::uint64_t tupleGeneration = 0;
    std::uint32_t reasons = 0, claims = 0, pins = 0, resourceUsers = 0;
    std::uint64_t submittedFence = 0, completedFence = 0, estimatedGpuBytes = 0;
};
struct GpuRetentionObservation final {
    std::uint64_t deviceEpoch = 0, submittedWatermark = 0, completedWatermark = 0;
    std::uint64_t gpuAllocatedBytes = 0, gpuRetiringBytes = 0;
    std::uint32_t reasons = 0, entryCount = 0;
    std::array<GpuRetentionEntry, 64> entries{};
    GpuContentStats stats{};
};
// Scoped GPU residency over Asset CPU requests. Owner-thread typed resources
// are shared by qualified Level claims and exact packet pins. Upload APIs copy
// CPU bytes before return; native allocations/tickets have independent
// device/fence lifetimes.
class GpuContentStore final {
public:
    GpuContentStore(RenderBackend::IRenderResourceService&, RenderBackend::IRenderUploadService&,
                    const RenderBackend::IRenderDiagnostics* = nullptr);
    ~GpuContentStore();
    Core::RuntimeResult InitializeLifetime(Asset::AssetSessionService&);
    std::uint64_t DeviceEpoch() const noexcept;
    Core::RuntimeResult Ensure(RenderContent, Asset::AssetAccess, GpuContentView&);
    Core::RuntimeResult EnsureEnvironment(Asset::AssetId, Asset::AssetAccess, GpuEnvironmentView&);
    Core::RuntimeResult ResolveEnvironment(Asset::AssetId, GpuEnvironmentView&) const;
    Core::RuntimeResult PinEnvironment(Asset::AssetId, Asset::AssetScope, ContentPin&);
    Core::RuntimeResult ReserveSelection(const GpuSelectionSpec&, Asset::AssetAccess,
                                         RenderSelectionId&, GpuSelectionTicket&);
    Core::RuntimeResult CommitSelection(GpuSelectionTicket);
    Core::RuntimeResult CancelSelection(GpuSelectionTicket) noexcept;
    Core::RuntimeResult ReleaseSelection(RenderSelectionId, Asset::AssetScope) noexcept;
    Core::RuntimeResult ReacquireSelection(RenderSelectionId, Asset::AssetAccess,
                                           GpuSelectionTicket&);
    // Owner-thread read of normal Ensure progress only; admits no IO/uploads.
    Core::RuntimeResult Observe(RenderContent, RenderResidencyObservation&) const;
    Core::RuntimeResult Observe(RenderContent, Asset::AssetScope,
                                RenderResidencyObservation&) const;
    Core::RuntimeResult DescribeSelection(RenderSelectionId, GpuSelectionInfo&) const;
    Core::RuntimeResult DescribeSelection(RenderSelectionId, Asset::AssetScope,
                                          GpuSelectionInfo&) const;
    Core::RuntimeResult Pin(const RenderContent*, const Asset::AssetScope*, std::size_t,
                            Asset::AssetScope, ContentPin&);
    Core::RuntimeResult EnsurePinned(RenderContent, const ContentPin&, GpuContentView&);
    Core::RuntimeResult Submitted(const ContentPin&, std::uint64_t);
    Core::RuntimeResult Retain(const ContentPin&, ContentPin&);
    void DropScope(Asset::AssetScope) noexcept;
    void Collect() noexcept;
    void Trim() noexcept;
    void Reconcile(const RenderContent*, const Asset::AssetScope*, std::size_t) noexcept;
    bool HasPins() const noexcept;
    bool IsClosed() const noexcept;
    GpuContentStats Stats() const noexcept;
    Core::RuntimeResult ObserveRetention(GpuRetentionObservation&) const;
    void Close() noexcept;
    std::size_t MetadataBytes() const noexcept;

private:
    friend class GpuContentStorePool;
    GpuContentStore(RenderBackend::IRenderResourceService&, RenderBackend::IRenderUploadService&,
                    const RenderBackend::IRenderDiagnostics*, std::size_t& aggregateTuples);
    Core::RuntimeResult EnsureInternal(RenderContent, Asset::AssetAccess, GpuContentView&);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// One unique renderer-owned service shared across live scopes and packets.
// Claims and packet obligations are explicit; pins never own this service.
class GpuContentStorePool final {
public:
    GpuContentStorePool(RenderBackend::IRenderResourceService&, RenderBackend::IRenderUploadService&,
                        Asset::AssetSessionService&,
                        const RenderBackend::IRenderDiagnostics* = nullptr);
    ~GpuContentStorePool();
    Core::RuntimeResult Select(Asset::AssetScope, GpuContentStore*&);
    Core::RuntimeResult PinCurrent(ContentPin&);
    Core::RuntimeResult Retain(const ContentPin& from, ContentPin& out) {
        return store_ ? store_->Retain(from, out)
                      : RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                                      "RenderCore.Pin");
    }
    GpuContentStore* Resolve(const ContentPin&) const noexcept;
    [[nodiscard]] GpuContentStore* Current() const noexcept {
        return store_.get();
    }
    void DropScope(Asset::AssetScope) noexcept;
    bool Shutdown() noexcept;
    bool HasPins() const noexcept {
        return store_ && store_->HasPins();
    }
    std::size_t MetadataBytes() const noexcept;

private:
    RenderBackend::IRenderResourceService& resources_;
    RenderBackend::IRenderUploadService& uploads_;
    Asset::AssetSessionService& assets_;
    const RenderBackend::IRenderDiagnostics* diagnostics_ = nullptr;
    std::unique_ptr<GpuContentStore> store_;
    Asset::AssetScope scope_{};
};

}
