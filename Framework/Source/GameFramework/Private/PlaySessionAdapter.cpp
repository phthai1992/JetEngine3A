#include "PlaySessionAdapter.h"
#include "PlayDispatcher.h"
#include "ClassRegistry.h"
#include "EngineRuntime.h"
#include "FrameTime.h"
#include <cmath>
#include <cstring>

namespace JetEngine::GameFramework::Detail {
namespace {
Core::RuntimeResult Bounded(const Core::RuntimeResult& value){
    return value?Core::RuntimeResult::Success():Core::RuntimeResult::Failure(value.Code(),value.Stage().substr(0,48),value.Message().substr(0,192),value.Severity());
}
}
PlaySessionAdapter::PlaySessionAdapter(PlayAccessArena& arena,AccessKey key,Core::Owned<PlayGame> game,const PlayLimits& limits,Core::Owned<IPlayLevelContentSession> content,EngineRuntime::SourceBootOptions boot,std::size_t contentMetadata)
    :arena_(arena),sessionKey_(key),world_(arena,limits),game_(std::move(game)),content_(std::move(content)),boot_(boot){
    world_.adapter_=this;baseMetadata_=RequestedBytes(limits)+contentMetadata;world_.metadataBytes_=baseMetadata_;
    world_.streaming_=bool(content_);game_->owner_=this;if(auto* slot=arena_.OwnedSlot(sessionKey_))slot->session=this;
}
PlaySessionAdapter::~PlaySessionAdapter(){
    if(world_.native_||providerCloseRetained_)std::terminate();
    if(game_)game_->owner_=nullptr;
    if(!sessionReleased_)arena_.Release(sessionKey_);
}
Core::RuntimeResult PlayWorldState::Initialize(const EngineRuntime::GameInstanceContext& context){
    engine_=&context.engine;objects_=EngineRuntime::SessionObjects(context.engine);
    diagnostics_=context.diagnostics;visualStatus_=context.visualStatus;content_=context.startupContent;session_=context.sessionGeneration;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::Bind(World::World& world,Asset::AssetAccess assets){
    if(native_||orderCount_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto* sessionSlot=arena_.OwnedSlot(adapter_->sessionKey_);
    if(!sessionSlot)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto result=arena_.Acquire(ScopeKind::World,sessionSlot->domain,world.Id().Value(),world.Generation(),key_);if(!result)return result;
    native_=&world;assets_=assets;boundary_=0;hookAttempts_={};ready_=false;closing_=false;closingHookAttempted_=false;tupleCount_=0;viewpoint_={};failure_={};cleanupFailure_={};
    auto* slot=arena_.OwnedSlot(key_);slot->session=adapter_;slot->provider=this;slot->nativeWorld=&world;levelKeys_={};
    return Core::RuntimeResult::Success();
}
void PlayWorldState::Unbind()noexcept{
    arena_.Release(key_);levelKeys_={};key_={};native_=nullptr;assets_={};ready_=false;closing_=false;
}
PlayWorld PlayWorldState::IssuedView()const noexcept{
    PlayWorld result;if(!arena_.OnOwnerThread()||!native_)return result;
    auto* slot=arena_.OwnedSlot(key_);if(!slot||!slot->active)return result;
    const auto stage=slot->stage==Stage::Visitor?slot->baseStage:slot->stage;
    switch(stage){
    case Stage::LevelSetup:case Stage::Prepare:case Stage::Start:case Stage::GameFrame:case Stage::Update:
        result.key_=key_;return result;
    case Stage::GameClosing:case Stage::Stop:
        result.key_=key_;result.key_.cleanup=true;result.key_.epoch=slot->epoch;return result;
    default:return result;
    }
}
Core::RuntimeResult PlayWorldState::RegisterType(const ObjectRuntime::ClassInfo& info){
    if(!info.name||!*info.name||info.size<sizeof(PlayObject)||!ObjectRuntime::ClassDescendsFrom(&info,PlayObject::StaticClass()))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Register");
    for(std::uint32_t i=0;i<typeCount_;++i){if(types_[i]==&info)return Core::RuntimeResult::Success();if(std::strcmp(types_[i]->name,info.name)==0)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Register");}
    if(typeCount_==limits_.maxTypes)return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Register");
    try{if(!EngineRuntime::SessionClasses(*engine_).Register(info))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Register");}
    catch(...){return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.Register");}
    types_[typeCount_++]=&info;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnInit(const EngineRuntime::GameInstanceContext& context){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!context.objectDomain)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto* slot=arena_.OwnedSlot(sessionKey_);if(!slot)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    slot->domain=context.objectDomain;sessionKey_.domain=context.objectDomain;
    (void)world_.Initialize(context);entered_=true;
    auto result=Invoke(sessionKey_,Stage::Configure,[&]{
        PlayTypeRegistry types;types.key_=sessionKey_;types.key_.epoch=slot->epoch;auto configured=game_->OnConfigure(types);if(configured&&content_)configured=content_->Configure(types);return configured;
    });
    if(!result){(void)OnShutdownChecked();return result;}
    return Core::RuntimeResult::Success();
}
World::WorldDesc PlaySessionAdapter::StartupWorld()const{World::WorldDesc result;if(content_)result.name=content_->WorldName();else result.name=game_->StartupLevel().name;return result;}
Core::RuntimeResult PlaySessionAdapter::OnWorldOpening(World::World& world,const World::WorldDesc&){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(fatalFailure_.present)return PlayDispatcher::FailureResult(fatalFailure_);
    DiscardLevel();committed_=false;
    auto result=world_.Bind(world,openingAssets_);if(!result)return result;
    if(content_){levelInfo_={};setupEntered_={};levelReadyAttempted_={};levelCloseAttempted_={};startupViewpoint_={};return Core::RuntimeResult::Success();}
    result=Invoke(world_.key_,Stage::LevelSetup,[&]{return game_->OnLevelSetup(world_.IssuedView());});
    if(!result)return result;return PlayDispatcher::Prepare(world_,true);
}
Core::RuntimeResult PlaySessionAdapter::OnWorldReady(World::World&){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto result=PlayDispatcher::Start(world_,true);if(result&&!content_){world_.ready_=true;if(auto* slot=arena_.OwnedSlot(world_.key_))slot->state=ScopeState::Open;}
    if(result&&!content_)PlayDispatcher::Census(world_,"Ready");
    return result;
}
Core::RuntimeResult PlaySessionAdapter::AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest& request,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!content_)return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported);
    return content_->PrepareStartup(request.world,access,status);
}
Core::RuntimeResult PlaySessionAdapter::OnInitialLevelGroups(World::World& native,const std::array<World::LevelId,16>& groups){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!content_||&native!=world_.native_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto levels=content_->InitialLevels();if(levels.count>16)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    for(std::uint32_t slot=0;slot<levels.count;++slot)if(levels.levels[slot].required){
        auto id=groups[slot];if(!native.IsLevelOpen(id)||levelInfo_[slot].instance.IsValid())return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
        auto result=world_.AddLevelScope(id);if(!result)return result;auto level=world_.LevelView(id);
        levelInfo_[slot]={boot_.world,levels.levels[slot].asset,levels.levels[slot].key,level.Reference()};
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnInitialLevelOpening(World::World& native,World::LevelId id,std::uint32_t slot){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!content_||&native!=world_.native_||slot>=16||!levelInfo_[slot].instance.IsValid()||world_.NativeLevel(levelInfo_[slot].instance)!=id||setupEntered_[slot])return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto level=world_.LevelView(id);
    return InvokeLevel(id,Stage::LevelSetup,[&]{
        auto populated=content_->Populate(slot,level,startupViewpoint_);if(!populated)return populated;
        setupEntered_[slot]=true;return game_->OnLevelInstanceSetup(level,levelInfo_[slot]);
    });
}
Core::RuntimeResult PlaySessionAdapter::OnInitialPopulationPrepared(World::World& native){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(&native!=world_.native_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    if(!content_)return Core::RuntimeResult::Success();
    if(startupViewpoint_.object.IsValid()){auto selected=world_.SelectViewpoint(startupViewpoint_);if(!selected)return selected;}
    return PlayDispatcher::Prepare(world_,true);
}
Core::RuntimeResult PlaySessionAdapter::OnInitialPopulationReady(World::World& native){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(!content_)return Core::RuntimeResult::Success();
    if(&native!=world_.native_||world_.ready_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto levels=content_->InitialLevels();
    for(std::uint32_t i=0;i<levels.count;++i)if(setupEntered_[i]){
        if(levelReadyAttempted_[i])return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
        auto id=world_.NativeLevel(levelInfo_[i].instance);levelReadyAttempted_[i]=true;
        auto result=InvokeLevel(id,Stage::Start,[&]{return game_->OnLevelInstanceReady(world_.LevelView(id),levelInfo_[i]);});if(!result)return result;
    }
    world_.ready_=true;if(auto* slot=arena_.OwnedSlot(world_.key_))slot->state=ScopeState::Open;
    for(auto& key:world_.levelKeys_)if(auto* slot=arena_.OwnedSlot(key))slot->state=ScopeState::Open;
    content_->ReleaseStartup();PlayDispatcher::Census(world_,"Ready");return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnTick(const EngineRuntime::GameUpdateContext& context){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if(fatalFailure_.present)return PlayDispatcher::FailureResult(fatalFailure_);
    const float delta=static_cast<float>(context.time.deltaSeconds);
    if(!std::isfinite(delta)||(context.time.deltaSeconds>0&&delta<=0)){
        auto failure=PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Delta");PlayDispatcher::Remember(world_,failure,Hook::Frame);return failure;
    }
    if(world_.native_&&context.world!=world_.native_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    if(world_.native_&&context.world==world_.native_)committed_=true;
    if(world_.native_){auto result=PlayDispatcher::BeginFrame(world_);if(!result)return FailStep(result);result=PlayDispatcher::Prepare(world_,false);if(!result)return FailStep(result);result=PlayDispatcher::Start(world_,false);if(!result)return FailStep(result);}
    auto result=Invoke(world_.native_?world_.key_:sessionKey_,Stage::GameFrame,[&]{return game_->OnFrame(delta);});
    if(!result)return FailStep(result);
    if(world_.closing_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Tick.Closing");
    if(world_.native_){result=PlayDispatcher::Update(world_,delta);if(!result)return FailStep(result);
        if(world_.closing_)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Tick.Closing");
        result=PlayDispatcher::Drain(world_);if(!result)return FailStep(result);}
    return FlushLevel();
}
EngineRuntime::GameCleanupResult PlaySessionAdapter::OnWorldClosingChecked(World::World&,ObjectRuntime::ObjectCloseAccess access,EngineRuntime::WorldCloseReason reason){
    if(!arena_.OnOwnerThread())return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation),false};
    DiscardLevel();committed_=false;
    if(!world_.native_)return {};
    const auto ending=reason==EngineRuntime::WorldCloseReason::Replaced?PlayEndReason::LevelChanged:
        reason==EngineRuntime::WorldCloseReason::StartupFailed?PlayEndReason::StartupFailed:PlayEndReason::SessionEnded;
    Core::RuntimeResult manager=Core::RuntimeResult::Success();
    PlayDispatcher::BeginClose(world_,ending);
    // An advanced native caller may request shutdown while an author/visitor
    // still borrows an object. Retain backing ownership and resume only after
    // that outer stack unwinds; no author closing attempt has happened yet.
    if(auto* slot=arena_.OwnedSlot(world_.key_);slot&&slot->active)return {Core::RuntimeResult::Success(),false};
    if(content_){
        auto levels=content_->InitialLevels();
        for(std::uint32_t i=levels.count;i>0;--i){auto slot=i-1;if(!setupEntered_[slot]||levelCloseAttempted_[slot])continue;levelCloseAttempted_[slot]=true;
            auto id=world_.NativeLevel(levelInfo_[slot].instance);
            auto closing=InvokeLevel(id,Stage::GameClosing,[&]{return game_->OnLevelInstanceClosing(world_.LevelView(id),levelInfo_[slot],ending);},true);
            PlayDispatcher::Remember(world_,closing,Hook::Closing);if(!closing&&manager)manager=closing;
        }
    }
    if(!world_.closingHookAttempted_){world_.closingHookAttempted_=true;manager=Invoke(world_.key_,Stage::GameClosing,[&]{return game_->OnLevelClosing(ending);},true);}
    PlayDispatcher::Remember(world_,manager,Hook::Closing);
    auto result=PlayDispatcher::Close(world_,access,ending);if(result.releaseReady&&content_)content_->ReleaseStartup();if(!manager&&result.result)result.result=Bounded(manager);return result;
}
EngineRuntime::GameCleanupResult PlaySessionAdapter::OnShutdownChecked(){
    if(!arena_.OnOwnerThread())return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation),false};
    DiscardLevel();
    if(shutdownReady_)return {PlayDispatcher::FailureResult(shutdownFailure_),true};
    if(world_.native_)return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Shutdown"),false};
    if(entered_&&!shutdownAttempted_){shutdownAttempted_=true;auto result=Invoke(sessionKey_,Stage::SessionShutdown,[&]{return game_->OnShutdown();},true);
        if(!result){PlayDispatcher::SaveSummary(shutdownFailure_,result,Hook::Shutdown,world_);PlayDispatcher::Remember(world_,result,Hook::Shutdown);}}
    if(content_){
        EngineRuntime::GameCleanupResult closed;
        try{closed=content_->CloseChecked();}catch(...){providerCloseRetained_=true;return {PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,"Play.Content.Close"),false};}
        providerCloseRetained_=!closed.releaseReady;
        if(!closed.releaseReady)return closed;
        if(!closed.result)PlayDispatcher::SaveSummary(shutdownFailure_,closed.result,Hook::Shutdown,world_);
        content_.reset();
    }
    game_->owner_=nullptr;arena_.Release(sessionKey_);sessionReleased_=true;shutdownReady_=true;
    return {PlayDispatcher::FailureResult(shutdownFailure_),true};
}
Core::RuntimeResult PlaySessionAdapter::FailStep(const Core::RuntimeResult& failure){
    DiscardLevel();PlayDispatcher::SaveSummary(fatalFailure_,failure,Hook::Frame,world_);PlayDispatcher::Remember(world_,failure,Hook::Frame);
    if(world_.native_){
        PlayDispatcher::BeginClose(world_,PlayEndReason::SessionEnded);
        if(!world_.closingHookAttempted_){world_.closingHookAttempted_=true;auto closing=Invoke(world_.key_,Stage::GameClosing,[&]{return game_->OnLevelClosing(PlayEndReason::SessionEnded);},true);PlayDispatcher::Remember(world_,closing,Hook::Closing);}
        auto drained=PlayDispatcher::Drain(world_);if(!drained)PlayDispatcher::Remember(world_,drained,Hook::Release);
    }
    return failure; // original manager/dispatch error remains primary
}
Core::RuntimeResult PlaySessionAdapter::RequestLevel(PlayLevelDesc level){
    if(content_)return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.RequestLevel","Use explicit World/Level content operations.",Core::RuntimeResultSeverity::Recoverable);
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation,"Play.RequestLevel");
    auto key=world_.native_?world_.key_:sessionKey_;
    auto code=arena_.CheckCode(key,Operation::RequestLevel);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code,"Play.RequestLevel");
    if(level.name.empty())return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.RequestLevel");
    const auto base=baseMetadata_,limit=arena_.Limits().metadataBytes;
    // Adopt the value's bounded retained capacity. The accounting is
    // conservative for an inline small string and includes its terminator.
    if(base>limit||level.name.capacity()>=limit-base)return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.RequestLevel");
    const auto bytes=level.name.capacity()+1;
    pendingLevel_=std::move(level);world_.metadataBytes_=base+bytes;
    levelOriginWorld_=world_.native_?world_.key_.world:0;levelOriginGeneration_=world_.native_?world_.key_.worldGeneration:0;
    return Core::RuntimeResult::Success();
}
void PlaySessionAdapter::DiscardLevel()noexcept{
    pendingLevel_.reset();levelOriginWorld_=0;levelOriginGeneration_=0;world_.metadataBytes_=baseMetadata_;
}
Core::RuntimeResult PlaySessionAdapter::FlushLevel(){
    if(!pendingLevel_)return Core::RuntimeResult::Success();
    if(levelOriginWorld_){
        if(!world_.native_||world_.key_.world!=levelOriginWorld_||world_.key_.worldGeneration!=levelOriginGeneration_){DiscardLevel();return Core::RuntimeResult::Success();}
        if(!committed_)return Core::RuntimeResult::Success();
    }
    World::WorldDesc desc;desc.name=std::move(pendingLevel_->name);
    auto result=world_.engine_->RequestOpenWorld(std::move(desc));DiscardLevel();return result;
}
Core::RuntimeResult PlaySessionAdapter::Diagnostic(const char* stage,const char* message){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation,"Play.Diagnostic");
    if(!stage||!message)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto key=world_.native_?world_.key_:sessionKey_;auto code=arena_.CheckCode(key,Operation::Diagnostic);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code);
    std::array<char,49> label{};std::array<char,193> text{};std::strncpy(label.data(),stage,label.size()-1);std::strncpy(text.data(),message,text.size()-1);
    if(world_.diagnostics_)world_.diagnostics_->Record(label.data(),text.data());return Core::RuntimeResult::Success();
}
}
