#include "SandboxComponents.h"
#include "PlayLevelManager.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include <cmath>
#include <cstdio>
#include "SandboxLevelStreamingApplication.h"
#include "Host/LevelStreamingApplication.h"
namespace JetEngine::Sandbox {
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingProbeGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxComponentProbeGame();
namespace {
struct MoverConfig {float speed=0;};
class SavedMover final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(SavedMover,GameFramework::PlayObject)
public:
    explicit SavedMover(const MoverConfig& config):speed_(config.speed){}
private:
    Core::RuntimeResult OnPrepare()override{return GetTransform(initial_);}
    Core::RuntimeResult OnUpdate(float delta)override{Math::Transform t=Math::Transform::identity();auto r=GetTransform(t);if(!r)return r;t.translation+=Math::Vec3(speed_*delta,0,0);return SetTransform(t);}
    float speed_=0;Math::Transform initial_=Math::Transform::identity();
};
JET_OBJECT_IMPL_NO_FACTORY(SavedMover,GameFramework::PlayObject)
Core::RuntimeResult DecodeMover(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){double speed=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("speed").Number(speed)||!std::isfinite(speed)||speed<-10||speed>10)return SceneFramework::DocumentError("sandbox.saved_mover speed");MoverConfig* config=nullptr;auto r=context.Create(config,MoverConfig{static_cast<float>(speed)});if(r)out=config;return r;}
Core::RuntimeResult Dependencies(SceneFramework::WorldValue,const void*,SceneFramework::CodecDependencies& out){out={};return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult ConstructMover(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void* config){return level.Create<SavedMover>(spawn,*static_cast<const MoverConfig*>(config));}

Core::RuntimeResult DecodeComponent(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){std::int64_t value=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("maximum").Integer(value)||value<1||value>10000)return SceneFramework::DocumentError("sandbox.health maximum");int* settings=nullptr;auto r=context.Create(settings,static_cast<int>(value));if(r)out=settings;return r;}
GameFramework::PlayComponentCreateResult ConstructComponent(GameFramework::ComponentBuilder& builder,const GameFramework::ComponentSpawnDesc& spawn,const void* config){return builder.AddComponent<SandboxHealthComponent>(spawn,*static_cast<const int*>(config));}
SceneFramework::ComponentTypeCodec ComponentCodec(){return {"sandbox.health",1,&SandboxHealthComponent::StaticClass(),DecodeComponent,Dependencies,ConstructComponent};}

Asset::AssetId ParseId(const char* text){Asset::AssetId id;(void)Asset::TryParseAssetId(text,id);return id;}
bool HasVisualId(const Asset::AssetId* items,std::uint32_t count,Asset::AssetId id){for(std::uint32_t i=0;i<count;++i)if(items[i]==id)return true;return false;}
class SandboxMeshSectionsGame final:public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types)override{
        auto r=RegisterSandboxComponents(types);if(r)r=types.RegisterComponent<GameFramework::StaticMeshComponent>();
        return r?types.RegisterComponent<GameFramework::CameraComponent>():r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(GameFramework::PlayLevel level,const GameFramework::PlayLevelInstanceInfo&)override{
        GameFramework::PlayVisualChoices choices;auto r=level.AvailableVisuals(choices);if(!r)return r;
        const auto mesh=ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310401"),wall=ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310103"),
            roof=ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310203"),glass=ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310303");
        if(!HasVisualId(choices.meshes.data(),choices.meshCount,mesh)||!HasVisualId(choices.materials.data(),choices.materialCount,wall)||
           !HasVisualId(choices.materials.data(),choices.materialCount,roof)||!HasVisualId(choices.materials.data(),choices.materialCount,glass)){
            return SceneFramework::DocumentError("Sandbox MeshSectionsEntry missing HouseShell/material catalog entries");
        }
        return RecordDiagnostic("Sandbox.MeshSections","event=setup;mesh=HouseShell;usedSlots=3;unusedSlots=2",true);
    }
    Core::RuntimeResult OnFrame(float)override{
        auto world=GetWorld();if(!world.IsOpen())return Core::RuntimeResult::Success();
        GameFramework::PlayContentStatistics stats{};auto r=GetLevelManager().ContentStatistics(stats);if(!r)return r;
        if(!settled_){
            if(++frames_>36000)return SceneFramework::DocumentError("Sandbox MeshSectionsEntry residency timeout",Core::RuntimeResultCode::GameFailure);
            if(stats.pending||!stats.gpuAllocated||stats.meshes!=1||stats.materials!=3||stats.textures!=3||stats.claims!=1)return Core::RuntimeResult::Success();
            settled_=true;char text[192]{};
            std::snprintf(text,sizeof(text),"event=settled;meshes=%u;materials=%u;textures=%u;claims=%u;unusedResidency=0;gpu=%llu",
                stats.meshes,stats.materials,stats.textures,stats.claims,(unsigned long long)stats.gpuAllocated);
            return RecordDiagnostic("Sandbox.MeshSections",text,true);
        }
        if(!stats.pending&&(stats.meshes!=1||stats.materials!=3||stats.textures!=3))return SceneFramework::DocumentError("Sandbox MeshSectionsEntry leaked unused slot residency");
        return Core::RuntimeResult::Success();
    }
    bool settled_=false;unsigned frames_=0;
};
Core::Owned<GameFramework::PlayGame> CreateSandboxMeshSectionsGame(){return std::make_unique<SandboxMeshSectionsGame>();}

}
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry& registry){
    SceneFramework::WorldTypeCodec codec{"sandbox.saved_mover",1,&SavedMover::StaticClass(),DecodeMover,Dependencies,ConstructMover};
    auto r=registry.RegisterSceneObject();if(r)r=registry.RegisterBuiltinComponents();if(r)r=registry.Register(codec);return r?registry.RegisterComponent(ComponentCodec()):r;
}
Core::RuntimeResult CreateSandboxLevelStreamingApplication(const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    if(boot.resourceProbe&&boot.componentProbe)return SceneFramework::DocumentError("Resource and component probes are mutually exclusive",Core::RuntimeResultCode::InvalidArgument);
    // Level-root boot never borrows an authored World identity.
    if(boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&boot.world.IsValid())return SceneFramework::DocumentError("Mixed Level/World boot identity",Core::RuntimeResultCode::InvalidArgument);
    if(!boot.catalog)return SceneFramework::DocumentError("Sandbox immutable catalog missing",Core::RuntimeResultCode::InvalidArgument);
    SceneFramework::WorldTypeCodec codec{"sandbox.saved_mover",1,&SavedMover::StaticClass(),DecodeMover,Dependencies,ConstructMover};
    auto component=ComponentCodec();
    auto selected=boot;
    if(boot.componentProbe){
        if(boot.rootKind!=EngineRuntime::ContentRootKind::LevelDocument)return SceneFramework::DocumentError("Component probe requires Level-root composition",Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("52e884c6-8a87-4284-975e-d1cf8031f086",selected.level);
    }
    const auto meshSectionsId=ParseId("435840de-a068-4f83-b173-22f4af7622a7");
    const bool meshSectionsMode=!boot.componentProbe&&!boot.resourceProbe&&boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&selected.level==meshSectionsId;
    auto game=boot.componentProbe?CreateSandboxComponentProbeGame:boot.resourceProbe?CreateSandboxLevelStreamingProbeGame:meshSectionsMode?CreateSandboxMeshSectionsGame:CreateSandboxLevelStreamingGame;
    return SceneFramework::CreateLevelStreamingApplication(game,{},*boot.catalog,selected,&codec,1,&component,1,out);
}
}
