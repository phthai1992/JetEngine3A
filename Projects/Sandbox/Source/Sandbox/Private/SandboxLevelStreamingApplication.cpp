#include "SandboxLevelStreamingApplication.h"
#include "Host/LevelStreamingApplication.h"
#include <cmath>
namespace JetEngine::Sandbox {
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingProbeGame();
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

}
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry& registry){
    SceneFramework::WorldTypeCodec codec{"sandbox.saved_mover",1,&SavedMover::StaticClass(),DecodeMover,Dependencies,ConstructMover};
    auto r=registry.RegisterSceneObject();return r?registry.Register(codec):r;
}
Core::RuntimeResult CreateSandboxLevelStreamingApplication(const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    // Level-root boot never borrows an authored World identity.
    if(boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&boot.world.IsValid())return SceneFramework::DocumentError("Mixed Level/World boot identity",Core::RuntimeResultCode::InvalidArgument);
    if(!boot.catalog)return SceneFramework::DocumentError("Sandbox immutable catalog missing",Core::RuntimeResultCode::InvalidArgument);
    SceneFramework::WorldTypeCodec codec{"sandbox.saved_mover",1,&SavedMover::StaticClass(),DecodeMover,Dependencies,ConstructMover};
    return SceneFramework::CreateLevelStreamingApplication(boot.resourceProbe?CreateSandboxLevelStreamingProbeGame:CreateSandboxLevelStreamingGame,{},*boot.catalog,boot,&codec,1,out);
}
}
