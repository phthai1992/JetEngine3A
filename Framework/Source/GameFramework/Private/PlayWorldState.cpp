#include "PlayGame.h"
#include "PlayInput.h"
#include "PlayWorldState.h"
#include "PlaySessionAdapter.h"
#include "PlayAdmission.h"
#include "PlayComponent.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "EngineRuntime.h"
#include <cstring>

namespace JetEngine::GameFramework {
Detail::PlayWorldState::PlayWorldState(PlayAccessArena& arena,const PlayLimits& limits)
    :arena_(arena),limits_(limits),components_(limits),
     records_(limits.maxObjects?new Record[limits.maxObjects]:nullptr),
     order_(limits.maxObjects?new std::uint32_t[limits.maxObjects]:nullptr),
     commands_(limits.maxCommands?new Command[limits.maxCommands]:nullptr),
     types_(limits.maxTypes?new const ObjectRuntime::ClassInfo*[limits.maxTypes]{}:nullptr) {
    metadataBytes_=sizeof(*this)+ArrayBytes(limits);
}
std::size_t Detail::PlayWorldState::ArrayBytes(const PlayLimits& limits)noexcept{
    MetadataLayout layout;
    PlayComponentState::Account(layout,limits);
    layout.Array<Record>(limits.maxObjects);layout.Array<std::uint32_t>(limits.maxObjects);
    layout.Array<Command>(limits.maxCommands);layout.Array<const ObjectRuntime::ClassInfo*>(limits.maxTypes);
    return layout.Bytes();
}
bool Detail::PlayWorldState::ValidateIssuer(const IssuerIdentity& issuer,bool allowEnding)const noexcept{
    if(!arena_.OnOwnerThread()||!native_||!issuer.owner.IsValid()||issuer.owner.domain!=key_.domain)return false;
    const Record* owner=nullptr;
    if(issuer.ownerHint<limits_.maxObjects&&records_[issuer.ownerHint].occupied&&records_[issuer.ownerHint].id==issuer.owner)owner=&records_[issuer.ownerHint];
    if(!owner)for(std::uint32_t i=0;i<orderCount_;++i){const auto& r=records_[order_[i]];if(r.occupied&&r.id==issuer.owner){owner=&r;break;}}
    if(!owner||!owner->object||!objects_||(!allowEnding&&objects_->Resolve(owner->id)!=owner->object)||(!allowEnding&&(owner->phase==RecordPhase::Ending||owner->phase==RecordPhase::Retiring))||
        !(allowEnding?native_->IsLevelAlive(owner->level):native_->IsLevelOpen(owner->level)))return false;
    if(issuer.kind==IssuerKind::Owner)return true;
    if(issuer.kind!=IssuerKind::Component||!issuer.component.IsValid()||issuer.component.domain!=key_.domain)return false;
    auto matches=[&](const ComponentRecord* r){return r&&(r->flags&ComponentOccupied)&&r->id==issuer.component&&r->owner<limits_.maxObjects&&
        &records_[r->owner]==owner&&r->ownerGeneration==owner->id.generation&&r->object&&
        (allowEnding||(objects_->Resolve(r->id)==r->object&&r->phase!=ComponentPhase::Ending&&r->phase!=ComponentPhase::Retiring));};
    if(matches(components_.At(issuer.componentHint)))return true;
    for(std::uint32_t i=0;i<limits_.maxComponents;++i)if(matches(components_.At(i)))return true;
    return false;
}
namespace {
Detail::PlayWorldState* Resolve(const Detail::AccessKey& key,Detail::Operation op,Core::RuntimeResult& result){
    if(!key.arena){result=Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);return nullptr;}
    Detail::ScopeSlot* slot=nullptr;auto code=key.arena->CheckCode(key,op,&slot);
    if(code!=Core::RuntimeResultCode::Success){result=Detail::PlayAccessArena::Result(code);return nullptr;}
    if(!slot->provider){result=Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);return nullptr;}
    return slot->provider;
}
}
JET_OBJECT_IMPL_NO_FACTORY(PlayObject,ObjectRuntime::Object)
PlayWorld PlayObject::GetWorld() const noexcept { return owner_?owner_->ActorView(*this):PlayWorld{}; }
PlayLevel PlayObject::GetLevel()const noexcept{return owner_?owner_->ActorLevel(*this):PlayLevel{};}
PlayRequestResult PlayObject::RequestDestroy() {
    if(owner_&&!owner_->OnOwnerThread())return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    if(ending_!=PlayEndReason::None)return {Core::RuntimeResult::Success(),PlayRequestDisposition::AlreadyEnding};
    return owner_?owner_->RequestSelf(*this):PlayRequestResult{Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition)};
}
Core::RuntimeResult PlayObject::SetUpdateEnabled(bool value) { return owner_?owner_->SetUpdate(*this,value):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition); }
Core::RuntimeResult PlayObject::SetVisible(bool value) { return owner_?owner_->SetVisibility(*this,value):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition); }
Core::RuntimeResult PlayObject::GetTransform(Math::Transform& out) const {
    if(owner_)return owner_->ReadTransform(*this,out);
    out=finalTransform_;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayObject::SetTransform(const Math::Transform& value) {
    return owner_?owner_->WriteTransform(*this,value):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayObject::SetVisual(PlayVisual visual) { return owner_?owner_->SelectVisual(*this,visual):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition); }
Core::RuntimeResult PlayObject::ClearVisual() { return SetVisual({}); }
Core::RuntimeResult PlayObject::GetVisualStatus(PlayVisualStatus& out) const { if(owner_)return owner_->ReadVisualStatus(*this,out);out=finalVisual_;return Core::RuntimeResult::Success(); }
PlayInputView PlayObject::Input() const noexcept { return owner_?owner_->InputView(*this):PlayInputView{}; }
bool PlayWorld::IsOpen() const noexcept { return key_.arena&&key_.arena->IsOpen(key_); }
PlayContentResult PlayWorld::LoadLevel(std::string_view key)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::RequestLevel,r);return w?w->RequestContent(key,EngineRuntime::LevelTarget::Active):PlayContentResult{r};}
PlayContentResult PlayWorld::PreloadLevel(std::string_view key)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::RequestLevel,r);return w?w->RequestContent(key,EngineRuntime::LevelTarget::Loaded):PlayContentResult{r};}
PlayContentResult PlayWorld::UnloadLevel(std::string_view key)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::RequestLevel,r);return w?w->RequestContent(key,EngineRuntime::LevelTarget::Unloaded):PlayContentResult{r};}
Core::RuntimeResult PlayWorld::LevelStatus(std::string_view key,PlayLevelStatus& out)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::Inspect,r);return w?w->ContentStatus(key,out):r;}
Core::RuntimeResult PlayWorld::RequestStatus(PlayContentRequestId id,PlayLevelStatus& out)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::Inspect,r);return w?w->ContentStatus(id,out):r;}
Core::RuntimeResult PlayWorld::GetLevel(std::string_view key,PlayLevel& out)const{
    auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::Inspect,r);if(!w)return r;
    r=w->DeclaredLevel(key,out);
    if(r&&key_.issuer.kind==Detail::IssuerKind::Component){out.key_.issuer=key_.issuer;out.key_.epoch=key_.epoch;}return r;
}
PlayCreateResult PlayWorld::CreateErased(const ObjectRuntime::ClassInfo& info,std::size_t size,const PlaySpawnDesc& desc,Factory factory,void* state) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Create,result);
    return world?world->Create(info,size,desc,factory,state):PlayCreateResult{result};
}
PlayCreateResult PlayWorld::CreateByName(std::string_view name,const PlaySpawnDesc& desc) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Create,result);
    return world?world->CreateNamed(name,desc):PlayCreateResult{result};
}
PlayInspectResult PlayWorld::Inspect(PlayObjectRef ref) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Inspect,result);
    return world?world->Inspect(ref):PlayInspectResult{result};
}
PlayInspectResult PlayWorld::FindErased(PlayObjectRef ref,const ObjectRuntime::ClassInfo& requested,Detail::PlayBorrowAccess& access) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Find,result);
    if(!world)return {result};
    auto found=world->Find(ref,requested,access);
    if(found&&found.state==PlayReferenceState::Ready){access.key_=key_.arena->Capture(key_);access.key_.epoch=key_.arena->CurrentEpoch(key_);}return found;
}
PlayRequestResult PlayWorld::RequestDestroy(PlayObjectRef ref) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Destroy,result);
    return world?world->RequestDestroy(ref):PlayRequestResult{result};
}
Core::RuntimeResult PlayWorld::StartupVisual(PlayVisual& out) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Inspect,result);return world?world->StartupVisual(out):result;
}
Core::RuntimeResult PlayWorld::AvailableVisuals(PlayVisualChoices& out)const{auto r=Core::RuntimeResult::Success();auto* w=Resolve(key_,Detail::Operation::Inspect,r);return w?w->AvailableVisuals(out):r;}
Core::RuntimeResult PlayWorld::SetViewpoint(PlayViewpoint value) const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Mutate,result);return world?world->SelectViewpoint(value):result;
}
Core::RuntimeResult PlayWorld::ClearViewpoint() const {
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Mutate,result);return world?world->ClearViewpoint():result;
}
Core::RuntimeResult PlayWorld::SetCamera(PlayComponentRef ref)const{
    auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Mutate,result);
    return world?world->SelectCamera(ref):result;
}
Core::RuntimeResult PlayWorld::ClearCamera()const{return ClearViewpoint();}
Core::RuntimeResult PlayInputView::ReadSnapshot(Application::InputSnapshot& out) const {
    if(!key_.arena)return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot=nullptr;auto code=key_.arena->CheckCode(key_,Detail::Operation::Input,&slot);
    if(code!=Core::RuntimeResultCode::Success)return Detail::PlayAccessArena::Result(code);
    if(!slot->input)return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    out=*slot->input;return Core::RuntimeResult::Success();
}
Detail::PlayBorrowAccess::PlayBorrowAccess(PlayBorrowAccess&& other)noexcept{*this=std::move(other);}
Detail::PlayBorrowAccess& Detail::PlayBorrowAccess::operator=(PlayBorrowAccess&& other)noexcept{
    if(this!=&other){key_=other.key_;object_=other.object_;requested_=other.requested_;other.key_={};other.object_={};other.requested_=nullptr;}return *this;
}
Core::RuntimeResult Detail::PlayBorrowAccess::UseErased(Visitor visitor,void* state) const {
    if(!key_.arena||!visitor||!requested_||!object_.IsValid())return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Borrow");
    ScopeSlot* slot=nullptr;auto code=key_.arena->CheckCode(key_,Operation::Borrow,&slot);
    if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code,"Play.Borrow");
    if(!slot->provider)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled,"Play.Borrow");
    BorrowedIssuer issuer(*key_.arena,key_);return slot->provider->Visit(object_,*requested_,visitor,state);
}
Core::RuntimeResult PlayTypeRegistry::RegisterErased(const ObjectRuntime::ClassInfo& info) {
    if(!key_.arena)return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot=nullptr;auto code=key_.arena->CheckCode(key_,Detail::Operation::Register,&slot);
    if(code!=Core::RuntimeResultCode::Success)return Detail::PlayAccessArena::Result(code);
    return slot->session->RegisterType(info);
}
Core::RuntimeResult PlayTypeRegistry::RegisterComponentErased(const ObjectRuntime::ClassInfo& info){
    if(!key_.arena)return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot=nullptr;auto code=key_.arena->CheckCode(key_,Detail::Operation::Register,&slot);
    if(code!=Core::RuntimeResultCode::Success)return Detail::PlayAccessArena::Result(code);
    return slot->session->RegisterType(info,true);
}
PlayWorld PlayGame::GetWorld() const noexcept { return owner_?owner_->IssuedWorld():PlayWorld{}; }
Core::RuntimeResult PlayGame::RequestLevel(PlayLevelDesc level) { return owner_?owner_->RequestLevel(std::move(level)):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition); }
PlayContentResult PlayGame::OpenWorld(Asset::AssetId id){return owner_?owner_->OpenWorld(id):PlayContentResult{Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition)};}
Core::RuntimeResult PlayGame::StartupStatus(PlayStartupStatus& out)const{return owner_?owner_->StartupStatus(out):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult PlayGame::RequestStatus(PlayContentRequestId id,PlayLevelStatus& out)const{return owner_?owner_->RequestStatus(id,out):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult PlayGame::ContentStatistics(PlayContentStatistics& out)const{return owner_?owner_->ContentStatistics(out):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult PlayGame::TrimContentCache(){return owner_?owner_->TrimContentCache():Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult PlayGame::RecordDiagnostic(const char* stage,const char* message,bool critical) { return owner_?owner_->Diagnostic(stage,message,critical):Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition); }

PlayWorld Detail::PlayWorldState::ActorView(const PlayObject& object)const noexcept{
    if(!arena_.OnOwnerThread()||object.record_>=limits_.maxObjects)return {};
    const auto& record=records_[object.record_];
    if(!record.occupied||record.object!=&object||record.id!=object.Id())return {};
    return IssuedView();
}

PlayLevel Detail::PlayWorldState::RootLevel(const AccessKey& key)const noexcept{
    if(!arena_.OnOwnerThread()||!native_)return {};return LevelView(native_->PersistentLevel(),key);
}
PlayLevel Detail::PlayWorldState::ActorLevel(const PlayObject& object)const noexcept{
    auto world=ActorView(object);if(!world.key_.arena)return {};const auto& record=records_[object.record_];return LevelView(record.level);
}
Core::RuntimeResult Detail::PlayWorldState::DeclaredSlot(std::string_view name,std::uint32_t& out)const{
    if(!streaming_)return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported);
    if(adapter_->boot_.rootKind==EngineRuntime::ContentRootKind::LevelDocument)return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,"Play.LegacySlot");
    if(name.empty()||name.size()>64)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto set=adapter_->activeDeclarations_;for(std::uint32_t i=0;i<set.count;++i)if(name==set.levels[i].key.data()){out=i;return Core::RuntimeResult::Success();}
    return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
}
PlayContentResult Detail::PlayWorldState::RequestContent(std::string_view name,EngineRuntime::LevelTarget target){
    std::uint32_t slot=0;auto r=DeclaredSlot(name,slot);if(!r)return {r};EngineRuntime::LevelRequestReceipt receipt;
    r=engine_->RequestLevel(slot,target,receipt);if(!r)return {r};
    const auto id=receipt.operation;return {r,{id.domain,id.world,id.attempt,id.slot,id.generation},static_cast<PlayContentDisposition>(receipt.disposition)};
}
namespace {
PlayLevelStatus CopyStatus(const EngineRuntime::LevelOperationStatus& status){auto id=status.operation;PlayLevelStatus out;out.operation={id.domain,id.world,id.attempt,id.slot,id.generation};out.actual=static_cast<PlayLevelState>(status.actual);out.target=status.target==EngineRuntime::LevelTarget::Active?PlayLevelState::Active:status.target==EngineRuntime::LevelTarget::Loaded?PlayLevelState::Loaded:PlayLevelState::Unloaded;out.state=static_cast<PlayContentState>(status.state);out.code=status.code;out.kind=static_cast<PlayContentOperationKind>(status.kind);out.asset=status.asset;return out;}
}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(std::string_view name,PlayLevelStatus& out)const{std::uint32_t slot=0;auto r=DeclaredSlot(name,slot);if(!r)return r;EngineRuntime::LevelOperationStatus native;r=engine_->LevelStatus(slot,native);if(r)out=CopyStatus(native);return r;}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(std::uint32_t slot,PlayLevelStatus& out)const{EngineRuntime::LevelOperationStatus native;auto r=engine_->LevelStatus(slot,native);if(r)out=CopyStatus(native);return r;}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(PlayContentRequestId id,PlayLevelStatus& out)const{EngineRuntime::LevelOperationStatus native;auto r=engine_->LevelStatus({id.domain,id.world,id.attempt,id.slot,id.generation},native);if(r)out=CopyStatus(native);return r;}
Core::RuntimeResult Detail::PlayWorldState::AssetContentStatus(Asset::AssetId asset,PlayLevelStatus& out)const{EngineRuntime::LevelOperationStatus native;auto r=engine_->StreamLevelStatus(asset,native);if(r)out=CopyStatus(native);return r;}
Core::RuntimeResult Detail::PlayWorldState::DeclaredLevel(std::string_view name,PlayLevel& out)const{
    std::uint32_t slot=0;auto r=DeclaredSlot(name,slot);if(!r)return r;const auto id=NativeLevel(adapter_->levelInfo_[slot].instance);
    if(!id.IsValid()||!native_->IsLevelOpen(id))return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);out=LevelView(id);return Core::RuntimeResult::Success();
}
World::LevelId Detail::PlayWorldState::NativeLevel(PlayLevelRef ref)const noexcept{
    if(!native_||ref.world!=key_.world||ref.worldGeneration!=key_.worldGeneration)return {};
    return {native_->Id(),native_->Generation(),ref.index,ref.generation};
}
Core::RuntimeResult Detail::PlayWorldState::AddLevelScope(World::LevelId id){
    AccessKey key;auto result=arena_.AcquireLevel(key_,id.index,id.generation,key);if(result)levelKeys_[id.index]=key;return result;
}
PlayLevel Detail::PlayWorldState::LevelView(World::LevelId id,AccessKey issued)const noexcept{
    if(!arena_.OnOwnerThread())return {};
    PlayLevel out;if(!native_||!id.IsValid())return out;out.key_=arena_.Capture(streaming_?levelKeys_[id.index]:key_);out.ref_={key_.world,key_.worldGeneration,id.index,id.generation};
    if(issued.issuer.kind==IssuerKind::Component){out.key_.issuer=issued.issuer;out.key_.epoch=issued.epoch;}
    if(auto* slot=arena_.OwnedSlot(key_);slot&&(slot->stage==Stage::GameClosing||slot->stage==Stage::Stop)){out.key_.cleanup=true;out.key_.epoch=slot->epoch;}return out;
}
Detail::AccessKey Detail::PlayWorldState::ObjectKey(const PlayObject& object)const noexcept{
    if(!streaming_||object.record_>=limits_.maxObjects)return arena_.Capture(key_);auto key=arena_.Capture(levelKeys_[records_[object.record_].level.index]);
    if(auto* slot=arena_.OwnedSlot(key_);slot&&(slot->stage==Stage::GameClosing||slot->stage==Stage::Stop||slot->stage==Stage::Release)){key.cleanup=true;key.epoch=slot->epoch;}return key;
}
bool Detail::PlayWorldState::Belongs(PlayObjectRef object,PlayLevelRef level)const noexcept{
    return SameScope(object)&&level.world==key_.world&&level.worldGeneration==key_.worldGeneration&&object.levelIndex_==level.index&&object.levelGeneration_==level.generation;
}
PlayLevel PlayWorld::PersistentLevel()const noexcept{
    if(!key_.arena||!key_.arena->OnOwnerThread())return {};auto result=Core::RuntimeResult::Success();auto* world=Resolve(key_,Detail::Operation::Inspect,result);return world?world->RootLevel(key_):PlayLevel{};
}
namespace {
Detail::PlayWorldState* ResolveLevel(const Detail::AccessKey& key,PlayLevelRef ref,Detail::Operation op,Core::RuntimeResult& result){
    auto* world=Resolve(key,op,result);if(!world)return nullptr;auto id=world->NativeLevel(ref);
    auto* slot=key.arena->OwnedSlot(key);auto* native=slot?static_cast<World::World*>(slot->nativeWorld):nullptr;
    if(!ref.IsValid()||!native||!native->IsLevelAlive(id)||(!key.cleanup&&!native->IsLevelOpen(id))){result=Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);return nullptr;}return world;
}
}
Core::RuntimeResult PlayLevel::SetVisible(bool visible)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Mutate,result);
    if(!world)return result;auto* scope=key_.arena->OwnedSlot(key_);auto* native=static_cast<World::World*>(scope->nativeWorld);return native->QueueLevelVisible(world->NativeLevel(ref_),visible);
}
Core::RuntimeResult PlayLevel::AvailableVisuals(PlayVisualChoices& out)const{auto r=Core::RuntimeResult::Success();auto* w=ResolveLevel(key_,ref_,Detail::Operation::Inspect,r);return w?w->AvailableVisuals(out):r;}
bool PlayLevel::IsOpen()const noexcept{
    if(!key_.arena||!key_.arena->IsOpen(key_))return false;auto* slot=key_.arena->OwnedSlot(key_);auto* native=slot?static_cast<World::World*>(slot->nativeWorld):nullptr;
    return native&&native->IsLevelOpen({native->Id(),native->Generation(),ref_.index,ref_.generation});
}
PlayCreateResult PlayLevel::CreateErased(const ObjectRuntime::ClassInfo& type,std::size_t size,const PlaySpawnDesc& desc,Factory factory,void* data)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Create,result);return world?world->Create(type,size,desc,factory,data,world->NativeLevel(ref_)):PlayCreateResult{result};
}
PlayCreateResult PlayLevel::CreateByName(std::string_view name,const PlaySpawnDesc& desc)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Create,result);return world?world->CreateNamed(name,desc,world->NativeLevel(ref_)):PlayCreateResult{result};
}
PlayInspectResult PlayLevel::Inspect(PlayObjectRef ref)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Inspect,result);if(!world)return {result};if(!world->Belongs(ref,ref_))return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};return world->Inspect(ref);
}
PlayInspectResult PlayLevel::FindErased(PlayObjectRef ref,const ObjectRuntime::ClassInfo& type,Detail::PlayBorrowAccess& access)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Find,result);if(!world)return {result};if(!world->Belongs(ref,ref_))return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};auto found=world->Find(ref,type,access);if(found.result&&found.state==PlayReferenceState::Ready){access.key_=key_.arena->Capture(key_);access.key_.epoch=key_.arena->CurrentEpoch(key_);}return found;
}
PlayRequestResult PlayLevel::RequestDestroy(PlayObjectRef ref)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Destroy,result);if(!world)return {result};if(!world->Belongs(ref,ref_))return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};return world->RequestDestroy(ref);
}
Core::RuntimeResult PlayLevel::FindPreparedModel(Asset::AssetId,PreparedModelRef&)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Inspect,result);
    if(!world)return result;
    return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,"Play.Model.Find");
}
Core::RuntimeResult PlayLevel::GetPreparedModelInfo(PreparedModelRef,PreparedModelInfo&)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Inspect,result);
    if(!world)return result;
    return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,"Play.Model.Info");
}
PlayModelCreateResult PlayLevel::CreateModel(PreparedModelRef,const PlayModelDesc&)const{
    auto result=Core::RuntimeResult::Success();auto* world=ResolveLevel(key_,ref_,Detail::Operation::Create,result);
    PlayModelCreateResult out{};
    out.result=world?Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,"Play.Model.Create"):result;
    return out;
}
bool Detail::PlayWorldState::SameScope(PlayObjectRef ref)const noexcept{
    return ref.IsValid()&&ref.Object().domain==key_.domain&&ref.WorldId()==key_.world&&ref.WorldGeneration()==key_.worldGeneration;
}
Detail::Record* Detail::PlayWorldState::Locate(PlayObjectRef ref)const noexcept{
    // Exact full identity before any live-type inspection. A reused native slot
    // is never substituted for a stale reference.
    for(std::uint32_t i=0;i<orderCount_;++i){
        auto& record=records_[order_[i]];
        if(record.occupied&&record.id==ref.Object())return objects_->Resolve(record.id)?&record:nullptr;
    }
    return nullptr;
}
PlayInspectResult Detail::PlayWorldState::Inspect(PlayObjectRef ref,const ObjectRuntime::ClassInfo* requested)const{
    if(!SameScope(ref))return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Inspect")};
    auto* record=Locate(ref);
    if(!record)return {Core::RuntimeResult::Success(),ref,PlayReferenceState::Expired};
    if(requested&&!ObjectRuntime::ClassDescendsFrom(record->type,*requested))return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Find")};
    const auto state=record->phase==RecordPhase::Ready&&(!streaming_||(ready_&&native_->IsLevelPublished(record->level)))?PlayReferenceState::Ready:
        (record->phase==RecordPhase::Ending||record->phase==RecordPhase::Retiring)?PlayReferenceState::Ending:PlayReferenceState::Pending;
    return {Core::RuntimeResult::Success(),ref,state};
}
PlayInspectResult Detail::PlayWorldState::Find(PlayObjectRef ref,const ObjectRuntime::ClassInfo& requested,PlayBorrowAccess& access){
    auto result=Inspect(ref,&requested);if(!result||result.state!=PlayReferenceState::Ready)return result;
    auto* slot=arena_.OwnedSlot(key_);access.key_=arena_.Capture(key_);access.key_.epoch=slot->epoch;access.object_=ref;access.requested_=&requested;
    return result;
}
Core::RuntimeResult Detail::PlayWorldState::Visit(PlayObjectRef ref,const ObjectRuntime::ClassInfo& requested,
    Core::RuntimeResult (*visitor)(ObjectRuntime::Object&,void*),void* state){
    auto inspected=Inspect(ref,&requested);if(!inspected)return inspected.result;
    if(inspected.state!=PlayReferenceState::Ready)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled,"Play.Borrow");
    auto* record=Locate(ref);
    if(!record||!record->object||objects_->Resolve(record->id)!=static_cast<ObjectRuntime::Object*>(record->object))return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled,"Play.Borrow");
    StageOverride scope(arena_,key_,Stage::Visitor);
    return visitor(*record->object,state); // call-only reference; outer hook owns the cleanup boundary
}
Core::RuntimeResult Detail::PlayWorldState::ReadTransform(const PlayObject& object,Math::Transform& out)const{
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code=arena_.CheckCode(ObjectKey(object),Operation::OwnRead);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code);
    if(object.record_>=limits_.maxObjects)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    const auto& record=records_[object.record_];
    if(!record.occupied||record.object!=&object||record.id!=object.Id())return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    out=record.transform;return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::WriteTransform(PlayObject& object,const Math::Transform& local){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code=arena_.CheckCode(ObjectKey(object),Operation::Mutate);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code);
    if(object.record_>=limits_.maxObjects)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record=records_[object.record_];
    if(!record.occupied||record.object!=&object||record.id!=object.Id())return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    if(record.phase==RecordPhase::Ending||record.phase==RecordPhase::Retiring)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    if(!PlayAdmission::ValidPlacement(local))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Transform");
    if(viewpoint_.object==Reference(record)){
        auto view=Math::Mat4::identity();auto inverse=RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(local),view);
        if(!inverse)return inverse;
    }
    if(record.entity.IsValid()&&!native_->SetLocalTransform(record.entity,local))return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Transform");
    record.transform=local;object.finalTransform_=local;return Core::RuntimeResult::Success();
}
PlayInputView Detail::PlayWorldState::InputView(const PlayObject& object)const noexcept{
    PlayInputView view;
    if(!arena_.OnOwnerThread()||object.record_>=limits_.maxObjects)return view;
    const auto& record=records_[object.record_];if(!record.occupied||record.object!=&object||record.id!=object.Id())return view;
    auto* slot=arena_.OwnedSlot(key_);if(!slot)return view;
    auto key=ObjectKey(object);key.epoch=slot->epoch;
    if(arena_.CheckCode(key,Operation::Input)==Core::RuntimeResultCode::Success)view.key_=key;
    return view;
}
Core::RuntimeResult Detail::PlayWorldState::MutableActor(PlayObject& object,Record*& out){
    if(!arena_.OnOwnerThread())return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code=arena_.CheckCode(ObjectKey(object),Operation::Mutate);if(code!=Core::RuntimeResultCode::Success)return PlayAccessArena::Result(code);
    if(object.record_>=limits_.maxObjects)return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record=records_[object.record_];
    if(!record.occupied||record.object!=&object||record.id!=object.Id())return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    if(record.phase==RecordPhase::Ending||record.phase==RecordPhase::Retiring)return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    out=&record;return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::SetUpdate(PlayObject& object,bool value){
    Record* record=nullptr;auto result=MutableActor(object,record);if(!result)return result;
    if(record->desiredUpdate==value)return Core::RuntimeResult::Success();
    if(!ReserveCommand(object.record_))return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,"Play.SetUpdateEnabled");
    record->desiredUpdate=value;return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::SetVisibility(PlayObject& object,bool value){
    Record* record=nullptr;auto result=MutableActor(object,record);if(!result)return result;
    if(record->visible==value)return Core::RuntimeResult::Success();
    result=ApplyOwnerVisibility(*record,value);if(!result)return result;
    record->visible=value;return Core::RuntimeResult::Success();
}
} // namespace JetEngine::GameFramework
