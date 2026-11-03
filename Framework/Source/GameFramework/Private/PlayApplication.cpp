#include "Host/PlayApplication.h"
#include "PlayApplication.h"
#include "PlaySessionAdapter.h"
#include <new>

namespace JetEngine::GameFramework::Detail {
Core::RuntimeResult PlayAccessArena::Result(Core::RuntimeResultCode code,const char* stage){
    if(code==Core::RuntimeResultCode::Success)return Core::RuntimeResult::Success();
    const char* message="Gameplay operation is invalid in this scope.";
    if(code==Core::RuntimeResultCode::ThreadViolation)message="Gameplay requires the application owner thread.";
    else if(code==Core::RuntimeResultCode::Cancelled)message="Gameplay scope or invocation has expired.";
    else if(code==Core::RuntimeResultCode::CapacityExceeded)message="Gameplay capacity is exhausted.";
    return Core::RuntimeResult::Failure(code,stage,message);
}
Core::RuntimeResult PlayAccessArena::Acquire(ScopeKind kind,std::uint64_t domain,
    std::uint64_t world,std::uint64_t generation,AccessKey& out){
    if(!OnOwnerThread())return Result(Core::RuntimeResultCode::ThreadViolation);
    const std::uint64_t reserve=kind==ScopeKind::World?2ULL*limits_.maxObjects+8:8;
    for(std::uint32_t i=0;i<limits_.maxScopeSlots;++i){
        auto& slot=slots_[i];if(slot.state!=ScopeState::Free)continue;
        if(limits_.maxInvocationEpoch<=reserve||slot.epoch>=limits_.maxInvocationEpoch-reserve){
            slot.state=ScopeState::Retired;continue;
        }
        slot.kind=kind;slot.state=kind==ScopeKind::World?ScopeState::Opening:ScopeState::Open;
        slot.domain=domain;slot.world=world;slot.worldGeneration=generation;slot.terminalReserve=reserve;
        slot.stage=Stage::Idle;slot.baseStage=Stage::Idle;slot.active=false;slot.visitorDepth=0;
        slot.session=nullptr;slot.provider=nullptr;slot.nativeWorld=nullptr;slot.input=nullptr;slot.retireOnRelease=false;
        AccessKey key;key.arena=this;key.slot=i;key.generation=slot.generation;
        key.domain=domain;key.world=world;key.worldGeneration=generation;out=key;
        return Core::RuntimeResult::Success();
    }
    return Result(Core::RuntimeResultCode::CapacityExceeded);
}
ScopeSlot* PlayAccessArena::OwnedSlot(const AccessKey& key)noexcept{
    if(!OnOwnerThread()||key.arena!=this||key.slot>=limits_.maxScopeSlots)return nullptr;
    auto& slot=slots_[key.slot];
    if(slot.generation!=key.generation||slot.state==ScopeState::Free||slot.state==ScopeState::Retired)return nullptr;
    return &slot;
}
void PlayAccessArena::Release(const AccessKey& key)noexcept{
    auto* slot=OwnedSlot(key);if(!slot)return;
    // Clear all borrows before invalidating/recycling the generation. Epochs
    // remain monotonic across slot kinds and complete session resets.
    slot->session=nullptr;slot->provider=nullptr;slot->nativeWorld=nullptr;slot->input=nullptr;
    slot->active=false;slot->stage=Stage::Idle;slot->baseStage=Stage::Idle;
    slot->domain=0;slot->world=0;slot->worldGeneration=0;slot->kind=ScopeKind::Free;
    if(slot->retireOnRelease||slot->generation>=limits_.maxScopeGeneration)slot->state=ScopeState::Retired;
    else{++slot->generation;slot->state=ScopeState::Free;}
}
Core::RuntimeResultCode PlayAccessArena::CheckCode(const AccessKey& key,Operation op,ScopeSlot** out)const noexcept{
    using Code=Core::RuntimeResultCode;
    if(key.arena!=this||key.slot==UINT32_MAX)return Code::InvalidArgument;
    if(!OnOwnerThread())return Code::ThreadViolation; // immutable owner before any slot read
    if(key.slot>=limits_.maxScopeSlots)return Code::Cancelled;
    auto& slot=slots_[key.slot];
    if(slot.generation!=key.generation||slot.state==ScopeState::Free||slot.state==ScopeState::Retired||
       slot.domain!=key.domain||slot.world!=key.world||slot.worldGeneration!=key.worldGeneration)return Code::Cancelled;
    if(!key.domain)return Code::InvalidArgument;
    const bool borrowed=op==Operation::Borrow||op==Operation::Input||op==Operation::Register;
    if(borrowed&&(!slot.active||!key.epoch||key.epoch!=slot.epoch))return Code::Cancelled;
    const auto stage=slot.stage==Stage::Visitor?slot.baseStage:slot.stage;
    bool allowed=false;
    switch(stage){
    case Stage::Configure:allowed=op==Operation::Register||op==Operation::Diagnostic;break;
    case Stage::LevelSetup:case Stage::Prepare:case Stage::Start:case Stage::GameFrame:case Stage::Update:
        allowed=op!=Operation::Register;break;
    case Stage::GameClosing:case Stage::Stop:
        allowed=op==Operation::Inspect||op==Operation::Destroy||op==Operation::OwnRead||op==Operation::Diagnostic;break;
    case Stage::Release:allowed=op==Operation::OwnRead||op==Operation::Diagnostic;break;
    case Stage::SessionShutdown:allowed=op==Operation::Diagnostic;break;
    default:break;
    }
    if(!allowed)return Code::InvalidTransition;
    if(slot.state==ScopeState::Closing&&stage!=Stage::GameClosing&&stage!=Stage::Stop&&stage!=Stage::Release&&
       op!=Operation::OwnRead&&op!=Operation::Diagnostic)return Code::InvalidTransition;
    if(slot.kind==ScopeKind::Session&&op!=Operation::Register&&op!=Operation::Diagnostic&&op!=Operation::RequestLevel)
        return Code::InvalidTransition;
    if(key.cleanup){
        if(!slot.active||key.epoch!=slot.epoch)return Code::Cancelled;
        if(op!=Operation::Inspect&&op!=Operation::Destroy&&op!=Operation::OwnRead&&op!=Operation::Diagnostic)return Code::InvalidTransition;
    }
    if(out)*out=&slot;
    return Code::Success;
}
bool PlayAccessArena::IsOpen(const AccessKey& key)const noexcept{
    if(key.arena!=this||!OnOwnerThread()||key.slot>=limits_.maxScopeSlots)return false;
    const auto& slot=slots_[key.slot];
    if(slot.generation!=key.generation||slot.kind!=ScopeKind::World||!key.domain||
       slot.domain!=key.domain||slot.world!=key.world||slot.worldGeneration!=key.worldGeneration||
       (slot.state!=ScopeState::Open&&slot.state!=ScopeState::Opening))return false;
    if(key.cleanup&&(!slot.active||key.epoch!=slot.epoch))return false;
    return slot.stage!=Stage::NativeConstruction&&slot.stage!=Stage::NativeBinding&&slot.stage!=Stage::Release&&
        slot.stage!=Stage::NativeRelease&&slot.stage!=Stage::SessionShutdown;
}
Core::RuntimeResult PlayAccessArena::Enter(const AccessKey& key,Stage stage,
    const Application::InputSnapshot* input,bool terminal){
    if(!OnOwnerThread())return Result(Core::RuntimeResultCode::ThreadViolation);
    auto* slot=OwnedSlot(key);if(!slot)return Result(Core::RuntimeResultCode::Cancelled);
    if(slot->active)return Result(Core::RuntimeResultCode::InvalidTransition,"Play.Dispatch.Nested");
    if(slot->epoch==limits_.maxInvocationEpoch||
       (!terminal&&slot->epoch>=limits_.maxInvocationEpoch-slot->terminalReserve)){
        slot->retireOnRelease=true;return Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Dispatch.Epoch");
    }
    ++slot->epoch;slot->stage=stage;slot->baseStage=stage;slot->active=true;
    slot->input=stage==Stage::LevelSetup||stage==Stage::Prepare||stage==Stage::Start||stage==Stage::GameFrame||stage==Stage::Update?input:nullptr;
    return Core::RuntimeResult::Success();
}
void PlayAccessArena::Leave(const AccessKey& key)noexcept{
    auto* slot=OwnedSlot(key);if(!slot)return;
    slot->input=nullptr;slot->active=false;slot->stage=Stage::Idle;slot->baseStage=Stage::Idle;slot->visitorDepth=0;
}
Core::RuntimeResult PlayApplication::Create(EngineRuntime::GameInstancePtr& out){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation,"Play.Application.Create");
    if(PlaySessionAdapter::RequestedBytes(arena_.Limits())>arena_.Limits().metadataBytes)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Application.Metadata");
    AccessKey session;auto lease=arena_.Acquire(ScopeKind::Session,0,0,0,session);if(!lease)return lease;
    try{
        auto game=factory_();
        if(!game){arena_.Release(session);return PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,"Play.GameFactory.Null");}
        auto adapter=std::make_unique<PlaySessionAdapter>(arena_,session,std::move(game),arena_.Limits());
        out=std::move(adapter);return Core::RuntimeResult::Success();
    }catch(const std::bad_alloc&){arena_.Release(session);return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Application.Create");}
    catch(...){arena_.Release(session);return PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,"Play.GameFactory.Throw");}
}
}
namespace JetEngine::GameFramework {
Core::RuntimeResult CreatePlayApplication(PlayGameFactory factory,const PlayLimits& limits,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if(!factory||limits.maxObjects>2048||limits.maxPendingPreparations>2048||limits.maxCommands>4096||
        limits.maxTypes>128||limits.maxVisualTuples>64||!limits.maxScopeSlots||limits.maxScopeSlots>64||
        limits.metadataBytes>4*1024*1024||limits.nativeObjectBytes>8*1024*1024||limits.maxObjectBytes>64*1024||
        !limits.maxScopeGeneration||limits.maxInvocationEpoch<=2ULL*limits.maxObjects+8)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Application.Limits");
    try{auto source=std::make_unique<Detail::PlayApplication>(factory,limits);out=std::move(source);return Core::RuntimeResult::Success();}
    catch(const std::bad_alloc&){return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Application.Allocate");}
}
}
