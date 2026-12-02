#pragma once

#include "GpuResidencyLedger.h"
#include "GpuTextureMaterialPool.h"
#include "IGpuResourcePool.h"
#include "MeshSections.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore::Private {

class GpuMeshPool final : public IGpuResourcePool {
public:
    GpuMeshPool(GpuStoreContext& ctx, GpuResidencyLedger& ledger,
                GpuTextureMaterialPool& texMatPool) noexcept
        : ctx_(ctx), ledger_(ledger), texMatPool_(texMatPool) {
    }

    // IGpuResourcePool
    void PollUploads() noexcept override {
    }
    void RetireCompleted(std::uint64_t completedSerial) noexcept override;
    void DropScope(Asset::AssetScope scope) noexcept override;
    void Trim() noexcept override;
    void Close() noexcept override;
    [[nodiscard]] std::size_t MetadataBytes() const noexcept override {
        return sizeof(*this);
    }

    [[nodiscard]] Core::RuntimeResult Ensure(RenderContent content, Asset::AssetAccess access,
                                             GpuContentView& out);
    [[nodiscard]] Core::RuntimeResult EnsureInternal(RenderContent content,
                                                     Asset::AssetAccess access,
                                                     GpuContentView& out);
    [[nodiscard]] Core::RuntimeResult Observe(RenderContent c,
                                              RenderResidencyObservation& out) const;
    [[nodiscard]] Core::RuntimeResult Observe(RenderContent c, Asset::AssetScope scope,
                                              RenderResidencyObservation& out) const;
    [[nodiscard]] Core::RuntimeResult Pin(const RenderContent* contents,
                                          const Asset::AssetScope* scopes, std::size_t count,
                                          Asset::AssetScope packetScope, ContentPin& out);
    [[nodiscard]] Core::RuntimeResult EnsurePinned(RenderContent c, const ContentPin& pin,
                                                   GpuContentView& out);
    void Reconcile(const RenderContent* contents, const Asset::AssetScope* scopes,
                   std::size_t count) noexcept;

    [[nodiscard]] Core::RuntimeResult ReserveSelection(const GpuSelectionSpec& spec,
                                                       Asset::AssetAccess access,
                                                       RenderSelectionId& outSelection,
                                                       GpuSelectionTicket& outTicket);
    [[nodiscard]] Core::RuntimeResult CommitSelection(GpuSelectionTicket ticket);
    [[nodiscard]] Core::RuntimeResult CancelSelection(GpuSelectionTicket ticket) noexcept;
    [[nodiscard]] Core::RuntimeResult ReleaseSelection(RenderSelectionId id,
                                                       Asset::AssetScope scope) noexcept;
    [[nodiscard]] Core::RuntimeResult ReacquireSelection(RenderSelectionId id,
                                                         Asset::AssetAccess access,
                                                         GpuSelectionTicket& outTicket);
    [[nodiscard]] Core::RuntimeResult DescribeSelection(RenderSelectionId id,
                                                        GpuSelectionInfo& out) const;
    [[nodiscard]] Core::RuntimeResult DescribeSelection(RenderSelectionId id,
                                                        Asset::AssetScope scope,
                                                        GpuSelectionInfo& out) const;

    void FillStats(GpuContentStats& stats, std::uint64_t completedSerial) const noexcept;
    void FillRetentionEntries(GpuRetentionObservation& obs, std::uint64_t completed) const noexcept;
    [[nodiscard]] std::uint32_t ActiveTupleCount() const noexcept;

private:
    struct Tuple final {
        bool active = false;
        bool retiring = false;
        bool isSelection = false;
        RenderContent content{};
        unsigned mesh = 64;
        unsigned material = 64;
        std::uint32_t layoutRevision = 0;
        std::uint32_t slotCount = 0;
        std::uint32_t usedSlotMask = 0;
        Asset::AssetId selectionMesh{};
        Asset::ContentKey selectionMeshKey{};
        std::array<Asset::AssetId, Asset::kMaxMeshSlots> slotMaterials{};
        std::array<Asset::ContentKey, Asset::kMaxMeshSlots> slotMaterialKeys{};
        std::array<std::uint8_t, Asset::kMaxMeshSlots> slotMaterialIdx{};
        std::uint8_t uniqueMaterialCount = 0;
        std::array<std::uint8_t, Asset::kMaxMeshSlots> uniqueMaterials{};
        std::uint32_t committedRefs = 0;
        std::uint32_t provisionalRefs = 0;
        std::uint64_t generation = 0;
        RenderResidencyObservation observation{};
    };

    struct MeshSectionsData final {
        bool valid = false;
        std::uint32_t layoutRevision = 0;
        std::uint32_t slotCount = 0;
        std::uint32_t usedSlotMask = 0;
        std::uint32_t sectionCount = 0;
        std::array<Asset::MeshSectionDesc, Asset::kMaxMeshSections> sections{};
    };

    struct Claim final {
        bool active = false;
        unsigned entry = 64;
        std::uint32_t committedSelectionRefs = 0;
        std::uint32_t provisionalSelectionRefs = 0;
        Asset::AssetAccess access{};
        ContentClaim token{};
    };

    struct Reservation final {
        bool active = false;
        std::uint64_t generation = 0;
        unsigned tuple = 64;
        unsigned claim = 64;
        Asset::AssetAccess access{};
        bool provisionalTuple = false;
        bool provisionalClaim = false;
        bool provisionalMesh = false;
        std::uint8_t provisionalMaterialCount = 0;
        std::array<std::uint8_t, Asset::kMaxMeshSlots> provisionalMaterials{};
    };

    [[nodiscard]] unsigned Find(RenderContent c) const noexcept;
    [[nodiscard]] Claim* Scoped(unsigned index, Asset::AssetScope scope) noexcept;
    [[nodiscard]] const Claim* Scoped(unsigned index, Asset::AssetScope scope) const noexcept;
    [[nodiscard]] Core::RuntimeResult ProgressMesh(GpuResourceSlot& mesh, unsigned meshIndex,
                                                   const Tuple* selection);
    [[nodiscard]] bool CanDrop(const Tuple& t);
    void DropMeshSlot(GpuResourceSlot& r) noexcept;
    void DropTuple(unsigned index) noexcept;
    void AttributeFailure(const Tuple& t, const Asset::AssetId& matId) noexcept;
    [[nodiscard]] Core::RuntimeResult Progress(unsigned index, GpuContentView& out);
    [[nodiscard]] bool FitsMesh(Asset::AssetId meshId, Asset::ContentKey meshKey) const noexcept;

    GpuStoreContext& ctx_;
    GpuResidencyLedger& ledger_;
    GpuTextureMaterialPool& texMatPool_;
    std::uint64_t peak_ = 0;
    std::uint64_t nextGeneration_ = 1;
    std::uint64_t nextReservation_ = 1;
    std::array<GpuResourceSlot, 64> meshes_{};
    std::array<MeshSectionsData, 64> meshSections_{};
    std::array<Tuple, 64> tuples_{};
    std::array<Claim, 64> claims_{};
    std::array<Reservation, 64> reservations_{};
    bool rejected_ = false;
    RenderContent rejectedContent_{};
    RenderResidencyObservation rejection_{};
};

} // namespace JetEngine::RenderCore::Private
