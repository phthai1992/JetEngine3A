#include "LevelContentSession.h"
namespace JetEngine::SceneFramework::Detail {
LevelContentSession::LevelContentSession(GameFramework::PlayPlanStorage storage,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry,GameFramework::PlayLimits limits):catalog_(catalog),registry_(registry),pool_(storage),limits_(limits){}
Core::RuntimeResult LevelContentSession::Configure(GameFramework::PlayTypeRegistry& types){for(std::uint32_t i=0;i<registry_.Count();++i){auto r=types.RegisterClass(*registry_.At(i).type);if(!r)return r;}return Core::RuntimeResult::Success();}
Core::RuntimeResult LevelContentSession::PrepareWorld(const GameFramework::PlayContentAttempt& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(request.operation!=startupAttempt_){
        for(const auto& a:attempts_)if(a.id.IsValid())return DocumentError("World preflight still owns Level attempts",Core::RuntimeResultCode::InvalidTransition);
        ReleaseStartup();world_={};worldId_={};access_={};rootReady_=failed_=complete_=startupReleased_=false;error_=Core::RuntimeResult::Success();startupAttempt_=request.operation;
    }
    return PrepareStartup(request.world,access,status);
}
EngineRuntime::GameCleanupResult LevelContentSession::FinishWorld(EngineRuntime::ContentOperationId id,bool committed){
    if(id!=startupAttempt_)return {};
    if(committed){committedWorld_=world_;committedWorldId_=worldId_;}
    ReleaseStartup();startupAttempt_={};
    if(!committed){world_=committedWorld_;worldId_=committedWorldId_;complete_=worldId_.IsValid();failed_=false;error_=Core::RuntimeResult::Success();}
    return {};
}
Core::RuntimeResult LevelContentSession::HoldLevel(std::uint32_t slot,Asset::AssetAccess access){
    if(slot>=world_.count||!access.IsOpen())return DocumentError("Resident Level scope",Core::RuntimeResultCode::InvalidArgument);
    const PreparedLevel* plan=nullptr;for(unsigned i=0;i<4;++i)if(plans_[i]&&slots_[i]==slot){plan=plans_[i].get();break;}
    if(!plan)return DocumentError("Resident Level plan missing",Core::RuntimeResultCode::InvalidTransition);
    ReleaseResident(slot);auto& owner=resident_[slot];owner.access=access;auto r=access.Request(world_.levels[slot].asset,owner.demands[0]);
    const auto& doc=plan->Document();for(unsigned i=0;r&&i<doc.dependencyCount;++i)r=access.Request(doc.dependencies[i],owner.demands[i+1]);if(!r)ReleaseResident(slot);return r;
}
void LevelContentSession::ReleaseResident(std::uint32_t slot)noexcept{if(slot>=16)return;auto& owner=resident_[slot];for(auto& demand:owner.demands)if(demand.IsValid()){(void)owner.access.Release(demand);demand={};}owner={};}
EngineRuntime::InitialLevelSet LevelContentSession::InitialLevels()const noexcept{EngineRuntime::InitialLevelSet set;set.count=world_.count;for(std::uint32_t i=0;i<world_.count;++i){set.levels[i].key=world_.levels[i].key;set.levels[i].asset=world_.levels[i].asset;set.levels[i].required=world_.levels[i].initial;}return set;}
void LevelContentSession::ReleaseDemands()noexcept{if(rootDemand_.IsValid()){(void)access_.Release(rootDemand_);rootDemand_={};}for(auto& demand:demands_)if(demand.IsValid()){(void)access_.Release(demand);demand={};}}
void LevelContentSession::ReleaseStartup()noexcept{if(startupReleased_)return;for(auto& plan:plans_)plan.reset();ReleaseDemands();required_=0;startupReleased_=true;}
EngineRuntime::GameCleanupResult LevelContentSession::CloseChecked(){ReleaseStartup();for(auto& attempt:attempts_)if(attempt.id.IsValid()){auto r=ReleaseLevel(attempt.id);if(!r.releaseReady)return r;}for(unsigned i=0;i<16;++i)ReleaseResident(i);return {};}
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
    for(std::uint32_t i=0;i<plans_.size();++i)if(plans_[i]&&slots_[i]==slot){GameFramework::PlayObjectRef selected;const bool camera=!startupReleased_&&world_.viewpoint.present&&world_.viewpoint.slot==slot;auto r=plans_[i]->Populate(level,camera?world_.viewpoint.object:Asset::AssetId{},selected);if(!r)return r;if(camera){if(!selected.IsValid())return DocumentError("Startup viewpoint local UUID missing");viewpoint={selected,world_.viewpoint.verticalFovRadians,world_.viewpoint.nearPlane,world_.viewpoint.farPlane};}return Core::RuntimeResult::Success();}return DocumentError("Unknown prepared slot");
}
namespace {
bool SameAttempt(EngineRuntime::ContentOperationId a,EngineRuntime::ContentOperationId b){return a.domain==b.domain&&a.world==b.world&&a.attempt==b.attempt&&a.slot==b.slot&&a.generation==b.generation;}
}
Core::RuntimeResult LevelContentSession::PrepareLevel(const GameFramework::PlayContentAttempt& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    auto id=request.operation;
    if(!startupReleased_||!complete_||!id.IsValid()||!id.world||!id.slot||id.slot>=world_.count||request.world!=worldId_||request.level!=world_.levels[id.slot].asset||!access.IsValid())return DocumentError("Declared Level asset/attempt mismatch",Core::RuntimeResultCode::InvalidArgument);
    std::uint32_t index=4;for(std::uint32_t i=0;i<4;++i)if(SameAttempt(attempts_[i].id,id)){index=i;break;}
    if(index==4){for(std::uint32_t i=0;i<4;++i)if(!attempts_[i].id.IsValid()){index=i;break;}if(index==4)return DocumentError("Retained plan owner limit",Core::RuntimeResultCode::CapacityExceeded);
        attempts_[index].id=id;attempts_[index].access=access;slots_[index]=id.slot;}
    auto& attempt=attempts_[index];const auto old=attempt.access.Scope(),fresh=access.Scope();
    if(old.domain!=fresh.domain||old.index!=fresh.index||old.generation!=fresh.generation)return DocumentError("Attempt CPU scope mismatch",Core::RuntimeResultCode::InvalidArgument);
    attempt.access=access;status.operation=id;status.actual=EngineRuntime::LevelActualState::Loading;
    if(plans_[index]){status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    auto decode=[&]()->Core::RuntimeResult{
        if(!attempt.demand.IsValid()){auto r=access.Request(request.level,attempt.demand);if(!r)return r;}
        Asset::AssetRequestStatus polled;auto r=access.Poll(attempt.demand,polled);if(!r)return r;
        if(polled.state==Asset::AssetRequestState::Pending)return Core::RuntimeResult::Success();
        if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Level bytes unavailable"):polled.result;
        auto plan=std::make_unique<PreparedLevel>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;
        std::size_t bytes=0;r=plan->ValidateAdmission(limits_,bytes);if(!r)return r;
        for(unsigned i=0;i<plan->Document().dependencyCount;++i){r=access.Request(plan->Document().dependencies[i],attempt.dependencies[i]);if(!r)return r;}
        plans_[index]=std::move(plan);status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();
    };
    try{return decode();}catch(const std::bad_alloc&){return DocumentError("Level plan allocation",Core::RuntimeResultCode::CapacityExceeded);}catch(...){return DocumentError("Level plan decode exception");}
}
EngineRuntime::GameCleanupResult LevelContentSession::ReleaseLevel(EngineRuntime::ContentOperationId id){
    for(std::uint32_t i=0;i<4;++i)if(SameAttempt(attempts_[i].id,id)){
        auto& attempt=attempts_[i];for(auto& demand:attempt.dependencies)if(demand.IsValid()){auto r=attempt.access.Release(demand);if(!r)return {r,false};demand={};}if(attempt.demand.IsValid()){auto r=attempt.access.Release(attempt.demand);if(!r)return {r,false};}
        plans_[i].reset();attempt={};slots_[i]=UINT32_MAX;return {};
    }return {};
}
Core::RuntimeResult LevelContentSession::PopulationRequirements(std::uint32_t slot,std::uint32_t& count,std::size_t& bytes)const{
    for(unsigned i=0;i<4;++i)if(plans_[i]&&slots_[i]==slot){std::size_t required=0;auto r=plans_[i]->ValidateAdmission(limits_,required);if(!r)return r;count=plans_[i]->ObjectCount();bytes=required;return r;}
    return DocumentError("Prepared population missing",Core::RuntimeResultCode::NotFound);
}
}
