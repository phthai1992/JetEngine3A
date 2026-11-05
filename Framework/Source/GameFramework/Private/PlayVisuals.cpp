#include "PlayVisuals.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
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
    for(std::uint32_t i=0;i<orderCount_;++i){const auto& r=records_[order_[i]];if(EmptyVisual(r.visual))continue;bool found=false;for(unsigned j=0;j<count;++j)found|=SameVisual(live[j],r.visual);if(!found){if(count==limits_.maxVisualTuples)return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Tuples");live[count++]=r.visual;}}
    for(unsigned i=0;i<count;++i)if(SameVisual(live[i],visual))return Core::RuntimeResult::Success();return count<limits_.maxVisualTuples?Core::RuntimeResult::Success():PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Visual.Tuples");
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
    if(!visualStatus_)status.state=PlayVisualState::Unavailable;
    else{
        EngineRuntime::GameVisualQuery query;query.sessionGeneration=session_;query.world=World::WorldId{key_.world};query.worldGeneration=key_.worldGeneration;
        query.sceneScope=streaming_?levelAssets_[record.level.index].Scope():assets_.Scope();query.mesh=record.visual.mesh;query.material=record.visual.material;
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
        }
        status.code=observed.code;status.stage=observed.stage;status.frame=observed.frame;status.deviceEpoch=observed.deviceEpoch;status.surfaceGeneration=observed.surfaceGeneration;
    }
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
    viewpoint_=value;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ClearViewpoint(){viewpoint_={};return Core::RuntimeResult::Success();}
EngineRuntime::ViewpointDesc PlayWorldState::NativeViewpoint()const noexcept{
    if(!arena_.OnOwnerThread())return {};
    if(!native_||closing_||!viewpoint_.object.IsValid())return {};
    auto* record=Locate(viewpoint_.object);
    if(!record||record->phase!=RecordPhase::Ready||!native_->IsAlive(record->entity)||(streaming_&&!native_->IsLevelPublished(record->level)))return {};
    return {record->entity,viewpoint_.verticalFovRadians,viewpoint_.nearPlane,viewpoint_.farPlane};
}
}
