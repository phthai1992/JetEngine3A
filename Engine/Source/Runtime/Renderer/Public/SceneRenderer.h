#pragma once

#include "FrameContext.h"
#include "GraphicsTypes.h"
#include "IGraphicsDevice.h"
#include "RenderScene.h"
#include "RenderSurfaceDesc.h"
#include "RuntimeResult.h"
#include "GpuContentStore.h"
#include "RenderContentObservation.h"
#include <thread>
#include <array>
#include <tuple>
#include <vector>

#include <cstdint>
#include <memory>

namespace JetEngine::Renderer {

// Turns the frame's RenderScene snapshot into draw commands. Deliberately the
// same lifecycle shape as the BuiltinTriangle it replaces, so the migration is
// a change of data source rather than of structure, and the existing
// presentation-surface lifecycle tests keep applying unchanged.
//
// Owns its GPU resources and must release them before the graphics device is
// shut down. `device` is borrowed for the object's whole life; `frame` is
// borrowed for one Render call and is invalid after submission or discard.
// The snapshot is borrowed for one Render call within its validity window
// (start of Extract to end of Render, same frame).
class SceneRenderer final {
public:
    SceneRenderer();
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(GraphicsRHI::IGraphicsDevice& device,
                                                 const GraphicsRHI::RenderSurfaceDesc& surface);
    [[nodiscard]] Core::RuntimeResult LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface);
    void UnloadSurface(std::uint64_t surfaceGeneration) noexcept;

    // Reads the snapshot only. Never touches World, never mutates the scene.
    // Composes projection * view once per frame, not once per item -- the
    // column-vector order the pinned math library uses; SceneRendererTests
    // asserts the composed result against a CPU-computed expectation.
    [[nodiscard]] Core::RuntimeResult Render(const RenderCore::RenderScene& scene,
                                             GraphicsRHI::FrameContext& frame,
                                             const RenderCore::ContentPin& pins={});

    Core::RuntimeResult PinFrame(const RenderCore::RenderScene&,RenderCore::ContentPin&,std::uint64_t frameNumber=0);
    Core::RuntimeResult ReserveSelection(const RenderCore::GpuSelectionSpec&,Asset::AssetScope,RenderCore::RenderSelectionId&,RenderCore::GpuSelectionTicket&);
    Core::RuntimeResult CommitSelection(RenderCore::GpuSelectionTicket);
    Core::RuntimeResult CancelSelection(RenderCore::GpuSelectionTicket)noexcept;
    Core::RuntimeResult ReleaseSelection(RenderCore::RenderSelectionId,Asset::AssetScope)noexcept;
    Core::RuntimeResult ReacquireSelection(RenderCore::RenderSelectionId,Asset::AssetScope,RenderCore::GpuSelectionTicket&);
    Core::RuntimeResult DescribeSelection(RenderCore::RenderSelectionId,RenderCore::GpuSelectionInfo&)const;
    Core::RuntimeResult DescribeSelection(RenderCore::RenderSelectionId,Asset::AssetScope,RenderCore::GpuSelectionInfo&)const;
    // Owner-thread, unchanged output on invalid query; no Ensure/admission.
    Core::RuntimeResult QueryContent(const RenderCore::RenderContentQuery&,RenderCore::RenderContentObservation&)const;
    Core::RuntimeResult Submitted(const RenderCore::ContentPin&,std::uint64_t serial);
    void TrimContent()noexcept;
    void CollectContent()noexcept{if(auto* store=ActiveStore())store->Collect();}
    RenderCore::GpuContentStats ResidencyStats()const noexcept{auto* store=ActiveStore();return store?store->Stats():RenderCore::GpuContentStats{};}
    Core::RuntimeResult ObserveResidencyRetention(RenderCore::GpuRetentionObservation& out)const{auto* store=ActiveStore();if(!store){out={};return Core::RuntimeResult::Success();}return store->ObserveRetention(out);}
    bool HasPins()const noexcept{return contentStores_&&contentStores_->HasPins();}
    bool Shutdown() noexcept;
    void BindDevice(GraphicsRHI::IGraphicsDevice& device)noexcept;
    void SetAssetService(Asset::AssetSessionService* service)noexcept{assets_=service;}
    struct ContentStats final{std::uint64_t items=0,rendered=0,loading=0,batches=0;};
    ContentStats LastContentStats()const noexcept{return contentStats_;}
    std::size_t ContentMetadataBytes()const noexcept{
        std::size_t bytes=contentStores_?contentStores_->MetadataBytes():0;bytes+=contentGroups_.capacity()*sizeof(ContentGroup);
        for(const auto& group:contentGroups_)bytes+=group.batches.capacity()*sizeof(ContentBatch);
        return bytes+sizeof(observations_)+sizeof(rejection_);
    }

private:
    struct Constants; // the CPU mirror of the shader constant block (private)
    static constexpr std::size_t kMaxSections=std::tuple_size_v<decltype(RenderCore::GpuContentView::sections)>;
    struct ContentBatch final{
        GraphicsRHI::BufferHandle constants{};
        std::array<GraphicsRHI::BindingSetHandle,kMaxSections> bindings{};
    };
    struct ContentGroup final{
        RenderCore::RenderContent content{};
        std::uint32_t sectionCount=0;
        std::array<GraphicsRHI::PipelineHandle,kMaxSections> pipelines{};
        std::vector<ContentBatch> batches;
        std::array<GraphicsRHI::BindingLayoutHandle,kMaxSections> layouts{};
    };
    void DestroyGroup(ContentGroup&)noexcept;
    RenderCore::GpuContentStore* ActiveStore()const noexcept{return contentStore_?contentStore_:(contentStores_?contentStores_->Current():nullptr);}
    Core::RuntimeResult RenderContentScene(const RenderCore::RenderScene&,GraphicsRHI::FrameContext&);
    void CloseContent()noexcept;
    Core::RuntimeResult SelectContentScope(Asset::AssetScope,const RenderCore::ContentPin* pins=nullptr);
    void Feedback(RenderCore::RenderContent,Asset::AssetScope,RenderCore::RenderContentState,
        Core::RuntimeResultCode,RenderCore::RenderObservationStage,std::uint64_t,
        std::uint32_t=0xFFFFFFFFu,std::uint32_t=0xFFFFFFFFu,Asset::AssetId={});

    GraphicsRHI::IGraphicsDevice* device_ = nullptr;
    std::unique_ptr<Constants> constants_;
    std::uint64_t surfaceGeneration_ = 0;
    Asset::AssetSessionService* assets_=nullptr;
    std::unique_ptr<RenderCore::GpuContentStorePool> contentStores_;
    RenderCore::GpuContentStore* contentStore_=nullptr;
    const RenderCore::ContentPin* renderingPins_=nullptr;
    Asset::AssetScope contentScope_{};
    std::vector<ContentGroup> contentGroups_;
    GraphicsRHI::RenderSurfaceDesc contentSurface_{};
    ContentStats contentStats_{};
    const std::thread::id observationThread_=std::this_thread::get_id();
    std::array<RenderCore::RenderContentObservation,64> observations_{};
    RenderCore::RenderContentObservation rejection_{};
    std::uint64_t observationFrame_=0;
};
static_assert(65*sizeof(RenderCore::RenderContentObservation)+65*sizeof(RenderCore::RenderResidencyObservation)<=32*1024,
    "Content observation feedback must fit its separate 32 KiB budget.");

} // namespace JetEngine::Renderer
