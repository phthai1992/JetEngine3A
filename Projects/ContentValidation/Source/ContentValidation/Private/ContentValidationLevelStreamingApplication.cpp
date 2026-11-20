#include "ContentValidationComponents.h"
#include "PlayLevelManager.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include <cmath>
#include <cstdio>
#include "ContentValidationLevelStreamingApplication.h"
#include "Host/LevelStreamingApplication.h"
namespace JetEngine::ContentValidation {
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingProbeGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationComponentProbeGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationMeshModelProbeGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationModelPrototypeGame();
namespace {
struct MarkerConfig {std::int64_t code=0;};
class SavedMarker final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(SavedMarker,GameFramework::PlayObject)
public:explicit SavedMarker(const MarkerConfig& config):code_(config.code){}
private:
    Core::RuntimeResult OnPrepare()override{return GetTransform(initial_);}
    Core::RuntimeResult OnUpdate(float)override{++updates_;checksum_^=static_cast<std::uint64_t>(code_);return Core::RuntimeResult::Success();}
    std::int64_t code_=0;std::uint32_t updates_=0;std::uint64_t checksum_=0;Math::Transform initial_=Math::Transform::Identity();
};
JET_OBJECT_IMPL_NO_FACTORY(SavedMarker,GameFramework::PlayObject)
Core::RuntimeResult DecodeMarker(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){std::int64_t code=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("code").Integer(code)||code<0||code>100)return SceneFramework::DocumentError("validation.saved_marker code");MarkerConfig* config=nullptr;auto r=context.Create(config,MarkerConfig{code});if(r)out=config;return r;}
Core::RuntimeResult Dependencies(SceneFramework::WorldValue,const void*,SceneFramework::CodecDependencies& out){out={};return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult Construct(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void* config){return level.Create<SavedMarker>(spawn,*static_cast<const MarkerConfig*>(config));}

Core::RuntimeResult DecodeComponent(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){double value=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("seconds").Number(value)||!std::isfinite(value)||value<=0||value>60||static_cast<float>(value)<=0)return SceneFramework::DocumentError("validation.lifetime seconds");float* settings=nullptr;auto r=context.Create(settings,static_cast<float>(value));if(r)out=settings;return r;}
GameFramework::PlayComponentCreateResult ConstructComponent(GameFramework::ComponentBuilder& builder,const GameFramework::ComponentSpawnDesc& spawn,const void* config){return builder.AddComponent<ValidationLifetimeComponent>(spawn,*static_cast<const float*>(config));}
SceneFramework::ComponentTypeCodec ComponentCodec(){return {"validation.lifetime",1,&ValidationLifetimeComponent::StaticClass(),DecodeComponent,Dependencies,ConstructComponent};}

Asset::AssetId ParseId(const char* text){Asset::AssetId id;(void)Asset::TryParseAssetId(text,id);return id;}
bool HasVisualId(const Asset::AssetId* items,std::uint32_t count,Asset::AssetId id){for(std::uint32_t i=0;i<count;++i)if(items[i]==id)return true;return false;}
class ValidationMeshSectionsGame final:public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types)override{
        auto r=RegisterValidationComponents(types);if(r)r=types.RegisterComponent<GameFramework::StaticMeshComponent>();
        return r?types.RegisterComponent<GameFramework::CameraComponent>():r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(GameFramework::PlayLevel level,const GameFramework::PlayLevelInstanceInfo&)override{
        GameFramework::PlayVisualChoices choices;auto r=level.AvailableVisuals(choices);if(!r)return r;
        const auto mesh=ParseId("4f649258-f969-451e-96b9-e7b7f3110401"),frame=ParseId("4f649258-f969-451e-96b9-e7b7f3110103"),
            panel=ParseId("4f649258-f969-451e-96b9-e7b7f3110203"),beacon=ParseId("4f649258-f969-451e-96b9-e7b7f3110303");
        if(!HasVisualId(choices.meshes.data(),choices.meshCount,mesh)||!HasVisualId(choices.materials.data(),choices.materialCount,frame)||
           !HasVisualId(choices.materials.data(),choices.materialCount,panel)||!HasVisualId(choices.materials.data(),choices.materialCount,beacon)){
            return SceneFramework::DocumentError("ContentValidation MeshSectionsEntry missing AssemblyShell/material catalog entries");
        }
        return RecordDiagnostic("ContentValidation.MeshSections","event=setup;mesh=AssemblyShell;usedSlots=3;unusedSlots=2",true);
    }
    Core::RuntimeResult OnFrame(float)override{
        auto world=GetWorld();if(!world.IsOpen())return Core::RuntimeResult::Success();
        GameFramework::PlayContentStatistics stats{};auto r=GetLevelManager().ContentStatistics(stats);if(!r)return r;
        if(!settled_){
            if(++frames_>36000)return SceneFramework::DocumentError("ContentValidation MeshSectionsEntry residency timeout",Core::RuntimeResultCode::GameFailure);
            if(stats.pending||!stats.gpuAllocated||stats.meshes!=1||stats.materials!=3||stats.textures!=3||stats.claims!=1)return Core::RuntimeResult::Success();
            settled_=true;char text[192]{};
            std::snprintf(text,sizeof(text),"event=settled;meshes=%u;materials=%u;textures=%u;claims=%u;unusedResidency=0;gpu=%llu",
                stats.meshes,stats.materials,stats.textures,stats.claims,(unsigned long long)stats.gpuAllocated);
            return RecordDiagnostic("ContentValidation.MeshSections",text,true);
        }
        if(!stats.pending&&(stats.meshes!=1||stats.materials!=3||stats.textures!=3))return SceneFramework::DocumentError("ContentValidation MeshSectionsEntry leaked unused slot residency");
        return Core::RuntimeResult::Success();
    }
    bool settled_=false;unsigned frames_=0;
};
Core::Owned<GameFramework::PlayGame> CreateContentValidationMeshSectionsGame(){return std::make_unique<ValidationMeshSectionsGame>();}

class ContentValidationMeshModelGame final:public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types)override{
        auto r=RegisterValidationComponents(types);if(r)r=types.RegisterComponent<GameFramework::StaticMeshComponent>();
        return r?types.RegisterComponent<GameFramework::CameraComponent>():r;
    }
    Core::RuntimeResult OnLevelInstanceReady(GameFramework::PlayLevel level,const GameFramework::PlayLevelInstanceInfo&)override{
        level_=level;
        Asset::AssetId assemblyModel{};(void)Asset::TryParseAssetId("4f649258-f969-451e-96b9-e7b7f3120101",assemblyModel);
        auto r=level.FindPreparedModel(assemblyModel,assemblyRef_);
        if(!r)return r;
        GameFramework::PreparedModelInfo info{};
        r=level.GetPreparedModelInfo(assemblyRef_,info);
        if(!r)return r;
        if(info.nodeCount!=4)return SceneFramework::DocumentError("ContentValidation Assembly.jetmodel node count mismatch");
        return RecordDiagnostic("ContentValidation.MeshModel","event=ready;model=Assembly;nodes=4",true);
    }
    Core::RuntimeResult OnFrame(float)override{
        auto world=GetWorld();if(!world.IsOpen()||spawned_)return Core::RuntimeResult::Success();
        spawned_=true;
        GameFramework::PlayModelDesc desc{};
        desc.transform.translation=Math::Vec3(5.0f,0.0f,4.0f);
        auto made=level_.CreateModel(assemblyRef_,desc);
        if(!made.result)return made.result;
        return RecordDiagnostic("ContentValidation.MeshModel","event=spawned;runtimeInstances=1",true);
    }
    GameFramework::PlayLevel level_{};
    GameFramework::PreparedModelRef assemblyRef_{};
    bool spawned_=false;
};
Core::Owned<GameFramework::PlayGame> CreateContentValidationMeshModelGame(){return std::make_unique<ContentValidationMeshModelGame>();}

Core::RuntimeResult CreateAppWithGame(GameFramework::PlayGameFactory game,const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    if(!boot.catalog)return SceneFramework::DocumentError("ContentValidation immutable catalog missing",Core::RuntimeResultCode::InvalidArgument);
    SceneFramework::WorldTypeCodec codec{"validation.saved_marker",1,&SavedMarker::StaticClass(),DecodeMarker,Dependencies,Construct};
    auto component=ComponentCodec();
    return SceneFramework::CreateLevelStreamingApplication(game,{},*boot.catalog,boot,&codec,1,&component,1,out);
}
}
Core::RuntimeResult RegisterContentValidationContentTypes(SceneFramework::WorldTypeRegistry& registry){
    SceneFramework::WorldTypeCodec codec{"validation.saved_marker",1,&SavedMarker::StaticClass(),DecodeMarker,Dependencies,Construct};
    auto r=registry.RegisterSceneObject();if(r)r=registry.RegisterBuiltinComponents();if(r)r=registry.Register(codec);return r?registry.RegisterComponent(ComponentCodec()):r;
}
Core::RuntimeResult CreateContentValidationLevelStreamingApplication(const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    if((boot.resourceProbe?1:0)+(boot.componentProbe?1:0)+(boot.meshModelProbe?1:0)>1)return SceneFramework::DocumentError("Resource, component, and mesh-model probes are mutually exclusive",Core::RuntimeResultCode::InvalidArgument);
    // Level-root boot never borrows an authored World identity.
    if(boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&boot.world.IsValid())return SceneFramework::DocumentError("Mixed Level/World boot identity",Core::RuntimeResultCode::InvalidArgument);
    auto selected=boot;
    if(boot.componentProbe){
        if(boot.rootKind!=EngineRuntime::ContentRootKind::LevelDocument)return SceneFramework::DocumentError("Component probe requires Level-root composition",Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("7efbcc78-19ef-4b57-a1b2-6bb13578f087",selected.level);
    }else if(boot.meshModelProbe){
#if !(JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS)
        return SceneFramework::DocumentError("Debug-only mesh-model probe is unavailable in Release",Core::RuntimeResultCode::Unsupported);
#else
        if(boot.rootKind!=EngineRuntime::ContentRootKind::LevelDocument)return SceneFramework::DocumentError("MeshModel probe requires Level-root composition",Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("4f649258-f969-451e-96b9-e7b7f3120401",selected.level);
#endif
    }
    const auto meshSectionsId=ParseId("f0909419-44c1-45fd-bfc7-43d8ae9a3253");
    const auto meshModelId=ParseId("4f649258-f969-451e-96b9-e7b7f3120201");
    const auto modelsEntryId=ParseId("4f649258-f969-451e-96b9-e7b7f3120401");
    const bool anyProbe=boot.componentProbe||boot.resourceProbe||boot.meshModelProbe;
    const bool meshSectionsMode=!anyProbe&&boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&selected.level==meshSectionsId;
    const bool meshModelMode=!anyProbe&&boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&(selected.level==meshModelId||selected.level==modelsEntryId);
    auto game=boot.meshModelProbe?CreateContentValidationMeshModelProbeGame:boot.componentProbe?CreateContentValidationComponentProbeGame:boot.resourceProbe?CreateContentValidationLevelStreamingProbeGame:meshModelMode?CreateContentValidationMeshModelGame:meshSectionsMode?CreateContentValidationMeshSectionsGame:CreateContentValidationLevelStreamingGame;
    return CreateAppWithGame(game,selected,out);
}
Core::RuntimeResult CreateContentValidationModelPrototypeApplication(const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    return CreateAppWithGame(CreateContentValidationModelPrototypeGame,boot,out);
}
}
