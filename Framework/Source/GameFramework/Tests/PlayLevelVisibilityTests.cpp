#include "GameFrameworkTestFixture.h"
#include "CookedFixtureSource.h"
#include "RenderSceneBuilder.h"
#include "TestFramework.h"
#include <thread>
namespace {
using namespace JetEngine;using namespace GameFramework;using namespace GameFramework::Tests;
PlayLevel visibilityLevel;
JET_TEST("Level visibility commits later preserves member flags updates lifecycle and selected viewpoint") {
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords content("Sandbox");ScriptScenario s;
    s.desc[0].updateEnabled=s.desc[1].updateEnabled=true;s.desc[1].visible=false;
    s.onHook=+[](CountedPlayObject& object,HookEvent event,float,ScriptActor& actor){
        auto& state=*actor.scenario;
        if(event==HookEvent::Prepare){PlayVisual visual;JET_CHECK(state.world.StartupVisual(visual));JET_CHECK(object.SetVisual(visual));if(actor.index==0){visibilityLevel=object.GetLevel();JET_CHECK(state.world.SetViewpoint({state.refs[0]}));}}
        if(event==HookEvent::Stop)JET_CHECK(visibilityLevel.SetVisible(true).Code()==Core::RuntimeResultCode::InvalidTransition);
        return Core::RuntimeResult::Success();};
    s.onFrame=+[](ScriptScenario& state,float){if(state.calls[0])JET_CHECK(visibilityLevel.SetVisible(state.calls[0]==2));return Core::RuntimeResult::Success();};
    GameFrameworkFixture fixture;JET_CHECK(OpenScript(fixture,s,{},false,&bytes,&content.descriptor));auto* world=fixture.Host().Runtime().CurrentWorld();
    auto count=[&]{RenderCore::RenderScene scene;RenderCore::RenderSceneBuilder builder(scene);builder.Begin();world->ExtractRenderScene(builder);return scene.items.size();};
    JET_CHECK(count()==1);s.calls[0]=1;JET_CHECK(fixture.Host().Tick(.1));JET_CHECK(count()==1); // Receipt cannot alter this frame's extraction.
    JET_CHECK(fixture.Host().Tick(.1));JET_CHECK(count()==0);auto before=s.counters[0].updates;JET_CHECK(fixture.Host().Tick(.1));JET_CHECK(s.counters[0].updates==before+1&&s.counters[1].updates==s.counters[0].updates);
    s.calls[0]=2;JET_CHECK(fixture.Host().Tick(.1));JET_CHECK(count()==0);JET_CHECK(fixture.Host().Tick(.1));JET_CHECK(count()==1);
    JET_CHECK(s.counters[0].starts==1&&s.counters[1].starts==1&&s.counters[0].stops==0&&s.counters[1].stops==0);
    GraphicsRHI::RenderSurfaceDesc surface;surface.width=640;surface.height=480;surface.generation=1;JET_CHECK(fixture.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad,surface));
    (void)fixture.Host().RenderFrame();JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount()==1);
    JET_CHECK(visibilityLevel.SetVisible(false).Code()==Core::RuntimeResultCode::InvalidTransition);
    Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;std::thread other([&]{code=visibilityLevel.SetVisible(false).Code();});other.join();JET_CHECK(code==Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(fixture.Close());JET_CHECK(visibilityLevel.SetVisible(false).Code()==Core::RuntimeResultCode::Cancelled);
}
}
