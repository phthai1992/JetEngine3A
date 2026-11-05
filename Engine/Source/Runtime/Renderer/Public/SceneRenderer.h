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
    // Owner-thread, unchanged output on invalid query; no Ensure/admission.
    Core::RuntimeResult QueryContent(const RenderCore::RenderContentQuery&,RenderCore::RenderContentObservation&)const;
    Core::RuntimeResult Submitted(const RenderCore::ContentPin&,std::uint64_t serial);
    void TrimContent()noexcept;
    void CollectContent()noexcept{if(contentStore_)contentStore_->Collect();}
    RenderCore::GpuContentStats ResidencyStats()const noexcept{return contentStore_?contentStore_->Stats():RenderCore::GpuContentStats{};}
    void Shutdown() noexcept;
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
    struct ContentBatch final{GraphicsRHI::BufferHandle constants{};GraphicsRHI::BindingSetHandle bindings{};};
    struct ContentGroup final{RenderCore::RenderContent content{};GraphicsRHI::PipelineHandle pipeline{};std::vector<ContentBatch> batches;GraphicsRHI::BindingLayoutHandle layout{};};
    Core::RuntimeResult RenderContentScene(const RenderCore::RenderScene&,GraphicsRHI::FrameContext&);
    void CloseContent()noexcept;
    Core::RuntimeResult SelectContentScope(Asset::AssetScope,const RenderCore::ContentPin* pins=nullptr);
    void Feedback(RenderCore::RenderContent,Asset::AssetScope,RenderCore::RenderContentState,
        Core::RuntimeResultCode,RenderCore::RenderObservationStage,std::uint64_t);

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
