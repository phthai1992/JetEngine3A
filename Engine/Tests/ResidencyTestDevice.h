#pragma once
#include "IGraphicsDevice.h"
#include "ICommandList.h"
#include "TestFramework.h"
#include <map>
#include <vector>
namespace JetEngine::Tests {
class ResidencyTestDevice final:public GraphicsRHI::IGraphicsDevice{
public:
    std::uint32_t next=1;std::uint64_t ticket=1;GraphicsRHI::GraphicsPipelineDesc pipeline;
    std::uint64_t epoch=1;std::uint64_t submitted=0,completed=0;unsigned uploadPolls=0;bool holdUploads=false,failUploads=false,failPipeline=false;
    // Opt-in frame delivery for headless integration. Existing resource tests
    // retain skipped acquire and their explicitly controlled fence serials.
    bool acquireReady=false;
    std::uint64_t completionLag=0;
    std::vector<std::vector<std::uint8_t>> updates;std::map<std::uint32_t,unsigned> buffers,deleted;unsigned released=0,pipelines=0,destroyedPipelines=0;
    Core::RuntimeResult QueryResourceStats(GraphicsRHI::GraphicsResourceStats& out)const override{out={};out.submittedSerial=submitted;out.completedSerial=completed;return Core::RuntimeResult::Success();}
    Core::RuntimeResult Initialize()override{return Core::RuntimeResult::Success();}Core::RuntimeResult WaitIdle()override{if(acquireReady)completed=submitted;return Core::RuntimeResult::Success();}void Shutdown()noexcept override{}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface)override{surfaceGeneration_=surface.generation;if(acquireReady){surface.colorFormat=GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;surface.imageCount=2;}return Core::RuntimeResult::Success();}void UnloadRenderSurface(std::uint64_t)noexcept override{surfaceGeneration_=0;}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&,const void*,std::size_t,GraphicsRHI::BufferHandle& out)override{out={next++,1};buffers[out.Index()]=1;return Core::RuntimeResult::Success();}
    void DestroyBuffer(GraphicsRHI::BufferHandle handle)noexcept override{if(handle.IsValid())++deleted[handle.Index()];}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle,const void* data,std::size_t bytes)override{updates.emplace_back(static_cast<const std::uint8_t*>(data),static_cast<const std::uint8_t*>(data)+bytes);return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,GraphicsRHI::PipelineHandle& out)override{
        pipeline=desc;if(failPipeline)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,"Fixture.Pipeline");
        out={next++,1};++pipelines;return Core::RuntimeResult::Success();}
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle handle)noexcept override{if(handle.IsValid())++destroyedPipelines;}
    GraphicsRHI::GraphicsCapabilities Capabilities()const noexcept override{GraphicsRHI::GraphicsCapabilities result;result.indexedDraws=result.texturesRGBA8=result.samplers=result.bindingSets=result.trackedUploads=true;return result;}
    std::uint64_t DeviceEpoch()const noexcept override{return epoch;}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& desc,GraphicsRHI::BindingLayoutHandle& out)override{auto valid=GraphicsRHI::ValidateBindingLayout(desc);if(valid)out={next++,1};return valid;}
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,GraphicsRHI::BindingSetHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,GraphicsRHI::SamplerHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t bytes,GraphicsRHI::BufferHandle& out,GraphicsRHI::UploadTicket& upload)override{auto result=CreateBuffer(desc,data,bytes,out);upload={1,ticket++};return result;}
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&,const GraphicsRHI::TextureMipData*,std::size_t,GraphicsRHI::TextureHandle& out,GraphicsRHI::UploadTicket& upload)override{out={next++,1};upload={1,ticket++};return Core::RuntimeResult::Success();}
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket,GraphicsRHI::UploadStatus& out)override{
        ++uploadPolls;out.state=failUploads?GraphicsRHI::UploadState::Failed:holdUploads?GraphicsRHI::UploadState::Pending:GraphicsRHI::UploadState::Completed;
        if(failUploads)out.result=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,"Fixture.Upload");return Core::RuntimeResult::Success();}
    Core::RuntimeResult CancelUpload(GraphicsRHI::UploadTicket)override{return Core::RuntimeResult::Success();}
    Core::RuntimeResult ReleaseUpload(GraphicsRHI::UploadTicket)override{++released;return Core::RuntimeResult::Success();}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,GraphicsRHI::FrameContext& frame)override{
        if(!acquireReady||!surfaceGeneration_)return {GraphicsRHI::FrameAcquireStatus::Skipped,Core::RuntimeResult::Success()};
        frame.surfaceGeneration=surfaceGeneration_;frame.frameNumber=frameNumber;frame.commandList=&commands_;frame.renderTarget={1,1};return {GraphicsRHI::FrameAcquireStatus::Ready,Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame)override{if(acquireReady){++submitted;completed=submitted>completionLag?submitted-completionLag:0;}frame.Invalidate();return Core::RuntimeResult::Success();}void DiscardFrame(GraphicsRHI::FrameContext& frame)noexcept override{frame.Invalidate();}
private:
    class Commands final:public GraphicsRHI::ICommandList {
        void SetRenderTarget(GraphicsRHI::RenderTargetHandle)override{}
        void ClearRenderTarget(GraphicsRHI::RenderTargetHandle,const GraphicsRHI::Color&,GraphicsRHI::RenderTargetHandle)override{}
        void BindGraphicsPipeline(GraphicsRHI::PipelineHandle)override{}
        void BindVertexBuffer(GraphicsRHI::BufferHandle,std::uint32_t,std::uint64_t)override{}
        void BindConstantBuffer(GraphicsRHI::BufferHandle)override{}
        void Draw(std::uint32_t,std::uint32_t,std::uint32_t)override{}
        Core::RuntimeResult BindIndexBuffer(GraphicsRHI::BufferHandle,GraphicsRHI::IndexFormat,std::uint64_t)override{return Core::RuntimeResult::Success();}
        Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle)override{return Core::RuntimeResult::Success();}
        Core::RuntimeResult DrawIndexed(std::uint32_t,std::uint32_t,std::int32_t,std::uint32_t)override{return Core::RuntimeResult::Success();}
    } commands_;
    std::uint64_t surfaceGeneration_=0;
};
}
