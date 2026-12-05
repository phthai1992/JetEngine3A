#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0009, 0031, 0034

#include "GpuContentStore.h"
#include "IRenderBackend.h"
#include "RenderBackendTypes.h"
#include "RenderContentObservation.h"
#include "RenderScene.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

namespace JetEngine::Renderer {

// Turns the frame's RenderScene snapshot into high-level RenderDrawItem records
// and submits the whole scene in one ISceneSubmitter::SubmitScene call.
// Owns its GPU content store pool and reusable frame draw-item buffers; never
// touches World or gameplay objects.
class SceneRenderer final {
public:
    SceneRenderer();
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(RenderBackend::IRenderBackend& backend,
                                                 const RenderBackend::RenderSurfaceDesc& surface);
    [[nodiscard]] Core::RuntimeResult LoadSurface(const RenderBackend::RenderSurfaceDesc& surface);
    void UnloadSurface(std::uint64_t surfaceGeneration) noexcept;

    // Reads the snapshot only. Never touches World, never mutates the scene.
    // Reuses internal drawItems_ and materialInstances_ buffers with zero
    // steady-state frame allocations and submits via ISceneSubmitter::SubmitScene.
    [[nodiscard]] RenderBackend::SubmitResult Render(const RenderCore::RenderScene& scene,
                                                     std::uint64_t frameNumber,
                                                     std::uint64_t& outSubmissionSerial,
                                                     const RenderCore::ContentPin& pins = {});

    Core::RuntimeResult PinFrame(const RenderCore::RenderScene&, RenderCore::ContentPin&,
                                 std::uint64_t frameNumber = 0);
    Core::RuntimeResult ReserveSelection(const RenderCore::GpuSelectionSpec&, Asset::AssetScope,
                                         RenderCore::RenderSelectionId&,
                                         RenderCore::GpuSelectionTicket&);
    Core::RuntimeResult CommitSelection(RenderCore::GpuSelectionTicket);
    Core::RuntimeResult CancelSelection(RenderCore::GpuSelectionTicket) noexcept;
    Core::RuntimeResult ReleaseSelection(RenderCore::RenderSelectionId, Asset::AssetScope) noexcept;
    Core::RuntimeResult ReacquireSelection(RenderCore::RenderSelectionId, Asset::AssetScope,
                                           RenderCore::GpuSelectionTicket&);
    Core::RuntimeResult DescribeSelection(RenderCore::RenderSelectionId,
                                          RenderCore::GpuSelectionInfo&) const;
    Core::RuntimeResult DescribeSelection(RenderCore::RenderSelectionId, Asset::AssetScope,
                                          RenderCore::GpuSelectionInfo&) const;
    // Owner-thread, unchanged output on invalid query; no Ensure/admission.
    Core::RuntimeResult QueryContent(const RenderCore::RenderContentQuery&,
                                     RenderCore::RenderContentObservation&) const;
    Core::RuntimeResult Submitted(const RenderCore::ContentPin&, std::uint64_t serial);
    void TrimContent() noexcept;
    void CollectContent() noexcept {
        if (auto* store = ActiveStore())
            store->Collect();
    }
    RenderCore::GpuContentStats ResidencyStats() const noexcept {
        auto* store = ActiveStore();
        return store ? store->Stats() : RenderCore::GpuContentStats{};
    }
    Core::RuntimeResult ObserveResidencyRetention(RenderCore::GpuRetentionObservation& out) const {
        auto* store = ActiveStore();
        if (!store) {
            out = {};
            return Core::RuntimeResult::Success();
        }
        return store->ObserveRetention(out);
    }
    bool HasPins() const noexcept {
        return contentStores_ && contentStores_->HasPins();
    }
    bool Shutdown() noexcept;
    void BindBackend(RenderBackend::IRenderBackend& backend) noexcept;
    void SetAssetService(Asset::AssetSessionService* service) noexcept {
        assets_ = service;
    }

    struct ContentStats final {
        std::uint64_t items = 0, rendered = 0, loading = 0, batches = 0;
    };
    ContentStats LastContentStats() const noexcept {
        return contentStats_;
    }
    std::size_t ContentMetadataBytes() const noexcept {
        std::size_t bytes = contentStores_ ? contentStores_->MetadataBytes() : 0;
        bytes += drawItems_.capacity() * sizeof(RenderBackend::RenderDrawItem);
        bytes += materialInstances_.capacity() * sizeof(RenderBackend::MaterialInstanceHandle);
        return bytes + sizeof(observations_) + sizeof(rejection_);
    }

private:
    static constexpr std::size_t kMaxSections =
        std::tuple_size_v<decltype(RenderCore::GpuContentView::sections)>;

    struct ResolvedGroup final {
        RenderCore::RenderContent content{};
        RenderCore::GpuContentView view{};
        std::uint32_t materialOffset = 0;
        std::uint32_t materialCount = 0;
        bool resident = false;
    };

    RenderCore::GpuContentStore* ActiveStore() const noexcept {
        return contentStore_ ? contentStore_
                             : (contentStores_ ? contentStores_->Current() : nullptr);
    }
    Core::RuntimeResult PrepareDrawItems(const RenderCore::RenderScene& scene,
                                         std::uint64_t frameNumber);
    void PinEnvironmentForFrame(const RenderCore::RenderScene& scene) noexcept;
    void ClearActiveEnvironment() noexcept;
    void CloseContent() noexcept;
    Core::RuntimeResult SelectContentScope(Asset::AssetScope,
                                           const RenderCore::ContentPin* pins = nullptr);
    void Feedback(RenderCore::RenderContent, Asset::AssetScope, RenderCore::RenderContentState,
                  Core::RuntimeResultCode, RenderCore::RenderObservationStage, std::uint64_t,
                  std::uint32_t = 0xFFFFFFFFu, std::uint32_t = 0xFFFFFFFFu, Asset::AssetId = {});

    RenderBackend::IRenderBackend* backend_ = nullptr;
    bool initialized_ = false;
    std::uint64_t surfaceGeneration_ = 0;
    Asset::AssetSessionService* assets_ = nullptr;
    std::unique_ptr<RenderCore::GpuContentStorePool> contentStores_;
    RenderCore::GpuContentStore* contentStore_ = nullptr;
    const RenderCore::ContentPin* renderingPins_ = nullptr;
    Asset::AssetScope contentScope_{};
    RenderBackend::RenderSurfaceDesc contentSurface_{};
    ContentStats contentStats_{};
    std::vector<RenderBackend::RenderDrawItem> drawItems_;
    std::vector<RenderBackend::MaterialInstanceHandle> materialInstances_;
    std::vector<std::uint32_t> drawItemMaterialOffsets_;
    std::array<RenderBackend::RenderLightItem, RenderBackend::kMaxSceneLights> lightItems_{};
    RenderCore::ContentPin activeEnvironmentPin_{};
    Asset::AssetId activeEnvironmentAsset_{};
    RenderBackend::EnvironmentHandle activeEnvironmentHandle_{};
    RenderCore::ContentPin pendingEnvironmentPin_{};
    Asset::AssetId pendingEnvironmentAsset_{};
    std::array<ResolvedGroup, 64> resolvedGroups_{};
    const std::thread::id observationThread_ = std::this_thread::get_id();
    std::array<RenderCore::RenderContentObservation, 64> observations_{};
    RenderCore::RenderContentObservation rejection_{};
    std::uint64_t observationFrame_ = 0;
};
static_assert(65 * sizeof(RenderCore::RenderContentObservation) +
                      65 * sizeof(RenderCore::RenderResidencyObservation) <=
                  32 * 1024,
              "Content observation feedback must fit its separate 32 KiB budget.");

} // namespace JetEngine::Renderer
