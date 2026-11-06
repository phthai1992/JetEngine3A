// ContentValidation's own bounded v1 bridge. No Sandbox/shared provider,
// Framework Private header, World wrapper or native apply authority.
#include "ContentValidationLevelEntryPrototype.h"
#include "WorldTypeRegistry.h"
#include <cstring>
#include <cstdio>
#include <cmath>
namespace JetEngine::ContentValidation {
Core::RuntimeResult RegisterContentValidationContentTypes(SceneFramework::WorldTypeRegistry&);
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingGame();
namespace {
namespace Runtime=EngineRuntime;namespace Play=GameFramework;namespace Scene=SceneFramework;
using ValidationWitness=ValidationEntryWitness;
class ValidationPlan {
public:
    explicit ValidationPlan(Scene::PlanPool& pool):context_(pool){}
    Core::RuntimeResult Decode(const Asset::CookedPayloadView& payload,const Asset::ProjectContentDesc& catalog,const Scene::WorldTypeRegistry& registry){
        Scene::LevelDocument validated;auto r=Scene::DecodeCookedLevel(payload,catalog,validated);if(!r)return r;auto chunk=payload.chunks[0];void* copy=nullptr;r=context_.Allocate(std::size_t(chunk.length),alignof(std::max_align_t),copy);if(!r)return r;std::memcpy(copy,payload.bytes.data+chunk.offset,std::size_t(chunk.length));Scene::WorldValue value;r=Scene::DecodeWorldValue({static_cast<const std::uint8_t*>(copy),std::size_t(chunk.length)},value);if(r)r=Scene::DecodeLevelDocument(value,document);if(!r)return r;
        if(document.objects.Size()>2048)return Scene::DocumentError("Validation entry aggregate objects",Core::RuntimeResultCode::CapacityExceeded);
        if(document.objects.Size()){void* memory=nullptr;r=context_.Allocate(sizeof(Record)*document.objects.Size(),alignof(Record),memory);if(!r)return r;records_=static_cast<Record*>(memory);}
        for(unsigned n=0;n<document.objects.Size();++n){auto& record=*new(records_+n)Record{};r=Scene::DecodeLevelObject(document.objects.At(n),record.source);if(r)r=registry.Decode(record.source,document,context_,record.codec,record.configuration);if(!r)return r;auto bytes=record.codec->type->size;if(bytes>64*1024||bytes>8*1024*1024-nativeBytes)return Scene::DocumentError("Validation native bytes",Core::RuntimeResultCode::CapacityExceeded);nativeBytes+=bytes;}
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Construct(Play::PlayLevel level,unsigned slot,ValidationWitness& witness){
        for(unsigned n=0;n<document.objects.Size();++n){const auto& record=records_[n];auto made=record.codec->construct(level,record.source.spawn,record.configuration);if(!made)return made.result;++witness.objects;if(!n){if(!slot){witness.primary=made.object;witness.primaryView=level;}else witness.addition=made.object;}if(record.source.type=="validation.saved_marker")record.source.data.Get("code").Integer(witness.code);}
        return Core::RuntimeResult::Success();
    }
    Scene::LevelDocument document{};std::size_t nativeBytes=0;
private:
    struct Record {Scene::LevelObject source{};const Scene::WorldTypeCodec* codec=nullptr;const void* configuration=nullptr;};
    Scene::PlanDecodeContext context_;Record* records_=nullptr;
};
class ValidationEntryProvider final:public Play::IPlayLevelContentSession {
public:
    ValidationEntryProvider(Play::PlayPlanStorage storage,const Asset::ProjectContentDesc& catalog,const Scene::WorldTypeRegistry& registry,ValidationWitness& witness):catalog_(catalog),registry_(registry),pool_(storage),witness_(witness){}
    Core::RuntimeResult Configure(Play::PlayTypeRegistry& types)override{++witness_.registrations;for(unsigned n=0;n<registry_.Count();++n){auto r=types.RegisterClass(*registry_.At(n).type);if(!r)return r;}return Core::RuntimeResult::Success();}
    std::string_view WorldName()const noexcept override{return "ContentValidation direct Level entry";}
    Runtime::InitialLevelSet InitialLevels()const noexcept override{return rootAttempt_.IsValid()?provisional_:committed_;}
    Core::RuntimeResult PrepareOpening(const Runtime::ContentOpeningRequest& request,Asset::AssetAccess access,Runtime::LevelOperationStatus& status)override{
        if(!request.IsValid()||request.rootKind!=Runtime::ContentRootKind::LevelDocument)return Scene::DocumentError("Validation explicit Level root");
        if(!rootAttempt_.IsValid()){
            provisional_={};provisional_.count=1;provisional_.levels[0].asset=request.level;provisional_.levels[0].required=true;std::strcpy(provisional_.levels[0].key.data(),"persistent");bool present=false;
            for(const auto& file:catalog_.Files())if(file.payload.kind==Asset::AssetKind::LevelDocument){if(file.payload.id==request.level){present=true;continue;}if(provisional_.count>=16)return Scene::DocumentError("Validation finite entry list",Core::RuntimeResultCode::CapacityExceeded);auto& slot=provisional_.levels[provisional_.count++];slot.asset=file.payload.id;std::snprintf(slot.key.data(),slot.key.size(),"validation_%u",provisional_.count-1);}
            if(!present)return Scene::DocumentError("Validation included entry",Core::RuntimeResultCode::NotFound);rootAttempt_=request.operation;witness_.entries=provisional_;
        }
        if(rootAttempt_!=request.operation||provisional_.levels[0].asset!=request.level)return Scene::DocumentError("Validation root attempt qualification");return Advance(request.operation,request.level,0,access,status);
    }
    Runtime::GameCleanupResult FinishOpening(const Runtime::ContentOpeningRequest& request,bool commit)override{if(request.operation!=rootAttempt_)return {};auto released=Release(request.operation);if(!released.releaseReady)return released;if(commit)committed_=provisional_;provisional_={};rootAttempt_={};return released;}
    Core::RuntimeResult PrepareLevel(const Play::PlayContentAttempt& request,Asset::AssetAccess access,Runtime::LevelOperationStatus& status)override{unsigned slot=request.operation.slot;if(request.rootKind!=Runtime::ContentRootKind::LevelDocument||request.world.IsValid()||!request.operation.world||!slot||slot>=committed_.count||request.level!=committed_.levels[slot].asset)return Scene::DocumentError("Validation fixed stream qualification");return Advance(request.operation,request.level,slot,access,status);}
    Runtime::GameCleanupResult ReleaseLevel(Runtime::ContentOperationId id)override{return Release(id);}
    Core::RuntimeResult HoldLevel(std::uint32_t slot,Asset::AssetAccess access)override{
        auto* prepared=Slot(slot);auto set=InitialLevels();if(!prepared||!prepared->plan||slot>=set.count)return Scene::DocumentError("Validation resident owner");ReleaseResident(slot);auto& resident=residents_[slot];resident.access=access;auto r=access.Request(set.levels[slot].asset,resident.demands[0]);for(unsigned n=0;r&&n<prepared->plan->document.dependencyCount;++n)r=access.Request(prepared->plan->document.dependencies[n],resident.demands[n+1]);return r;
    }
    void ReleaseResident(std::uint32_t slot)noexcept override{if(slot>=16)return;auto& resident=residents_[slot];for(auto& demand:resident.demands)if(demand.IsValid()){(void)resident.access.Release(demand);demand={};}resident={};}
    Core::RuntimeResult PopulationRequirements(std::uint32_t slot,std::uint32_t& count,std::size_t& bytes)const override{const auto* prepared=Slot(slot);if(!prepared||!prepared->plan)return Scene::DocumentError("Validation prepared requirements");count=prepared->plan->document.objects.Size();bytes=prepared->plan->nativeBytes;return Core::RuntimeResult::Success();}
    Core::RuntimeResult Populate(std::uint32_t slot,Play::PlayLevel level,Play::PlayViewpoint&)override{auto* prepared=Slot(slot);return prepared&&prepared->plan?prepared->plan->Construct(level,slot,witness_):Scene::DocumentError("Validation missing population");}
    Runtime::ContentMemoryStatistics ContentMemory()const noexcept override{Runtime::ContentMemoryStatistics stats;stats.planReserved=4*1024*1024;stats.planCurrent=pool_.UsedBytes();stats.planPeak=pool_.PeakBytes();for(const auto& prepared:prepared_)if(prepared.id.IsValid())++stats.retainedOwners;return stats;}
    Runtime::GameCleanupResult CloseChecked()override{for(auto& prepared:prepared_)if(prepared.id.IsValid()){auto result=Release(prepared.id);if(!result.releaseReady)return result;}for(unsigned n=0;n<16;++n)ReleaseResident(n);return {};}
private:
    struct Prepared {Runtime::ContentOperationId id{};unsigned slot=UINT32_MAX;Asset::AssetAccess access{};Asset::AssetDemand definition{};std::array<Asset::AssetDemand,64> dependencies{};Core::Owned<ValidationPlan> plan;};
    struct Resident {Asset::AssetAccess access{};std::array<Asset::AssetDemand,65> demands{};};
    Prepared* Slot(unsigned slot){for(auto& prepared:prepared_)if(prepared.id.IsValid()&&prepared.slot==slot)return &prepared;return nullptr;}
    const Prepared* Slot(unsigned slot)const{for(const auto& prepared:prepared_)if(prepared.id.IsValid()&&prepared.slot==slot)return &prepared;return nullptr;}
    Core::RuntimeResult Advance(Runtime::ContentOperationId id,Asset::AssetId asset,unsigned slot,Asset::AssetAccess access,Runtime::LevelOperationStatus& status){
        Prepared* selected=nullptr;for(auto& prepared:prepared_)if(prepared.id==id)selected=&prepared;if(!selected)for(auto& prepared:prepared_)if(!prepared.id.IsValid()){selected=&prepared;prepared.id=id;prepared.slot=slot;prepared.access=access;break;}
        if(!selected)return Scene::DocumentError("Validation four prepared owners",Core::RuntimeResultCode::CapacityExceeded);auto old=selected->access.Scope(),fresh=access.Scope();if(old.domain!=fresh.domain||old.index!=fresh.index||old.generation!=fresh.generation)return Scene::DocumentError("Validation preparation scope");status.operation=id;status.actual=Runtime::LevelActualState::Loading;
        if(!selected->plan){if(!selected->definition.IsValid()){auto r=access.Request(asset,selected->definition);if(!r)return r;}Asset::AssetRequestStatus polled;auto r=access.Poll(selected->definition,polled);if(!r)return r;if(polled.state==Asset::AssetRequestState::Pending)return Core::RuntimeResult::Success();if(polled.state!=Asset::AssetRequestState::Ready)return Scene::DocumentError("Validation definition read");auto plan=std::make_unique<ValidationPlan>(pool_);r=plan->Decode(*polled.payload,catalog_,registry_);if(!r)return r;for(unsigned n=0;n<plan->document.dependencyCount;++n){r=access.Request(plan->document.dependencies[n],selected->dependencies[n]);if(!r)return r;}selected->plan=std::move(plan);}
        status.actual=Runtime::LevelActualState::Loaded;return Core::RuntimeResult::Success();
    }
    Runtime::GameCleanupResult Release(Runtime::ContentOperationId id){for(auto& prepared:prepared_)if(prepared.id==id){for(auto& dependency:prepared.dependencies)if(dependency.IsValid()){auto r=prepared.access.Release(dependency);if(!r)return {r,false};dependency={};}if(prepared.definition.IsValid()){auto r=prepared.access.Release(prepared.definition);if(!r)return {r,false};prepared.definition={};}prepared.plan.reset();prepared={};return {};}return {};}
    const Asset::ProjectContentDesc& catalog_;const Scene::WorldTypeRegistry& registry_;Scene::PlanPool pool_;ValidationWitness& witness_;
    std::array<Prepared,4> prepared_{};std::array<Resident,16> residents_{};Runtime::ContentOperationId rootAttempt_{};Runtime::InitialLevelSet provisional_{},committed_{};
};
class ValidationEntryFactory final:public Play::IPlayLevelContentFactory {
public:
    ValidationEntryFactory(const Asset::ProjectContentDesc& catalog,ValidationWitness& witness):catalog_(catalog),witness_(witness){registered_=RegisterContentValidationContentTypes(registry_);}
    Core::RuntimeResult Registered()const{return registered_;}
    std::size_t MetadataBytes()const noexcept override{return sizeof(*this)+sizeof(ValidationEntryProvider)+4*sizeof(ValidationPlan);}
    Core::RuntimeResult CreateSession(Play::PlayPlanStorage storage,Core::Owned<Play::IPlayLevelContentSession>& out)override{out=std::make_unique<ValidationEntryProvider>(storage,catalog_,registry_,witness_);return Core::RuntimeResult::Success();}
private:const Asset::ProjectContentDesc& catalog_;ValidationWitness& witness_;Scene::WorldTypeRegistry registry_;Core::RuntimeResult registered_=Core::RuntimeResult::Success();
};
}
Core::RuntimeResult CreateContentValidationLevelEntryPrototype(const EngineRuntime::SourceBootOptions& boot,ValidationEntryWitness& witness,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    if(!boot.catalog)return SceneFramework::DocumentError("Validation proof immutable catalog");auto factory=std::make_unique<ValidationEntryFactory>(*boot.catalog,witness);auto registered=factory->Registered();if(!registered)return registered;return GameFramework::CreatePlayApplication(CreateContentValidationLevelStreamingGame,{},std::move(factory),boot,out);
}
}
