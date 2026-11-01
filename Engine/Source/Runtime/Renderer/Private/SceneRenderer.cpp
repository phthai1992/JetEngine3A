#include "SceneRenderer.h"

#include "ICommandList.h"
#include "SceneConstants.h"

#include <array>
#include <algorithm>
#include <new>

namespace JetEngine::Renderer {
namespace {

constexpr GraphicsRHI::Color ClearColor{0.025F, 0.045F, 0.09F, 1.0F};

} // namespace

struct SceneRenderer::Constants final : Private::SceneConstants {};

SceneRenderer::SceneRenderer() = default;

SceneRenderer::~SceneRenderer() { Shutdown(); }

Core::RuntimeResult SceneRenderer::Initialize(GraphicsRHI::IGraphicsDevice& device,
                                              const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (device_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Initialize",
                                            "Scene renderer is already initialized.");
    }
    device_ = &device;
    constants_ = std::make_unique<Constants>();
    if(assets_)contentStore_=std::make_shared<RenderCore::GpuContentStore>(device);

    auto result=LoadSurface(surface);
    if (!result) { Shutdown(); }
    return result;
}

Core::RuntimeResult SceneRenderer::LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface){
    if(!device_||!surface.IsUsable())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Renderer.LoadSurface");
    surfaceGeneration_=surface.generation;contentSurface_=surface;return Core::RuntimeResult::Success();
}

void SceneRenderer::UnloadSurface(std::uint64_t surfaceGeneration) noexcept {
    if (!device_ || surfaceGeneration != surfaceGeneration_) { return; }
    for(auto& group:contentGroups_)if(group.pipeline.IsValid()){device_->DestroyGraphicsPipeline(group.pipeline);group.pipeline={};}
    surfaceGeneration_ = 0;
}

Core::RuntimeResult SceneRenderer::Render(const RenderCore::RenderScene& scene,
                                          GraphicsRHI::FrameContext& frame,std::shared_ptr<RenderCore::GpuContentStore> pins) {
    if (!frame.IsValid() || frame.surfaceGeneration != surfaceGeneration_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Render",
                                            "Frame and pipeline surface generations must match.");
    }
    // A closed World can leave an empty scene. It must release scoped content
    // too; waiting for the next populated scene would retain old uploads.
    if(contentScope_.IsValid()&&(contentScope_.domain!=scene.scope.domain||contentScope_.index!=scene.scope.index||contentScope_.generation!=scene.scope.generation))CloseContent();
    if(pins){
        if(pins->DeviceEpoch()!=frame.deviceEpoch)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"Renderer.PacketEpoch");
        auto selected=SelectContentScope(scene.scope,std::move(pins));if(!selected)return selected;
    }
    // Colour and depth clear together, in the one bind the render pass already
    // needs. A frame that lends no depth target -- the headless host's -- clears
    // exactly as it did before.
    frame.commandList->ClearRenderTarget(frame.renderTarget, ClearColor, frame.depthTarget);
    contentStats_={scene.items.size(),0,0,0};
    if(std::any_of(scene.items.begin(),scene.items.end(),[](const auto& item){return item.content.IsValid();}))return RenderContentScene(scene,frame);

    // An unbound/missing content reference is an explicit loading/skip result,
    // never a built-in mesh or a project shader selected by the engine.
    contentStats_.loading=scene.items.size();
    return Core::RuntimeResult::Success();
}

void SceneRenderer::Shutdown() noexcept {
    if (!device_) { return; }
    CloseContent();contentStore_.reset();
    constants_.reset();
    surfaceGeneration_ = 0;
    device_ = nullptr;
}

void SceneRenderer::CloseContent()noexcept{
    if(!device_)return;
    for(auto& group:contentGroups_){device_->DestroyGraphicsPipeline(group.pipeline);
        for(auto& batch:group.batches){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);}
    }
    contentGroups_.clear();contentStore_.reset();contentScope_={};
}
Core::RuntimeResult SceneRenderer::SelectContentScope(Asset::AssetScope scope,std::shared_ptr<RenderCore::GpuContentStore> pins){
    if(!assets_||!device_||!scope.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Renderer.ContentScope");
    const bool changed=contentScope_.domain!=scope.domain||contentScope_.index!=scope.index||contentScope_.generation!=scope.generation;
    if(changed || (pins&&pins!=contentStore_)){CloseContent();contentScope_=scope;}
    if(pins)contentStore_=std::move(pins);
    if(contentStore_&&contentStore_->DeviceEpoch()!=device_->DeviceEpoch()){CloseContent();contentScope_=scope;}
    if(!contentStore_){
        contentStore_=std::make_shared<RenderCore::GpuContentStore>(*device_);
        auto result=contentStore_->InitializeLifetime(*assets_);if(!result){contentStore_.reset();return result;}
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult SceneRenderer::PinFrame(const RenderCore::RenderScene& scene,std::shared_ptr<RenderCore::GpuContentStore>& output){
    if(scene.items.empty() || std::none_of(scene.items.begin(),scene.items.end(),[](const auto& item){return item.content.IsValid();})){output.reset();return Core::RuntimeResult::Success();}
    auto selected=SelectContentScope(scene.scope);if(!selected)return selected;
    std::array<RenderCore::RenderContent,64> seen{};std::size_t count=0;
    for(const auto& item:scene.items){
        if(!item.content.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::DataInvalid,"Renderer.ContentReference");
        if(std::any_of(seen.begin(),seen.begin()+count,[&](const auto& value){return value.mesh==item.content.mesh&&value.material==item.content.material;}))continue;
        if(count==seen.size())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Renderer.FramePins");
        seen[count++]=item.content;RenderCore::GpuContentView view;
        auto result=contentStore_->Ensure(item.content,assets_->Access(scene.scope),view);if(!result)return result;
    }
    output=contentStore_;return Core::RuntimeResult::Success();
}
Core::RuntimeResult SceneRenderer::RenderContentScene(const RenderCore::RenderScene& scene,GraphicsRHI::FrameContext& frame){
    using Code=Core::RuntimeResultCode;
    auto selected=SelectContentScope(scene.scope);if(!selected)return selected;
    for(const auto& item:scene.items){
        if(!item.content.IsValid())return GraphicsRHI::ContentFailure(Code::DataInvalid,"Renderer.ContentReference");
        const auto found=std::find_if(contentGroups_.begin(),contentGroups_.end(),[&](const auto& group){return group.content.mesh==item.content.mesh&&group.content.material==item.content.material;});
        if(found==contentGroups_.end()){
            if(contentGroups_.size()==64)return GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Groups");
            try{contentGroups_.push_back({item.content,{},{}});}catch(const std::bad_alloc&){return GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Groups");}
        }
    }
    for(auto& group:contentGroups_){
        const auto matches=[&](const auto& item){return item.content.mesh==group.content.mesh&&item.content.material==group.content.material;};
        const auto count=static_cast<std::size_t>(std::count_if(scene.items.begin(),scene.items.end(),matches));if(!count)continue;
        RenderCore::GpuContentView content;auto result=contentStore_->Ensure(group.content,assets_->Access(scene.scope),content);if(!result)return result;
        if(content.state!=RenderCore::GpuResidency::Resident){contentStats_.loading+=count;continue;}
        if(!group.pipeline.IsValid()){
            GraphicsRHI::GraphicsPipelineDesc pipeline;pipeline.vertexShader=content.vertexShader;pipeline.fragmentShader=content.fragmentShader;
            pipeline.colorFormat=contentSurface_.colorFormat;pipeline.vertexStride=content.vertexStride;pipeline.vertexAttributeCount=3;
            pipeline.vertexAttributes[0]={0,GraphicsRHI::GraphicsFormat::R32G32B32Float,0,GraphicsRHI::VertexSemantic::Position};
            pipeline.vertexAttributes[1]={1,GraphicsRHI::GraphicsFormat::R32G32B32Float,12,GraphicsRHI::VertexSemantic::Normal};
            pipeline.vertexAttributes[2]={2,GraphicsRHI::GraphicsFormat::R32G32Float,24,GraphicsRHI::VertexSemantic::TexCoord0};
            pipeline.depthTest=pipeline.depthWrite=true;pipeline.bindingLayout=content.layout;pipeline.shaderLayoutKey=content.shaderInterface.key;
            pipeline.shaderLayoutVersion=content.shaderInterface.version;pipeline.shaderBindings=content.shaderInterface.bindings;pipeline.shaderBindingCount=content.shaderInterface.bindingCount;
            result=device_->CreateGraphicsPipeline(pipeline,group.pipeline);if(!result)return result;
        }
        const auto batches=(count+127)/128;
        while(group.batches.size()<batches){
            ContentBatch batch;GraphicsRHI::BufferDesc constants{sizeof(Private::SceneConstants),sizeof(Private::SceneConstants),GraphicsRHI::BufferUsage::Uniform,GraphicsRHI::MemoryUsage::CpuToGpu};
            result=device_->CreateBuffer(constants,nullptr,0,batch.constants);if(!result)return result;
            std::array<GraphicsRHI::BindingValue,3> values{};
            for(std::size_t i=0;i<content.shaderInterface.bindingCount;++i){const auto& binding=content.shaderInterface.bindings[i];values[i].group=binding.group;values[i].binding=binding.binding;values[i].kind=binding.kind;
                if(binding.kind==GraphicsRHI::BindingKind::UniformBuffer)values[i].buffer=batch.constants;
                else if(binding.kind==GraphicsRHI::BindingKind::SampledTexture2D)values[i].texture=content.texture;else values[i].sampler=content.sampler;}
            result=device_->CreateBindingSet({content.layout,values.data(),content.shaderInterface.bindingCount},batch.bindings);
            if(!result){device_->DestroyBuffer(batch.constants);return result;}
            try{group.batches.push_back(batch);}catch(const std::bad_alloc&){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);return GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Batches");}
        }
        std::size_t cursor=0;
        for(std::size_t batch=0;batch<batches;++batch){
            constants_->viewProjection=scene.view.projection*scene.view.view;std::size_t instances=0;
            while(cursor<scene.items.size()&&instances<128){const auto& item=scene.items[cursor++];if(matches(item))constants_->world[instances++]=item.world;}
            result=device_->UpdateBuffer(group.batches[batch].constants,constants_.get(),sizeof(Private::SceneConstants));if(!result)return result;
            frame.commandList->BindGraphicsPipeline(group.pipeline);frame.commandList->BindVertexBuffer(content.vertices,content.vertexStride,0);
            result=frame.commandList->BindIndexBuffer(content.indices,content.indexFormat,0);if(!result)return result;
            result=frame.commandList->BindBindingSet(group.batches[batch].bindings);if(!result)return result;
            result=frame.commandList->DrawIndexed(content.indexCount,0,0,static_cast<std::uint32_t>(instances));if(!result)return result;
            contentStats_.rendered+=instances;++contentStats_.batches;
        }
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::Renderer
