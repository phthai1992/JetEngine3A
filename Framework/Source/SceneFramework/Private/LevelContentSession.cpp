#include "LevelContentSession.h"
namespace JetEngine::SceneFramework::Detail {
LevelContentSession::LevelContentSession(GameFramework::PlayPlanStorage storage,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry,GameFramework::PlayLimits limits):catalog_(catalog),registry_(registry),pool_(storage),limits_(limits){}
Core::RuntimeResult LevelContentSession::Configure(GameFramework::PlayTypeRegistry& types){for(std::uint32_t i=0;i<registry_.Count();++i){auto r=types.RegisterClass(*registry_.At(i).type);if(!r)return r;}return Core::RuntimeResult::Success();}
EngineRuntime::InitialLevelSet LevelContentSession::InitialLevels()const noexcept{EngineRuntime::InitialLevelSet set;set.count=world_.count;for(std::uint32_t i=0;i<world_.count;++i){set.levels[i].key=world_.levels[i].key;set.levels[i].asset=world_.levels[i].asset;set.levels[i].required=world_.levels[i].initial;}return set;}
void LevelContentSession::ReleaseDemands()noexcept{if(rootDemand_.IsValid()){(void)access_.Release(rootDemand_);rootDemand_={};}for(auto& demand:demands_)if(demand.IsValid()){(void)access_.Release(demand);demand={};}}
void LevelContentSession::ReleaseStartup()noexcept{for(auto& plan:plans_)plan.reset();ReleaseDemands();}
EngineRuntime::GameCleanupResult LevelContentSession::CloseChecked(){ReleaseStartup();return {};}
Core::RuntimeResult LevelContentSession::PrepareStartup(Asset::AssetId id,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(failed_)return error_;if(complete_){status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    auto work=[&]()->Core::RuntimeResult{
        if(!id.IsValid()||!access.IsValid())return DocumentError("Startup World/catalog Asset access");if(worldId_.IsValid()&&worldId_!=id)return DocumentError("Startup World attempt mismatch");worldId_=id;access_=access;status.actual=EngineRuntime::LevelActualState::Loading;
        if(!rootReady_){if(!rootDemand_.IsValid()){auto r=access.Request(id,rootDemand_);if(!r)return r;}Asset::AssetRequestStatus polled;auto r=access.Poll(rootDemand_,polled);if(!r)return r;if(polled.state==Asset::AssetRequestState::Pending)return Core::RuntimeResult::Success();if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Startup World bytes unavailable"):polled.result;
            r=DecodeCookedWorld(*polled.payload,catalog_,world_);if(!r)return r;for(std::uint32_t i=0;i<world_.count;++i)if(world_.levels[i].initial){if(required_==4)return DocumentError("Required plans >4",Core::RuntimeResultCode::CapacityExceeded);slots_[required_++]=i;}rootReady_=true;(void)access.Release(rootDemand_);rootDemand_={};}
        bool pending=false;std::uint32_t total=0;
        for(std::uint32_t i=0;i<required_;++i){if(plans_[i]){total+=plans_[i]->ObjectCount();continue;}if(!demands_[i].IsValid()){auto r=access.Request(world_.levels[slots_[i]].asset,demands_[i]);if(!r)return r;}Asset::AssetRequestStatus polled;auto r=access.Poll(demands_[i],polled);if(!r)return r;if(polled.state==Asset::AssetRequestState::Pending){pending=true;continue;}if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Required Level bytes unavailable"):polled.result;
            auto plan=std::make_unique<PreparedLevel>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;total+=plan->ObjectCount();plans_[i]=std::move(plan);(void)access.Release(demands_[i]);demands_[i]={};}
        if(total>limits_.maxObjects||total>limits_.maxPendingPreparations)return DocumentError("Initial aggregate object admission",Core::RuntimeResultCode::CapacityExceeded);if(pending)return Core::RuntimeResult::Success();
        std::size_t nativeBytes=0;for(std::uint32_t i=0;i<required_;++i){auto r=plans_[i]->ValidateAdmission(limits_,nativeBytes);if(!r)return r;if(world_.viewpoint.present&&world_.viewpoint.slot==slots_[i]){r=plans_[i]->ValidateViewpoint(world_.viewpoint.object);if(!r)return r;}}
        complete_=true;status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();
    };
    Core::RuntimeResult result=Core::RuntimeResult::Success();try{result=work();}catch(const std::bad_alloc&){result=DocumentError("Plan allocation",Core::RuntimeResultCode::CapacityExceeded);}catch(...){result=DocumentError("Startup decode exception");}
    if(!result){error_=result;failed_=true;ReleaseStartup();}return result;
}
Core::RuntimeResult LevelContentSession::Populate(std::uint32_t slot,GameFramework::PlayLevel level,GameFramework::PlayViewpoint& viewpoint){
    if(!complete_||failed_)return DocumentError("Startup plan not ready",Core::RuntimeResultCode::InvalidTransition);
    for(std::uint32_t i=0;i<required_;++i)if(slots_[i]==slot){GameFramework::PlayObjectRef selected;const bool camera=world_.viewpoint.present&&world_.viewpoint.slot==slot;auto r=plans_[i]->Populate(level,camera?world_.viewpoint.object:Asset::AssetId{},selected);if(!r)return r;if(camera){if(!selected.IsValid())return DocumentError("Startup viewpoint local UUID missing");viewpoint={selected,world_.viewpoint.verticalFovRadians,world_.viewpoint.nearPlane,world_.viewpoint.farPlane};}return Core::RuntimeResult::Success();}return DocumentError("Unknown initial slot");
}
}
