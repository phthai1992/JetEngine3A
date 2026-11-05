#include "SceneRenderer.h"

#include "ICommandList.h"
#include "SceneConstants.h"

#include <array>
#include <algorithm>
#include <new>

namespace JetEngine::Renderer {
namespace {

constexpr GraphicsRHI::Color ClearColor{0.025F, 0.045F, 0.09F, 1.0F};
bool Same(Asset::AssetScope a,Asset::AssetScope b){return a.domain==b.domain&&a.index==b.index&&a.generation==b.generation;}
bool Same(RenderCore::RenderContent a,RenderCore::RenderContent b){return a.mesh==b.mesh&&a.material==b.material;}

} // namespace

struct SceneRenderer::Constants final : Private::SceneConstants {};

SceneRenderer::SceneRenderer() = default;

SceneRenderer::~SceneRenderer() { Shutdown(); }
Core::RuntimeResult SceneRenderer::QueryContent(const RenderCore::RenderContentQuery& query,RenderCore::RenderContentObservation& output)const{
    if(observationThread_!=std::this_thread::get_id())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::ThreadViolation,"Renderer.ContentObservation");
    if(!query.scope.IsValid()||!query.content.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Renderer.ContentObservation");
    RenderCore::RenderContentObservation observed;observed.scope=query.scope;observed.content=query.content;
    observed.deviceEpoch=device_?device_->DeviceEpoch():0;observed.surfaceGeneration=surfaceGeneration_;
    if(!device_||!surfaceGeneration_||!observed.deviceEpoch){observed.state=RenderCore::RenderContentState::Unavailable;output=observed;return Core::RuntimeResult::Success();}
    const RenderCore::RenderContentObservation* found=nullptr;
    for(const auto& entry:observations_)if(Same(entry.content,query.content)){found=&entry;break;}
    if(!found&&Same(rejection_.scope,query.scope)&&Same(rejection_.content,query.content))found=&rejection_;
    RenderCore::RenderResidencyObservation residency;bool claimed=false;
    if(contentStore_){auto r=contentStore_->Observe(query.content,query.scope,residency);if(!r)return r;claimed=residency.state!=RenderCore::RenderResidencyState::NotRequested;}
    if(found&&(!claimed&&found!=&rejection_)){output=observed;return Core::RuntimeResult::Success();}
    if(found){
        if(found->deviceEpoch==observed.deviceEpoch&&found->surfaceGeneration==surfaceGeneration_&&(!claimed||found->generation==residency.generation)){observed=*found;observed.scope=query.scope;}
        else observed.state=RenderCore::RenderContentState::Unavailable;
    }
    output=observed;return Core::RuntimeResult::Success();
}
void SceneRenderer::Feedback(RenderCore::RenderContent content,Asset::AssetScope scope,RenderCore::RenderContentState state,
    Core::RuntimeResultCode code,RenderCore::RenderObservationStage stage,std::uint64_t frame){
    if(!scope.IsValid()||!content.IsValid())return;
    RenderCore::RenderResidencyObservation current;
    if(state==RenderCore::RenderContentState::Failed&&(!contentStore_||!contentStore_->Observe(content,scope,current)||current.state==RenderCore::RenderResidencyState::NotRequested)){
        rejection_={scope,content,state,code,stage,device_?device_->DeviceEpoch():0,surfaceGeneration_,frame,0};return;
    }
    RenderCore::RenderContentObservation* entry=nullptr;
    for(auto& item:observations_)if(Same(item.content,content)){entry=&item;break;}
    if(!entry)for(auto& item:observations_)if(!item.scope.IsValid()){entry=&item;break;}
    if(!entry){for(auto& item:observations_){RenderCore::RenderResidencyObservation live;if(contentStore_&&contentStore_->Observe(item.content,live)&&live.generation!=item.generation){entry=&item;break;}}}
    if(!entry&&(!rejection_.scope.IsValid()||(Same(rejection_.scope,scope)&&Same(rejection_.content,content))))entry=&rejection_;
    if(!entry)return;
    RenderCore::RenderResidencyObservation live;if(contentStore_)(void)contentStore_->Observe(content,live);
    *entry={scope,content,state,code,stage,device_?device_->DeviceEpoch():0,surfaceGeneration_,frame,live.generation};
}

Core::RuntimeResult SceneRenderer::Initialize(GraphicsRHI::IGraphicsDevice& device,
                                              const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (device_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Initialize",
                                            "Scene renderer is already initialized.");
    }
    if(contentStores_&&contentStores_->HasPins())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Renderer.PinnedService");
    device_ = &device;
    constants_ = std::make_unique<Constants>();
    if(assets_)contentStores_=std::make_unique<RenderCore::GpuContentStorePool>(device,*assets_);
    contentStore_=nullptr;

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
    for(auto& entry:observations_)if(entry.scope.IsValid()){entry.state=RenderCore::RenderContentState::Unavailable;entry.stage=RenderCore::RenderObservationStage::Surface;}
    if(rejection_.scope.IsValid()){rejection_.state=RenderCore::RenderContentState::Unavailable;rejection_.stage=RenderCore::RenderObservationStage::Surface;}
    surfaceGeneration_ = 0;
}

Core::RuntimeResult SceneRenderer::Render(const RenderCore::RenderScene& scene,
                                          GraphicsRHI::FrameContext& frame,const RenderCore::ContentPin& pins) {
    if (!frame.IsValid() || frame.surfaceGeneration != surfaceGeneration_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Render",
                                            "Frame and pipeline surface generations must match.");
    }
    if(!device_||(device_->DeviceEpoch()&&frame.deviceEpoch!=device_->DeviceEpoch()))return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"Renderer.PacketEpoch");
    observationFrame_=frame.frameNumber;
    // A closed World can leave an empty scene. It must release scoped content
    // too; waiting for the next populated scene would retain old uploads.
    if(contentScope_.IsValid()&&(contentScope_.domain!=scene.scope.domain||contentScope_.index!=scene.scope.index||contentScope_.generation!=scene.scope.generation))CloseContent();
    struct PinsGuard {const RenderCore::ContentPin*& target;~PinsGuard(){target=nullptr;}} guard{renderingPins_};renderingPins_=pins?&pins:nullptr;
    if(pins){
        if(pins->DeviceEpoch()!=frame.deviceEpoch)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"Renderer.PacketEpoch");
        auto selected=SelectContentScope(scene.scope,&pins);if(!selected)return selected;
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
    CloseContent();if(contentStores_)(void)contentStores_->Shutdown();
    constants_.reset();
    surfaceGeneration_ = 0;
    device_ = nullptr;
}

void SceneRenderer::CloseContent()noexcept{
    if(!device_)return;
    for(auto& group:contentGroups_){device_->DestroyGraphicsPipeline(group.pipeline);
        for(auto& batch:group.batches){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);}
    }
    contentGroups_.clear();contentStore_=nullptr;if(contentStores_)contentStores_->DropScope(contentScope_);contentScope_={};
    observations_={};rejection_={};
}
Core::RuntimeResult SceneRenderer::SelectContentScope(Asset::AssetScope scope,const RenderCore::ContentPin* pins){
    if(!device_||!assets_||!scope.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Renderer.Scope");
    if(!contentStores_)contentStores_=std::make_unique<RenderCore::GpuContentStorePool>(*device_,*assets_);
    const bool changed=contentScope_.domain!=scope.domain||contentScope_.index!=scope.index||contentScope_.generation!=scope.generation;
    RenderCore::GpuContentStore* selected=nullptr;
    if(pins){selected=contentStores_->Resolve(*pins);auto qualified=pins->Scope();if(!selected||qualified.domain!=scope.domain||qualified.index!=scope.index||qualified.generation!=scope.generation)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"Renderer.PinScope");}
    if(changed||(selected&&selected!=contentStore_))CloseContent();
    if(!selected&&contentStore_&&!changed)return Core::RuntimeResult::Success();
    if(!selected){auto result=contentStores_->Select(scope,selected);if(!result)return result;}
    if(selected->DeviceEpoch()!=device_->DeviceEpoch())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"Renderer.PinEpoch");
    contentStore_=selected;contentScope_=scope;return Core::RuntimeResult::Success();
}
Core::RuntimeResult SceneRenderer::PinFrame(const RenderCore::RenderScene& scene,RenderCore::ContentPin& output,std::uint64_t frameNumber){
    if(scene.items.empty()||std::none_of(scene.items.begin(),scene.items.end(),[](const auto& item){return item.content.IsValid();})){if(contentStore_)contentStore_->Reconcile(nullptr,nullptr,0);output.reset();return Core::RuntimeResult::Success();}
    auto selected=SelectContentScope(scene.scope);if(!selected)return selected;
    std::array<RenderCore::RenderContent,64> seen{};std::array<Asset::AssetScope,64> scopes{};std::size_t count=0;
    for(const auto& item:scene.items){if(!item.content.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::DataInvalid,"Renderer.ContentReference");auto scope=item.scope.IsValid()?item.scope:scene.scope;bool exists=false;for(std::size_t i=0;i<count;++i)exists|=Same(seen[i],item.content)&&Same(scopes[i],scope);if(exists)continue;if(count==64){Feedback(item.content,scope,RenderCore::RenderContentState::Failed,Core::RuntimeResultCode::CapacityExceeded,RenderCore::RenderObservationStage::Admission,frameNumber);return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Renderer.FramePins");}seen[count]=item.content;scopes[count++]=scope;}
    contentStore_->Reconcile(seen.data(),scopes.data(),count);
    for(std::size_t i=0;i<count;++i){RenderCore::GpuContentView view;RenderCore::RenderContentObservation prior;const bool ready=QueryContent({scopes[i],seen[i]},prior)&&prior.state==RenderCore::RenderContentState::Ready;auto result=contentStore_->Ensure(seen[i],assets_->Access(scopes[i]),view);RenderCore::RenderResidencyObservation progress;(void)contentStore_->Observe(seen[i],progress);Feedback(seen[i],scopes[i],!result?RenderCore::RenderContentState::Failed:ready&&view.state==RenderCore::GpuResidency::Resident?RenderCore::RenderContentState::Ready:RenderCore::RenderContentState::Loading,result.Code(),progress.stage,frameNumber);if(!result)return result;}
    return contentStore_->Pin(seen.data(),scopes.data(),count,scene.scope,output);
}
Core::RuntimeResult SceneRenderer::RenderContentScene(const RenderCore::RenderScene& scene,GraphicsRHI::FrameContext& frame){
    using Code=Core::RuntimeResultCode;
    auto failed=[&](RenderCore::RenderContent content,const Core::RuntimeResult& result,RenderCore::RenderObservationStage stage){
        Feedback(content,scene.scope,RenderCore::RenderContentState::Failed,result.Code(),stage,frame.frameNumber);return result;
    };
    auto selected=SelectContentScope(scene.scope,renderingPins_);if(!selected)return failed(scene.items[0].content,selected,RenderCore::RenderObservationStage::Scope);
    for(auto i=contentGroups_.begin();i!=contentGroups_.end();){bool live=std::any_of(scene.items.begin(),scene.items.end(),[&](const auto& item){return Same(item.content,i->content);});if(live){++i;continue;}device_->DestroyGraphicsPipeline(i->pipeline);for(auto& batch:i->batches){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);}i=contentGroups_.erase(i);}
    for(const auto& item:scene.items){
        if(!item.content.IsValid())return GraphicsRHI::ContentFailure(Code::DataInvalid,"Renderer.ContentReference");
        const auto found=std::find_if(contentGroups_.begin(),contentGroups_.end(),[&](const auto& group){return group.content.mesh==item.content.mesh&&group.content.material==item.content.material;});
        if(found==contentGroups_.end()){
            if(contentGroups_.size()==64)return failed(item.content,GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Groups"),RenderCore::RenderObservationStage::Admission);
            try{contentGroups_.push_back({item.content,{},{}});}catch(const std::bad_alloc&){return failed(item.content,GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Groups"),RenderCore::RenderObservationStage::Admission);}
            Feedback(item.content,scene.scope,RenderCore::RenderContentState::Loading,Code::Success,RenderCore::RenderObservationStage::Admission,frame.frameNumber);
        }
    }
    if(!renderingPins_){std::array<RenderCore::RenderContent,64> c{};std::array<Asset::AssetScope,64> scopes{};std::size_t n=0;for(const auto& item:scene.items){auto scope=item.scope.IsValid()?item.scope:scene.scope;bool found=false;for(std::size_t i=0;i<n;++i)found|=Same(c[i],item.content)&&Same(scopes[i],scope);if(found)continue;if(n==64)return GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.ScopeClaims");c[n]=item.content;scopes[n++]=scope;}contentStore_->Reconcile(c.data(),scopes.data(),n);}
    for(auto& group:contentGroups_){
        const auto matches=[&](const auto& item){return item.content.mesh==group.content.mesh&&item.content.material==group.content.material;};
        const auto count=static_cast<std::size_t>(std::count_if(scene.items.begin(),scene.items.end(),matches));if(!count)continue;
        const auto source=std::find_if(scene.items.begin(),scene.items.end(),matches);
        const auto scope=source->scope.IsValid()?source->scope:scene.scope;
        RenderCore::GpuContentView content;auto result=renderingPins_?contentStore_->EnsurePinned(group.content,*renderingPins_,content):contentStore_->Ensure(group.content,assets_->Access(scope),content);
        RenderCore::RenderResidencyObservation progress;(void)contentStore_->Observe(group.content,progress);
        if(!result)return failed(group.content,result,progress.stage);
        if(content.state!=RenderCore::GpuResidency::Resident){
            Feedback(group.content,scene.scope,RenderCore::RenderContentState::Loading,Code::Success,progress.stage,frame.frameNumber);
            contentStats_.loading+=count;continue;
        }
        if(group.layout.IsValid()&&!(group.layout==content.layout)){device_->DestroyGraphicsPipeline(group.pipeline);group.pipeline={};for(auto& batch:group.batches){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);}group.batches.clear();}
        group.layout=content.layout;
        if(!group.pipeline.IsValid()){
            GraphicsRHI::GraphicsPipelineDesc pipeline;pipeline.vertexShader=content.vertexShader;pipeline.fragmentShader=content.fragmentShader;
            pipeline.colorFormat=contentSurface_.colorFormat;pipeline.vertexStride=content.vertexStride;pipeline.vertexAttributeCount=3;
            pipeline.vertexAttributes[0]={0,GraphicsRHI::GraphicsFormat::R32G32B32Float,0,GraphicsRHI::VertexSemantic::Position};
            pipeline.vertexAttributes[1]={1,GraphicsRHI::GraphicsFormat::R32G32B32Float,12,GraphicsRHI::VertexSemantic::Normal};
            pipeline.vertexAttributes[2]={2,GraphicsRHI::GraphicsFormat::R32G32Float,24,GraphicsRHI::VertexSemantic::TexCoord0};
            pipeline.depthTest=pipeline.depthWrite=true;pipeline.bindingLayout=content.layout;pipeline.shaderLayoutKey=content.shaderInterface.key;
            pipeline.shaderLayoutVersion=content.shaderInterface.version;pipeline.shaderBindings=content.shaderInterface.bindings;pipeline.shaderBindingCount=content.shaderInterface.bindingCount;
            result=device_->CreateGraphicsPipeline(pipeline,group.pipeline);if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Pipeline);
        }
        const auto batches=(count+127)/128;
        while(group.batches.size()<batches){
            ContentBatch batch;GraphicsRHI::BufferDesc constants{sizeof(Private::SceneConstants),sizeof(Private::SceneConstants),GraphicsRHI::BufferUsage::Uniform,GraphicsRHI::MemoryUsage::CpuToGpu};
            result=device_->CreateBuffer(constants,nullptr,0,batch.constants);if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Bindings);
            std::array<GraphicsRHI::BindingValue,3> values{};
            for(std::size_t i=0;i<content.shaderInterface.bindingCount;++i){const auto& binding=content.shaderInterface.bindings[i];values[i].group=binding.group;values[i].binding=binding.binding;values[i].kind=binding.kind;
                if(binding.kind==GraphicsRHI::BindingKind::UniformBuffer)values[i].buffer=batch.constants;
                else if(binding.kind==GraphicsRHI::BindingKind::SampledTexture2D)values[i].texture=content.texture;else values[i].sampler=content.sampler;}
            result=device_->CreateBindingSet({content.layout,values.data(),content.shaderInterface.bindingCount},batch.bindings);
            if(!result){device_->DestroyBuffer(batch.constants);return failed(group.content,result,RenderCore::RenderObservationStage::Bindings);}
            try{group.batches.push_back(batch);}catch(const std::bad_alloc&){device_->DestroyBindingSet(batch.bindings);device_->DestroyBuffer(batch.constants);return failed(group.content,GraphicsRHI::ContentFailure(Code::CapacityExceeded,"Renderer.Batches"),RenderCore::RenderObservationStage::Bindings);}
        }
        std::size_t cursor=0;
        for(std::size_t batch=0;batch<batches;++batch){
            constants_->viewProjection=scene.view.projection*scene.view.view;std::size_t instances=0;
            while(cursor<scene.items.size()&&instances<128){const auto& item=scene.items[cursor++];if(matches(item))constants_->world[instances++]=item.world;}
            result=device_->UpdateBuffer(group.batches[batch].constants,constants_.get(),sizeof(Private::SceneConstants));if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Submission);
            frame.commandList->BindGraphicsPipeline(group.pipeline);frame.commandList->BindVertexBuffer(content.vertices,content.vertexStride,0);
            result=frame.commandList->BindIndexBuffer(content.indices,content.indexFormat,0);if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Submission);
            result=frame.commandList->BindBindingSet(group.batches[batch].bindings);if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Submission);
            result=frame.commandList->DrawIndexed(content.indexCount,0,0,static_cast<std::uint32_t>(instances));if(!result)return failed(group.content,result,RenderCore::RenderObservationStage::Submission);
            contentStats_.rendered+=instances;++contentStats_.batches;
        }
        Feedback(group.content,scene.scope,RenderCore::RenderContentState::Ready,Code::Success,RenderCore::RenderObservationStage::Submission,frame.frameNumber);
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SceneRenderer::Submitted(const RenderCore::ContentPin& pin,std::uint64_t serial){return pin&&contentStore_?contentStore_->Submitted(pin,serial):Core::RuntimeResult::Success();}
void SceneRenderer::TrimContent()noexcept{if(contentStore_)contentStore_->Trim();}
} // namespace JetEngine::Renderer
