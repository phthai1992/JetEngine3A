#include "PlayVisuals.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "PlaySessionAdapter.h"
#include <cstdio>

namespace JetEngine::GameFramework::Detail {
Core::RuntimeResult PlayWorldState::CheckVisual(PlayVisual visual)const{
    if(EmptyVisual(visual))return Core::RuntimeResult::Success();
    if(!visual.mesh.IsValid()||!visual.material.IsValid()||!content_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Visual.Selection");
    bool mesh=false,material=false;
    for(const auto& file:content_->Files()){
        if(file.payload.id==visual.mesh&&file.payload.kind==Asset::AssetKind::Mesh)mesh=true;
        if(file.payload.id==visual.material&&file.payload.kind==Asset::AssetKind::Material)material=true;
    }
    return mesh&&material?Core::RuntimeResult::Success():PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Visual.Selection");
}
Core::RuntimeResult PlayWorldState::ReserveTuple(PlayVisual visual,bool){
    if(EmptyVisual(visual))return Core::RuntimeResult::Success();std::array<PlayVisual,64> live{};unsigned count=0;
    auto collect=[&](PlayVisual value){if(EmptyVisual(value))return true;for(unsigned j=0;j<count;++j)if(SameVisual(live[j],value))return true;
        if(count==limits_.maxVisualTuples||count==live.size())return false;live[count++]=value;return true;};
    for(std::uint32_t i=0;i<orderCount_;++i)if(!collect(records_[order_[i]].visual))return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Tuples");
    for(std::uint32_t i=0;i<components_.orderCount_;++i){const auto& c=components_.records_[components_.order_[i]];
        if(c.object&&ObjectRuntime::ClassDescendsFrom(c.type,StaticMeshComponent::StaticClass())&&!collect(static_cast<StaticMeshComponent&>(*c.object).visual_))
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Tuples");}
    for(unsigned i=0;i<count;++i)if(SameVisual(live[i],visual))return Core::RuntimeResult::Success();return count<limits_.maxVisualTuples?Core::RuntimeResult::Success():PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Tuples");
}
Core::RuntimeResult PlayWorldState::ApplyMesh(ComponentRecord& c,const StaticMeshComponent& mesh,PlayVisual visual,bool ownerVisible,bool localVisible){
    Record lane;lane.entity=c.entity;lane.visual=mesh.visual_;lane.visible=records_[c.owner].visible&&mesh.visible_;
    return ApplyVisual(lane,visual,ownerVisible&&localVisible);
}
Core::RuntimeResult PlayWorldState::PrepareAdapter(ComponentRecord& c){
    if(ObjectRuntime::ClassDescendsFrom(c.type,StaticMeshComponent::StaticClass())){
        auto& mesh=static_cast<StaticMeshComponent&>(*c.object);auto result=CheckVisual(mesh.visual_);if(result)result=ReserveTuple(mesh.visual_,false);if(!result)return result;
        result=ApplyMesh(c,mesh,mesh.visual_,records_[c.owner].visible,mesh.visible_);
        if(result){mesh.status_={};mesh.status_.state=EmptyVisual(mesh.visual_)?PlayVisualState::None:PlayVisualState::NotRequested;}
        return result;
    }
    if(ObjectRuntime::ClassDescendsFrom(c.type,CameraComponent::StaticClass()))return CheckPerspective(static_cast<CameraComponent&>(*c.object).settings_);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadMesh(const StaticMeshComponent& mesh,PlayVisual& out)const{
    ComponentRecord* c=nullptr;auto result=CheckScene(mesh,Operation::OwnRead,c);if(result)out=mesh.visual_;return result;
}
Core::RuntimeResult PlayWorldState::SelectMesh(StaticMeshComponent& mesh,PlayVisual visual){
    ComponentRecord* c=nullptr;auto result=CheckScene(mesh,Operation::Mutate,c);if(!result)return result;
    result=CheckVisual(visual);if(!result)return result;if(SameVisual(mesh.visual_,visual))return Core::RuntimeResult::Success();
    result=ReserveTuple(visual,false);if(result)result=ApplyMesh(*c,mesh,visual,records_[c->owner].visible,mesh.visible_);
    if(!result){RememberComponent(mesh.Reference(),ComponentFailureStage::Visual,result);return result;}
    mesh.visual_=visual;mesh.status_={};mesh.status_.state=EmptyVisual(visual)?PlayVisualState::None:PlayVisualState::NotRequested;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::MeshVisibility(StaticMeshComponent& mesh,bool visible){
    ComponentRecord* c=nullptr;auto result=CheckScene(mesh,Operation::Mutate,c);if(!result)return result;
    if(mesh.visible_==visible)return Core::RuntimeResult::Success();
    result=ApplyMesh(*c,mesh,mesh.visual_,records_[c->owner].visible,visible);if(result)mesh.visible_=visible;return result;
}
Core::RuntimeResult PlayWorldState::ReadMeshStatus(const StaticMeshComponent& mesh,PlayVisualStatus& out){
    ComponentRecord* c=nullptr;auto result=CheckScene(mesh,Operation::OwnRead,c);if(!result)return result;
    if(EmptyVisual(mesh.visual_)){out={};return Core::RuntimeResult::Success();}
    if(c->phase==ComponentPhase::Ending||c->phase==ComponentPhase::Retiring){out=mesh.status_;return Core::RuntimeResult::Success();}
    PlayVisualStatus status;result=ObserveVisual(records_[c->owner],mesh.visual_,status);if(!result)return result;
    // The native payload owns its bounded last observation, never an Asset scope.
    const_cast<StaticMeshComponent&>(mesh).status_=status;out=status;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ObserveVisual(const Record& record,PlayVisual visual,PlayVisualStatus& status){
    if(!visualStatus_){status.state=PlayVisualState::Unavailable;return Core::RuntimeResult::Success();}
    EngineRuntime::GameVisualQuery query;query.sessionGeneration=session_;query.world=World::WorldId{key_.world};query.worldGeneration=key_.worldGeneration;
    query.sceneScope=streaming_?levelAssets_[record.level.index].Scope():assets_.Scope();query.mesh=visual.mesh;query.material=visual.material;
    EngineRuntime::GameVisualObservation observed;auto result=visualStatus_->Query(query,observed);if(!result)return result;
    if(observed.sessionGeneration!=query.sessionGeneration||observed.world!=query.world||observed.worldGeneration!=query.worldGeneration||
       observed.sceneScope.domain!=query.sceneScope.domain||observed.sceneScope.index!=query.sceneScope.index||observed.sceneScope.generation!=query.sceneScope.generation||
       (observed.state==EngineRuntime::GameVisualState::Ready&&(!observed.deviceEpoch||!observed.surfaceGeneration)))
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,"Play.Visual.Observation");
    switch(observed.state){
    case EngineRuntime::GameVisualState::NotRequested:status.state=PlayVisualState::NotRequested;break;
    case EngineRuntime::GameVisualState::Loading:status.state=PlayVisualState::Loading;break;
    case EngineRuntime::GameVisualState::Ready:status.state=PlayVisualState::Ready;break;
    case EngineRuntime::GameVisualState::Failed:status.state=PlayVisualState::Failed;break;
    case EngineRuntime::GameVisualState::Unavailable:status.state=PlayVisualState::Unavailable;break;
    default:return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,"Play.Visual.Observation");
    }
    status.code=observed.code;status.stage=observed.stage;status.frame=observed.frame;status.deviceEpoch=observed.deviceEpoch;status.surfaceGeneration=observed.surfaceGeneration;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ApplyVisual(Record& record,PlayVisual visual,bool visible){
    if(!record.entity.IsValid())return Core::RuntimeResult::Success();
    if(!native_->IsAlive(record.entity))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Visual.Entity");
    try{
        if(!visible||EmptyVisual(visual)){
            if(!native_->SetDrawable(record.entity,false))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Visual.Entity");
        }else{
            if(!native_->SetRenderContent(record.entity,{visual.mesh,visual.material}))return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Entity");
            if(!native_->SetDrawable(record.entity,true))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Visual.Entity");
        }
    }catch(...){
        // A failed insertion cannot change the old visible state. Hidden
        // entities must not retain a newly staged content record on rejection.
        if(!record.visible||EmptyVisual(record.visual))(void)native_->SetDrawable(record.entity,false);
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Entity");
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SelectVisual(PlayObject& object,PlayVisual visual){
    Record* record=nullptr;auto result=MutableActor(object,record);if(!result)return result;
    result=CheckVisual(visual);if(!result)return result;
    if(SameVisual(record->visual,visual))return Core::RuntimeResult::Success();
    result=ReserveTuple(visual,false);if(!result)return result;
    result=ApplyVisual(*record,visual,record->visible);if(!result)return result;
    (void)ReserveTuple(visual,true);record->visual=visual;record->visualStatus={};
    record->visualStatus.state=EmptyVisual(visual)?PlayVisualState::None:PlayVisualState::NotRequested;
    object.finalVisual_=record->visualStatus;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::AvailableVisuals(PlayVisualChoices& out)const{if(!content_)return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);PlayVisualChoices choices;for(const auto& f:content_->Files()){if(f.payload.kind==Asset::AssetKind::Mesh)choices.meshes[choices.meshCount++]=f.payload.id;if(f.payload.kind==Asset::AssetKind::Material)choices.materials[choices.materialCount++]=f.payload.id;}out=choices;return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayWorldState::StartupVisual(PlayVisual& out)const{
    if(!content_)return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound,"Play.StartupVisual");
    PlayVisual visual;
    for(const auto& file:content_->Files()){if(file.payload.kind==Asset::AssetKind::Mesh)visual.mesh=file.payload.id;if(file.payload.kind==Asset::AssetKind::Material)visual.material=file.payload.id;}
    auto result=CheckVisual(visual);if(!result||EmptyVisual(visual))return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,"Play.StartupVisual");
    out=visual;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadVisualStatus(const PlayObject& object,PlayVisualStatus& out){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code=arena_.CheckCode(ObjectKey(object),Operation::OwnRead);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code);
    if(object.record_>=limits_.maxObjects)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record=records_[object.record_];if(!record.occupied||record.object!=&object||record.id!=object.Id())return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto* slot=arena_.OwnedSlot(key_);
    if(EmptyVisual(record.visual)){out={};return Core::RuntimeResult::Success();}
    if(slot->stage==Stage::Stop||slot->stage==Stage::Release){out=record.visualStatus;return Core::RuntimeResult::Success();}
    PlayVisualStatus status;
    auto observed=ObserveVisual(record,record.visual,status);if(!observed)return observed;
    if(diagnostics_&&(record.visualStatus.state!=status.state||record.visualStatus.deviceEpoch!=status.deviceEpoch||record.visualStatus.surfaceGeneration!=status.surfaceGeneration)){
        std::array<char,33> mesh{},material{};const char hex[]="0123456789abcdef";
        for(std::size_t i=0;i<16;++i){mesh[i*2]=hex[record.visual.mesh.bytes[i]>>4];mesh[i*2+1]=hex[record.visual.mesh.bytes[i]&15];material[i*2]=hex[record.visual.material.bytes[i]>>4];material[i*2+1]=hex[record.visual.material.bytes[i]&15];}
        const char* states[]={"None","NotRequested","Loading","Ready","Failed","Unavailable"};
        std::array<char,512> message{};
        (void)std::snprintf(message.data(),message.size(),"obj=%llu:%u:%u;session=%llu;world=%llu:%llu;mesh=%s;material=%s;state=%s;code=%u;stage=%u;frame=%llu;device=%llu;surface=%llu",
            static_cast<unsigned long long>(record.id.domain),record.id.index,record.id.generation,static_cast<unsigned long long>(session_),
            static_cast<unsigned long long>(key_.world),static_cast<unsigned long long>(key_.worldGeneration),mesh.data(),material.data(),states[static_cast<unsigned>(status.state)],
            static_cast<unsigned>(status.code),status.stage,static_cast<unsigned long long>(status.frame),static_cast<unsigned long long>(status.deviceEpoch),static_cast<unsigned long long>(status.surfaceGeneration));
        diagnostics_->Record("Play.Visual",message.data());
    }
    record.visualStatus=status;record.object->finalVisual_=status;out=status;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SelectViewpoint(PlayViewpoint value){
    if(!SameScope(value.object))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Viewpoint");
    auto* record=Locate(value.object);
    if(!record||record->phase==RecordPhase::Ending||record->phase==RecordPhase::Retiring)return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound,"Play.Viewpoint");
    auto projection=Math::Mat4::identity(),view=Math::Mat4::identity();
    auto result=RenderCore::TryMakePerspective(value.verticalFovRadians,1,value.nearPlane,value.farPlane,projection);if(!result)return result;
    result=RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(record->transform),view);if(!result)return result;
    viewpoint_=value;camera_={};return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SelectCamera(PlayComponentRef ref){
    if(!SameScope(ref.Owner()))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Camera.Selection");
    auto* c=LocateComponent(ref);auto* owner=Locate(ref.Owner());
    if(!c||!owner||!c->object||!ObjectRuntime::ClassDescendsFrom(c->type,CameraComponent::StaticClass()))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Camera.Selection");
    if(c->phase!=ComponentPhase::Ready||owner->phase!=RecordPhase::Ready||!native_->IsLevelPublished(owner->level))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Camera.Selection");
    auto& camera=static_cast<CameraComponent&>(*c->object);auto result=CheckPerspective(camera.settings_);if(!result)return result;
    auto world=Math::Mat4::identity(),view=Math::Mat4::identity();result=ReadSceneWorld(camera,world);if(result)result=RenderCore::TryMakeViewFromWorld(world,view);if(!result)return result;
    camera_=ref;viewpoint_={};return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::StageStartupCamera(PlayComponentRef ref){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!streaming_||ready_||candidate_.IsValid()||!adapter_||!SameScope(ref.Owner()))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Camera.Startup");
    auto* c=LocateComponent(ref);auto* owner=Locate(ref.Owner());bool main=false;
    if(owner)for(const auto& info:adapter_->levelInfo_)if(info.levelAsset==adapter_->activeOpening_.level&&NativeLevel(info.instance)==owner->level)main=true;
    if(!main||!c||!c->object||c->phase!=ComponentPhase::Ready||owner->phase!=RecordPhase::Ready||!native_->IsLevelOpen(owner->level)||
       !ObjectRuntime::ClassDescendsFrom(c->type,CameraComponent::StaticClass()))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Camera.Startup");
    const auto& camera=static_cast<const CameraComponent&>(*c->object);auto result=CheckPerspective(camera.settings_);if(!result)return result;
    auto world=Math::Mat4::identity(),view=Math::Mat4::identity();
    if(!native_->GetWorldMatrix(c->entity,world))return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled,"Play.Camera.Startup");
    result=RenderCore::TryMakeViewFromWorld(world,view);if(!result)return result;
    camera_=ref;viewpoint_={};return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ClearViewpoint(){viewpoint_={};camera_={};return Core::RuntimeResult::Success();}
EngineRuntime::ViewpointDesc PlayWorldState::NativeViewpoint()const noexcept{
    if(!arena_.OnOwnerThread())return {};
    if(!native_||closing_)return {};
    if(streaming_&&!ready_)return {}; // retain the private main startup selection until publication
    if(camera_.IsValid()){
        auto* c=LocateComponent(camera_);auto* owner=Locate(camera_.Owner());auto world=Math::Mat4::identity(),view=Math::Mat4::identity();
        if(!c||!owner||c->phase!=ComponentPhase::Ready||owner->phase!=RecordPhase::Ready||!native_->IsLevelPublished(owner->level)||!native_->IsAlive(c->entity)||
           !native_->GetWorldMatrix(c->entity,world)||!RenderCore::TryMakeViewFromWorld(world,view)){camera_={};return {};}
        const auto& lens=static_cast<const CameraComponent&>(*c->object).settings_;
        return {c->entity,lens.verticalFovRadians,lens.nearPlane,lens.farPlane};
    }
    if(!viewpoint_.object.IsValid())return {};
    auto* record=Locate(viewpoint_.object);
    if(!record||record->phase!=RecordPhase::Ready||!native_->IsAlive(record->entity)||(streaming_&&!native_->IsLevelPublished(record->level)))return {};
    return {record->entity,viewpoint_.verticalFovRadians,viewpoint_.nearPlane,viewpoint_.farPlane};
}
}
