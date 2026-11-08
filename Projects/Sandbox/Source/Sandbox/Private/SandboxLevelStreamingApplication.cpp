#include "SandboxComponents.h"
#include <cmath>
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
    auto game=boot.componentProbe?CreateSandboxComponentProbeGame:boot.resourceProbe?CreateSandboxLevelStreamingProbeGame:CreateSandboxLevelStreamingGame;
    return SceneFramework::CreateLevelStreamingApplication(game,{},*boot.catalog,selected,&codec,1,&component,1,out);
}
}
