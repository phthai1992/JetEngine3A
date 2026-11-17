#include "LevelContentSession.h"
#include "DocumentValidation.h"
#include <cstring>
namespace JetEngine::SceneFramework::Detail {
namespace {
template<typename Preflight>
Core::RuntimeResult ReleaseMeshPreflight(Preflight& preflight,Asset::AssetAccess access)noexcept{
    Core::RuntimeResult first=Core::RuntimeResult::Success();
    for(std::uint32_t i=0;i<preflight.count;++i){
        if(preflight.demands[i].IsValid()){
            auto r=access.Release(preflight.demands[i]);
            if(!r&&first)first=r;
            if(r)preflight.demands[i]={};
        }
    }
    if(first){preflight.ids={};preflight.count=0;preflight.resolvedMask=0;}
    return first;
}
template<typename Preflight>
Core::RuntimeResult PumpMeshPreflight(Preflight& preflight,Asset::AssetAccess access,const Asset::ProjectContentDesc& catalog,PreparedLevel* const* plans,std::uint32_t planCount,bool& pending){
    if(preflight.count==0){
        for(std::uint32_t p=0;p<planCount;++p){
            if(!plans[p])continue;
            for(std::uint32_t k=0;k<plans[p]->SectionedMeshCount();++k){
                const auto id=plans[p]->SectionedMeshAt(k);
                bool dup=false;
                for(std::uint32_t j=0;j<preflight.count;++j)if(preflight.ids[j]==id){dup=true;break;}
                if(dup)continue;
                if(preflight.count>=preflight.ids.size())return DocumentError("Sectioned mesh preflight limit",Core::RuntimeResultCode::CapacityExceeded);
                preflight.ids[preflight.count++]=id;
            }
        }
    }
    for(std::uint32_t i=0;i<preflight.count;++i){
        if((preflight.resolvedMask&(1ull<<i))!=0ull)continue;
        if(!preflight.demands[i].IsValid()){auto r=access.Request(preflight.ids[i],preflight.demands[i]);if(!r)return r;}
        Asset::AssetRequestStatus polled;auto r=access.Poll(preflight.demands[i],polled);if(!r)return r;
        if(polled.state==Asset::AssetRequestState::Pending){pending=true;continue;}
        if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Sectioned mesh bytes unavailable"):polled.result;
        Asset::MeshSectionsView sections{};r=Asset::DecodeMeshSections(*polled.payload,sections);if(!r)return r;
        for(std::uint32_t p=0;p<planCount;++p){
            if(!plans[p])continue;
            r=plans[p]->ResolveSectionedMesh(preflight.ids[i],sections,catalog);if(!r)return r;
        }
        preflight.resolvedMask|=(1ull<<i);
    }
    return Core::RuntimeResult::Success();
}
}
LevelContentSession::LevelContentSession(GameFramework::PlayPlanStorage storage,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry,GameFramework::PlayLimits limits):catalog_(catalog),registry_(registry),pool_(storage),limits_(limits){}
Core::RuntimeResult LevelContentSession::Configure(GameFramework::PlayTypeRegistry& types){for(std::uint32_t i=0;i<registry_.Count();++i){auto r=types.RegisterClass(*registry_.At(i).type);if(!r)return r;}for(unsigned i=0;i<registry_.ComponentCount();++i){auto r=types.RegisterComponentClass(*registry_.ComponentAt(i).type);if(!r)return r;}return Core::RuntimeResult::Success();}
Core::RuntimeResult LevelContentSession::PrepareOpening(const EngineRuntime::ContentOpeningRequest& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(!request.IsValid())return DocumentError("Invalid tagged opening root",Core::RuntimeResultCode::InvalidArgument);
    GameFramework::PlayContentAttempt attempt;attempt.rootKind=request.rootKind;attempt.world=request.world;attempt.level=request.level;attempt.operation=request.operation;return PrepareWorld(attempt,access,status);
}
Core::RuntimeResult LevelContentSession::PrepareWorld(const GameFramework::PlayContentAttempt& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(request.operation!=startupAttempt_){
        for(const auto& a:attempts_)if(a.id.IsValid())return DocumentError("World preflight still owns Level attempts",Core::RuntimeResultCode::InvalidTransition);
        ReleaseStartup();world_={};worldId_={};access_={};rootReady_=failed_=complete_=startupReleased_=false;error_=Core::RuntimeResult::Success();startupAttempt_=request.operation;rootKind_=request.rootKind;
    }
    return PrepareStartup(rootKind_==EngineRuntime::ContentRootKind::LevelDocument?request.level:request.world,access,status);
}
EngineRuntime::GameCleanupResult LevelContentSession::FinishWorld(EngineRuntime::ContentOperationId id,bool committed){
    if(id!=startupAttempt_)return {};
    if(committed){committedWorld_=world_;committedWorldId_=worldId_;committedRootKind_=rootKind_;latest_={};}
    ReleaseStartup();startupAttempt_={};
    if(!committed){world_=committedWorld_;worldId_=committedWorldId_;rootKind_=committedRootKind_;complete_=worldId_.IsValid();failed_=false;error_=Core::RuntimeResult::Success();}
    return {};
}
Core::RuntimeResult LevelContentSession::HoldLevel(std::uint32_t slot,Asset::AssetAccess access){
    if(slot>=16||!access.IsOpen())return DocumentError("Resident Level scope",Core::RuntimeResultCode::InvalidArgument);
    const PreparedLevel* plan=nullptr;Asset::AssetId asset;for(unsigned i=0;i<4;++i)if(plans_[i]&&slots_[i]==slot){plan=plans_[i].get();asset=attempts_[i].id.IsValid()?attempts_[i].asset:slot<world_.count?world_.levels[slot].asset:Asset::AssetId{};break;}
    if(!plan)return DocumentError("Resident Level plan missing",Core::RuntimeResultCode::InvalidTransition);
    ReleaseResident(slot);auto& owner=resident_[slot];owner.access=access;auto r=access.Request(asset,owner.demands[0]);
    const auto& doc=plan->Document();for(unsigned i=0;r&&i<doc.dependencyCount;++i)r=access.Request(doc.dependencies[i],owner.demands[i+1]);if(!r)ReleaseResident(slot);return r;
}
void LevelContentSession::ReleaseResident(std::uint32_t slot)noexcept{if(slot>=16)return;auto& owner=resident_[slot];for(auto& demand:owner.demands)if(demand.IsValid()){(void)owner.access.Release(demand);demand={};}owner={};}
EngineRuntime::InitialLevelSet LevelContentSession::InitialLevels()const noexcept{EngineRuntime::InitialLevelSet set;set.count=world_.count;for(std::uint32_t i=0;i<world_.count;++i){set.levels[i].key=world_.levels[i].key;set.levels[i].asset=world_.levels[i].asset;set.levels[i].required=world_.levels[i].initial;}return set;}
void LevelContentSession::ReleaseDemands()noexcept{(void)ReleaseMeshPreflight(startupMeshes_,access_);if(rootDemand_.IsValid()){(void)access_.Release(rootDemand_);rootDemand_={};}for(auto& demand:demands_)if(demand.IsValid()){(void)access_.Release(demand);demand={};}}
void LevelContentSession::ReleaseStartup()noexcept{if(startupReleased_)return;for(auto& plan:plans_)plan.reset();ReleaseDemands();required_=0;startupReleased_=true;}
EngineRuntime::GameCleanupResult LevelContentSession::CloseChecked(){ReleaseStartup();for(auto& attempt:attempts_)if(attempt.id.IsValid()){auto r=ReleaseLevel(attempt.id);if(!r.releaseReady)return r;}for(unsigned i=0;i<16;++i)ReleaseResident(i);return {};}
Core::RuntimeResult LevelContentSession::PrepareStartup(Asset::AssetId id,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(failed_)return error_;if(complete_){status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    auto work=[&]()->Core::RuntimeResult{
        if(!id.IsValid()||!access.IsValid())return DocumentError("Startup World/catalog Asset access");if(worldId_.IsValid()&&worldId_!=id)return DocumentError("Startup World attempt mismatch");worldId_=id;access_=access;status.actual=EngineRuntime::LevelActualState::Loading;
        if(!rootReady_){if(!rootDemand_.IsValid()){auto r=access.Request(id,rootDemand_);if(!r)return r;}Asset::AssetRequestStatus polled;auto r=access.Poll(rootDemand_,polled);if(!r)return r;if(polled.state==Asset::AssetRequestState::Pending)return Core::RuntimeResult::Success();if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Startup World bytes unavailable"):polled.result;
            if(rootKind_==EngineRuntime::ContentRootKind::WorldDocument){r=DecodeCookedWorld(*polled.payload,catalog_,world_);if(!r)return r;}
            else{
                LevelDocument main;r=DecodeCookedLevel(*polled.payload,catalog_,main);if(!r)return r;
                // Runtime-only opening descriptor, never an authored/cooked World identity.
                world_={};world_.name=main.name;world_.nameBytes=main.nameBytes;world_.count=1+main.initialStreamingCount;world_.levels[0].asset=id;world_.levels[0].initial=true;std::strcpy(world_.levels[0].key.data(),"persistent");
                for(unsigned i=0;i<main.initialStreamingCount;++i){auto& entry=world_.levels[i+1];entry.asset=main.initialStreamingLevels[i];entry.initial=true;const auto key="initial_"+std::to_string(i+1);std::memcpy(entry.key.data(),key.data(),key.size());}
                world_.viewpoint.present=main.viewpoint.present;world_.viewpoint.slot=0;world_.viewpoint.object=main.viewpoint.object;world_.viewpoint.verticalFovRadians=main.viewpoint.verticalFovRadians;world_.viewpoint.nearPlane=main.viewpoint.nearPlane;world_.viewpoint.farPlane=main.viewpoint.farPlane;
                auto plan=std::make_unique<PreparedLevel>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;plans_[0]=std::move(plan);
            }
            for(std::uint32_t i=0;i<world_.count;++i)if(world_.levels[i].initial){if(required_==4)return DocumentError("Required plans >4",Core::RuntimeResultCode::CapacityExceeded);slots_[required_++]=i;}rootReady_=true;(void)access.Release(rootDemand_);rootDemand_={};}
        bool pending=false;std::uint32_t total=0;
        for(std::uint32_t i=0;i<required_;++i){if(plans_[i]){total+=plans_[i]->ObjectCount();continue;}if(!demands_[i].IsValid()){auto r=access.Request(world_.levels[slots_[i]].asset,demands_[i]);if(!r)return r;}Asset::AssetRequestStatus polled;auto r=access.Poll(demands_[i],polled);if(!r)return r;if(polled.state==Asset::AssetRequestState::Pending){pending=true;continue;}if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Required Level bytes unavailable"):polled.result;
            auto plan=std::make_unique<PreparedLevel>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;total+=plan->ObjectCount();plans_[i]=std::move(plan);(void)access.Release(demands_[i]);demands_[i]={};}
        if(total>limits_.maxObjects||total>limits_.maxPendingPreparations)return DocumentError("Initial aggregate object admission",Core::RuntimeResultCode::CapacityExceeded);if(pending)return Core::RuntimeResult::Success();
        PreparedLevel* activePlans[4]{};for(std::uint32_t i=0;i<required_;++i)activePlans[i]=plans_[i].get();
        bool meshesPending=false;auto mr=PumpMeshPreflight(startupMeshes_,access_,catalog_,activePlans,required_,meshesPending);if(!mr)return mr;if(meshesPending)return Core::RuntimeResult::Success();
        std::size_t nativeBytes=0;std::uint32_t components=0;for(std::uint32_t i=0;i<required_;++i){auto r=plans_[i]->VerifySectionedMeshesResolved();if(!r)return r;auto req=plans_[i]->Requirements();if(req.owners>limits_.maxComponents-components||req.components>limits_.maxComponents-components-req.owners)return DocumentError("Initial aggregate component admission",Core::RuntimeResultCode::CapacityExceeded);components+=req.owners+req.components;r=plans_[i]->ValidateAdmission(limits_,nativeBytes);if(!r)return r;if(rootKind_==EngineRuntime::ContentRootKind::WorldDocument&&world_.viewpoint.present&&world_.viewpoint.slot==slots_[i]){r=plans_[i]->ValidateViewpoint(world_.viewpoint.object);if(!r)return r;}}
        complete_=true;status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();
    };
    Core::RuntimeResult result=Core::RuntimeResult::Success();try{result=work();}catch(const std::bad_alloc&){result=DocumentError("Plan allocation",Core::RuntimeResultCode::CapacityExceeded);}catch(...){result=DocumentError("Startup decode exception");}
    if(!result){error_=result;failed_=true;ReleaseStartup();}return result;
}
Core::RuntimeResult LevelContentSession::Populate(std::uint32_t slot,GameFramework::PlayLevel level,GameFramework::PlayViewpoint& viewpoint){
    GameFramework::StartupViewSelection selection;auto r=PopulateWithViewSelection(slot,level,selection);if(r)viewpoint=selection.viewpoint;return r;
}
Core::RuntimeResult LevelContentSession::PopulateWithViewSelection(std::uint32_t slot,GameFramework::PlayLevel level,GameFramework::StartupViewSelection& selection){
    if(!complete_||failed_)return DocumentError("Startup plan not ready",Core::RuntimeResultCode::InvalidTransition);
    for(std::uint32_t i=0;i<plans_.size();++i)if(plans_[i]&&slots_[i]==slot){GameFramework::PlayObjectRef selected;const bool camera=!startupReleased_&&world_.viewpoint.present&&world_.viewpoint.slot==slot;auto r=plans_[i]->Populate(level,camera?world_.viewpoint.object:Asset::AssetId{},selected);if(!r)return r;if(camera){if(!selected.IsValid())return DocumentError("Startup viewpoint local UUID missing");selection.viewpoint={selected,world_.viewpoint.verticalFovRadians,world_.viewpoint.nearPlane,world_.viewpoint.farPlane};const auto key=rootKind_==EngineRuntime::ContentRootKind::LevelDocument?plans_[i]->Document().viewpoint.component:std::string_view{};if(!key.empty()&&!GameFramework::ComponentKey::TryCopy(key,selection.component))return DocumentError("Startup component key");selection.kind=key.empty()?GameFramework::StartupViewKind::LegacyOwner:GameFramework::StartupViewKind::ComponentKey;}return Core::RuntimeResult::Success();}return DocumentError("Unknown prepared slot");
}
Core::RuntimeResult LevelContentSession::ComposeObject(GameFramework::PlayLevel level,GameFramework::PlayObjectRef owner,GameFramework::ComponentBuilder& builder){for(auto& plan:plans_)if(plan){auto r=plan->ComposeObject(level,owner,builder);if(!r)return r;}return Core::RuntimeResult::Success();}
Core::RuntimeResult LevelContentSession::CompositionRequirements(std::uint32_t slot,GameFramework::CompositionRequirements& out)const{for(unsigned i=0;i<4;++i)if(plans_[i]&&slots_[i]==slot){out=plans_[i]->Requirements();return Core::RuntimeResult::Success();}return DocumentError("Prepared composition missing",Core::RuntimeResultCode::NotFound);}
namespace {
bool SameAttempt(EngineRuntime::ContentOperationId a,EngineRuntime::ContentOperationId b){return a.domain==b.domain&&a.world==b.world&&a.attempt==b.attempt&&a.slot==b.slot&&a.generation==b.generation;}
}
Core::RuntimeResult LevelContentSession::PrepareLevel(const GameFramework::PlayContentAttempt& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    auto id=request.operation;
    if(!startupReleased_||!complete_||!id.IsValid()||!id.world||!id.slot||id.slot>=16||request.rootKind!=rootKind_||!request.level.IsValid()||!access.IsOpen())return DocumentError("Level asset/attempt mismatch",Core::RuntimeResultCode::InvalidArgument);
    if(rootKind_==EngineRuntime::ContentRootKind::WorldDocument){if(request.world!=worldId_||id.slot>=world_.count||request.level!=world_.levels[id.slot].asset)return DocumentError("Declared Level asset/attempt mismatch",Core::RuntimeResultCode::InvalidArgument);}
    else{if(request.world.IsValid())return DocumentError("Level root has no World asset",Core::RuntimeResultCode::InvalidArgument);bool included=false;for(const auto& file:catalog_.Files())if(file.payload.id==request.level&&file.payload.kind==Asset::AssetKind::LevelDocument)included=true;if(!included)return DocumentError("Included Level required",Core::RuntimeResultCode::NotFound);}
    const auto previous=latest_[id.slot];if(previous.IsValid()&&previous.domain==id.domain&&previous.world==id.world&&(id.generation<previous.generation||(id.generation==previous.generation&&id!=previous)))return DocumentError("Stale slot attempt",Core::RuntimeResultCode::Cancelled);
    std::uint32_t index=4;for(std::uint32_t i=0;i<4;++i)if(SameAttempt(attempts_[i].id,id)){index=i;break;}
    if(index==4){if(previous==id)return DocumentError("Released attempt cannot restart",Core::RuntimeResultCode::Cancelled);for(const auto& attempt:attempts_)if(attempt.id.IsValid()&&attempt.id.domain==id.domain&&attempt.id.world==id.world&&attempt.id.slot==id.slot)return DocumentError("Slot attempt still retained",Core::RuntimeResultCode::InvalidTransition);
        for(std::uint32_t i=0;i<4;++i)if(!attempts_[i].id.IsValid()){index=i;break;}if(index==4)return DocumentError("Retained plan owner limit",Core::RuntimeResultCode::CapacityExceeded);
        attempts_[index].id=id;attempts_[index].asset=request.level;attempts_[index].access=access;slots_[index]=id.slot;latest_[id.slot]=id;}
    if(attempts_[index].asset!=request.level)return DocumentError("Attempt asset mismatch",Core::RuntimeResultCode::InvalidArgument);
    auto& attempt=attempts_[index];const auto old=attempt.access.Scope(),fresh=access.Scope();
    if(old.domain!=fresh.domain||old.index!=fresh.index||old.generation!=fresh.generation)return DocumentError("Attempt CPU scope mismatch",Core::RuntimeResultCode::InvalidArgument);
    attempt.access=access;status.operation=id;status.actual=EngineRuntime::LevelActualState::Loading;
    if(plans_[index]){status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    auto decode=[&]()->Core::RuntimeResult{
        if(!attempt.pendingPlan){
            if(!attempt.demand.IsValid()){auto r=access.Request(request.level,attempt.demand);if(!r)return r;}
            Asset::AssetRequestStatus polled;auto r=access.Poll(attempt.demand,polled);if(!r)return r;
            if(polled.state==Asset::AssetRequestState::Pending)return Core::RuntimeResult::Success();
            if(polled.state!=Asset::AssetRequestState::Ready)return polled.result?DocumentError("Level bytes unavailable"):polled.result;
            auto plan=std::make_unique<PreparedLevel>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;
            std::size_t bytes=0;r=plan->ValidateAdmission(limits_,bytes);if(!r)return r;
            attempt.pendingPlan=std::move(plan);
        }
        PreparedLevel* pendingPtr=attempt.pendingPlan.get();bool meshesPending=false;
        auto r=PumpMeshPreflight(attempt.meshes,access,catalog_,&pendingPtr,1,meshesPending);if(!r)return r;
        if(meshesPending)return Core::RuntimeResult::Success();
        r=attempt.pendingPlan->VerifySectionedMeshesResolved();if(!r)return r;
        std::size_t bytes=0;r=attempt.pendingPlan->ValidateAdmission(limits_,bytes);if(!r)return r;
        for(unsigned i=0;i<attempt.pendingPlan->Document().dependencyCount;++i){
            r=access.Request(attempt.pendingPlan->Document().dependencies[i],attempt.dependencies[i]);
            if(!r){for(unsigned k=0;k<i;++k)if(attempt.dependencies[k].IsValid()){(void)access.Release(attempt.dependencies[k]);attempt.dependencies[k]={};}return r;}
        }
        (void)ReleaseMeshPreflight(attempt.meshes,access);
        plans_[index]=std::move(attempt.pendingPlan);status.actual=EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();
    };
    Core::RuntimeResult result=Core::RuntimeResult::Success();
    try{result=decode();}catch(const std::bad_alloc&){result=DocumentError("Level plan allocation",Core::RuntimeResultCode::CapacityExceeded);}catch(...){result=DocumentError("Level plan decode exception");}
    if(!result){attempt.pendingPlan.reset();(void)ReleaseMeshPreflight(attempt.meshes,access);}
    return result;
}
EngineRuntime::GameCleanupResult LevelContentSession::ReleaseLevel(EngineRuntime::ContentOperationId id){
    for(std::uint32_t i=0;i<4;++i)if(SameAttempt(attempts_[i].id,id)){
        auto& attempt=attempts_[i];attempt.pendingPlan.reset();
        auto mr=ReleaseMeshPreflight(attempt.meshes,attempt.access);if(!mr)return {mr,false};
        for(auto& demand:attempt.dependencies)if(demand.IsValid()){auto r=attempt.access.Release(demand);if(!r)return {r,false};demand={};}if(attempt.demand.IsValid()){auto r=attempt.access.Release(attempt.demand);if(!r)return {r,false};}
        plans_[i].reset();attempt={};slots_[i]=UINT32_MAX;return {};
    }return {};
}
Core::RuntimeResult LevelContentSession::PopulationRequirements(std::uint32_t slot,std::uint32_t& count,std::size_t& bytes)const{
    for(unsigned i=0;i<4;++i)if(plans_[i]&&slots_[i]==slot){auto r=plans_[i]->Requirements();count=r.owners;bytes=r.ownerBytes;return Core::RuntimeResult::Success();}
    return DocumentError("Prepared population missing",Core::RuntimeResultCode::NotFound);
}
}
