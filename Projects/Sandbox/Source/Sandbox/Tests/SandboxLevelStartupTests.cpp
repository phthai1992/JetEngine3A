#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include <vector>
#include <cmath>
#include "RenderSceneBuilder.h"
namespace {
using namespace JetEngine;
struct SandboxSavedWitness final:EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> events;
    void Record(const char* stage,const char* text)noexcept override{try{events.push_back(std::string(stage?stage:"")+";"+(text?text:""));}catch(...) {}}
    unsigned Count(const char* fragment)const{unsigned n=0;for(auto& e:events)if(e.find(fragment)!=std::string::npos)++n;return n;}
};
JET_TEST("Sandbox starts saved Common and RoomA and selects included alternate without a procedural fallback") {
    for(const auto* selection:{"Default","Alternate"}){
        Tests::FixtureLevelRecords content("Sandbox",selection);Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot,source));
        Tests::CookedFixtureSource bytes;Tests::NullGraphicsDevice graphics;SandboxSavedWitness witness;
        EngineRuntime::EngineRuntime runtime(graphics,*source,16000,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor,{},&witness);
        JET_CHECK(runtime.Initialize({}));JET_CHECK(!runtime.CurrentWorld());
        for(unsigned frame=0;frame<128&&runtime.GetStartupStatus().state==EngineRuntime::StartupState::Preparing;++frame)JET_CHECK(runtime.Tick(0,{}));
        JET_CHECK(runtime.GetStartupStatus().state==EngineRuntime::StartupState::Ready);JET_CHECK(runtime.CurrentWorld());
        JET_CHECK(runtime.CurrentWorld()->AliveEntityCount()==(std::string(selection)=="Default"?2:1));
        JET_CHECK(witness.Count("Sandbox.Saved.Ready;persistent")==1);
        JET_CHECK(witness.Count(std::string(selection)=="Default"?"Sandbox.Saved.Ready;room_a":"Sandbox.Saved.Ready;room_b")==1);
        GraphicsRHI::RenderSurfaceDesc surface;surface.width=640;surface.height=480;surface.generation=1;JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,surface));JET_CHECK(runtime.RenderFrame());
        JET_CHECK(runtime.LastExtractedItemCount()==(std::string(selection)=="Default"?1:0));
        JET_CHECK(runtime.Tick(.02,{}));
        if(std::string(selection)=="Default"){RenderCore::RenderScene scene;RenderCore::RenderSceneBuilder builder(scene);builder.Begin();runtime.CurrentWorld()->ExtractRenderScene(builder);JET_CHECK(scene.items.size()==1);JET_CHECK(std::abs(static_cast<float>(scene.items[0].world.getElem(3,2))-3.0f)<.00001f);JET_CHECK(std::abs(static_cast<float>(scene.items[0].world.getElem(3,0))-.015f)<.00001f);}
        JET_CHECK(runtime.FinalizeShutdown());JET_CHECK(runtime.Objects().AliveCount()==0);
    }
}
JET_TEST("Sandbox missing configured World fails worldless before object construction") {
    Tests::FixtureLevelRecords content("Sandbox");content.boot.world.bytes[0]^=0x80;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot,source));Tests::CookedFixtureSource bytes;Tests::NullGraphicsDevice graphics;
    EngineRuntime::EngineRuntime runtime(graphics,*source,16001,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor);JET_CHECK(runtime.Initialize({}));
    for(unsigned i=0;i<8;++i)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(!runtime.CurrentWorld());JET_CHECK(runtime.GetStartupStatus().state==EngineRuntime::StartupState::Failed);JET_CHECK(runtime.Objects().AliveCount()==0);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Sandbox real codec rejects bad constructor configuration before any initial population") {
    Tests::FixtureLevelRecords content("Sandbox","Default","InvalidConfig");Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot,source));Tests::CookedFixtureSource bytes;Tests::NullGraphicsDevice graphics;SandboxSavedWitness witness;
    EngineRuntime::EngineRuntime runtime(graphics,*source,16002,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor,{},&witness);JET_CHECK(runtime.Initialize({}));
    for(unsigned i=0;i<128&&runtime.GetStartupStatus().state==EngineRuntime::StartupState::Preparing;++i)JET_CHECK(runtime.Tick(0,{}));
    JET_CHECK(runtime.GetStartupStatus().state==EngineRuntime::StartupState::Failed);JET_CHECK(runtime.GetStartupStatus().code==Core::RuntimeResultCode::DataInvalid);JET_CHECK(!runtime.CurrentWorld()&&runtime.Objects().AliveCount()==0);JET_CHECK(witness.Count("Sandbox.Saved.Setup")==0);
    for(unsigned i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.FinalizeShutdown());
}

}
