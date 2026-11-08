#include "ContentValidationComponents.h"
#include <cmath>
#include "ContentValidationLevelStreamingApplication.h"
#include "Host/LevelStreamingApplication.h"
namespace JetEngine::ContentValidation {
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingProbeGame();
Core::Owned<GameFramework::PlayGame> CreateContentValidationComponentProbeGame();
namespace {
struct MarkerConfig {std::int64_t code=0;};
class SavedMarker final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(SavedMarker,GameFramework::PlayObject)
public:explicit SavedMarker(const MarkerConfig& config):code_(config.code){}
private:
    Core::RuntimeResult OnPrepare()override{return GetTransform(initial_);}
    Core::RuntimeResult OnUpdate(float)override{++updates_;checksum_^=static_cast<std::uint64_t>(code_);return Core::RuntimeResult::Success();}
    std::int64_t code_=0;std::uint32_t updates_=0;std::uint64_t checksum_=0;Math::Transform initial_=Math::Transform::identity();
};
JET_OBJECT_IMPL_NO_FACTORY(SavedMarker,GameFramework::PlayObject)
Core::RuntimeResult DecodeMarker(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){std::int64_t code=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("code").Integer(code)||code<0||code>100)return SceneFramework::DocumentError("validation.saved_marker code");MarkerConfig* config=nullptr;auto r=context.Create(config,MarkerConfig{code});if(r)out=config;return r;}
Core::RuntimeResult Dependencies(SceneFramework::WorldValue,const void*,SceneFramework::CodecDependencies& out){out={};return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult Construct(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void* config){return level.Create<SavedMarker>(spawn,*static_cast<const MarkerConfig*>(config));}

Core::RuntimeResult DecodeComponent(SceneFramework::WorldValue data,SceneFramework::PlanDecodeContext& context,const void*& out){double value=0;if(data.Kind()!=SceneFramework::WorldValueKind::Table||data.Size()!=1||!data.Get("seconds").Number(value)||!std::isfinite(value)||value<=0||value>60||static_cast<float>(value)<=0)return SceneFramework::DocumentError("validation.lifetime seconds");float* settings=nullptr;auto r=context.Create(settings,static_cast<float>(value));if(r)out=settings;return r;}
GameFramework::PlayComponentCreateResult ConstructComponent(GameFramework::ComponentBuilder& builder,const GameFramework::ComponentSpawnDesc& spawn,const void* config){return builder.AddComponent<ValidationLifetimeComponent>(spawn,*static_cast<const float*>(config));}
SceneFramework::ComponentTypeCodec ComponentCodec(){return {"validation.lifetime",1,&ValidationLifetimeComponent::StaticClass(),DecodeComponent,Dependencies,ConstructComponent};}

}
Core::RuntimeResult RegisterContentValidationContentTypes(SceneFramework::WorldTypeRegistry& registry){
    SceneFramework::WorldTypeCodec codec{"validation.saved_marker",1,&SavedMarker::StaticClass(),DecodeMarker,Dependencies,Construct};
    auto r=registry.RegisterSceneObject();if(r)r=registry.RegisterBuiltinComponents();if(r)r=registry.Register(codec);return r?registry.RegisterComponent(ComponentCodec()):r;
}
Core::RuntimeResult CreateContentValidationLevelStreamingApplication(const EngineRuntime::SourceBootOptions& boot,Core::Owned<EngineRuntime::IGameInstanceSource>& out){
    if(boot.resourceProbe&&boot.componentProbe)return SceneFramework::DocumentError("Resource and component probes are mutually exclusive",Core::RuntimeResultCode::InvalidArgument);
    // Level-root boot never borrows an authored World identity.
    if(boot.rootKind==EngineRuntime::ContentRootKind::LevelDocument&&boot.world.IsValid())return SceneFramework::DocumentError("Mixed Level/World boot identity",Core::RuntimeResultCode::InvalidArgument);
    if(!boot.catalog)return SceneFramework::DocumentError("ContentValidation immutable catalog missing",Core::RuntimeResultCode::InvalidArgument);
    SceneFramework::WorldTypeCodec codec{"validation.saved_marker",1,&SavedMarker::StaticClass(),DecodeMarker,Dependencies,Construct};
    auto component=ComponentCodec();
    auto selected=boot;
    if(boot.componentProbe){
        if(boot.rootKind!=EngineRuntime::ContentRootKind::LevelDocument)return SceneFramework::DocumentError("Component probe requires Level-root composition",Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("7efbcc78-19ef-4b57-a1b2-6bb13578f087",selected.level);
    }
    auto game=boot.componentProbe?CreateContentValidationComponentProbeGame:boot.resourceProbe?CreateContentValidationLevelStreamingProbeGame:CreateContentValidationLevelStreamingGame;
    return SceneFramework::CreateLevelStreamingApplication(game,{},*boot.catalog,selected,&codec,1,&component,1,out);
}
}
