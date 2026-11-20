#include "ContentValidationGameInstance.h"
#include "World.h"
#include "Core/Public/Math.h"
namespace JetEngine::ContentValidation {
Core::RuntimeResult ContentValidationGameInstance::OnInit(const EngineRuntime::GameInstanceContext& context){
    content_=context.startupContent;
    if(!context.assets.IsValid() || !content_){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,"ContentValidation.Init","Selected cooked content is required.");}
    return Core::RuntimeResult::Success();
}
World::WorldDesc ContentValidationGameInstance::StartupWorld() const {World::WorldDesc desc;desc.name="ContentValidationScene";return desc;}
Core::RuntimeResult ContentValidationGameInstance::OnWorldOpening(World::World& world,const World::WorldDesc&){
    for(std::size_t i=0;i<demands_.size();++i){auto result=assets_.Request(content_->Files()[i].payload.id,demands_[i]);if(!result)return result;}
    viewpoint_=world.CreateEntity();auto placement=Math::Transform::Identity();placement.translation=Math::Vec3(0,0,-3);(void)world.SetLocalTransform(viewpoint_,placement);
    // Distinct typed geometry is consumed before the generic Asset service is
    // extracted. Population exceeds the old renderer cap for T074/T080 closure.
    constexpr std::uint32_t count=132;
    for(std::uint32_t index=0;index<count;++index){
        const auto entity=world.CreateEntity();auto local=Math::Transform::Identity();
        local.translation=Math::Vec3((static_cast<float>(index%16)-7.5f)*0.16f,(static_cast<float>(index/16)-3.5f)*0.16f,3.0f);
        local.scale=Math::Vec3(0.1f,0.1f,0.1f);(void)world.SetLocalTransform(entity,local);(void)world.SetDrawable(entity,true);
        if(!world.SetRenderContent(entity,{content_->Files()[0].payload.id,content_->Files()[2].payload.id}))return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,"ContentValidation.Content","Drawable reference rejected.");
    }
    return Core::RuntimeResult::Success();
}
void ContentValidationGameInstance::OnWorldClosing(World::World&,ObjectRuntime::ObjectCloseAccess) noexcept {for(auto& demand:demands_)if(demand.IsValid()){(void)assets_.Release(demand);demand={};}viewpoint_={};}
void ContentValidationGameInstance::OnShutdown() noexcept {content_=nullptr;assets_={};}
Core::RuntimeResult ContentValidationGameInstance::OnTick(const EngineRuntime::GameUpdateContext& context){
    for(auto demand:demands_)if(demand.IsValid()){Asset::AssetRequestStatus status;auto result=context.assets.Poll(demand,status);if(!result)return result;
        if(status.state==Asset::AssetRequestState::Failed)return Core::RuntimeResult::Failure(status.result.Code(),"ContentValidation.Content","Required cooked content failed.");}
    return Core::RuntimeResult::Success();
}
EngineRuntime::ViewpointDesc ContentValidationGameInstance::CurrentViewpoint() const {EngineRuntime::ViewpointDesc desc;desc.entity=viewpoint_;return desc;}
EngineRuntime::GameInstancePtr CreateContentValidationGameInstance(){return std::make_unique<ContentValidationGameInstance>();}
}
