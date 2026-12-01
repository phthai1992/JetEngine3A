#include "GameFrameworkTestFixture.h"
#include "CookedFixtureSource.h"
#include "RenderSceneBuilder.h"
#include "TestFramework.h"
#include "LevelManagerTestFixture.h"
#include <thread>
namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
PlayLevel visibilityLevel;
JET_TEST(
    "Level visibility commits later preserves member flags updates lifecycle and selected viewpoint") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords content("Sandbox");
    ScriptScenario s;
    s.desc[0].updateEnabled = s.desc[1].updateEnabled = true;
    s.desc[1].visible = false;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            PlayVisual visual;
            JET_CHECK(state.world.StartupVisual(visual));
            JET_CHECK(object.SetVisual(visual));
            if (actor.index == 0) {
                visibilityLevel = object.GetLevel();
                JET_CHECK(state.world.SetViewpoint({state.refs[0]}));
            }
        }
        if (event == HookEvent::Stop)
            JET_CHECK(visibilityLevel.SetVisible(true).Code() ==
                      Core::RuntimeResultCode::InvalidTransition);
        return Core::RuntimeResult::Success();
    };
    s.onFrame = +[](ScriptScenario& state, float) {
        if (state.calls[0])
            JET_CHECK(visibilityLevel.SetVisible(state.calls[0] == 2));
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, {}, false, &bytes, &content.descriptor));
    auto* world = fixture.Host().Runtime().CurrentWorld();
    auto count = [&] {
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder builder(scene);
        builder.Begin();
        world->ExtractRenderScene(builder);
        return scene.items.size();
    };
    JET_CHECK(count() == 1);
    s.calls[0] = 1;
    JET_CHECK(fixture.Host().Tick(.1));
    JET_CHECK(count() == 1); // Receipt cannot alter this frame's extraction.
    JET_CHECK(fixture.Host().Tick(.1));
    JET_CHECK(count() == 0);
    auto before = s.counters[0].updates;
    JET_CHECK(fixture.Host().Tick(.1));
    JET_CHECK(s.counters[0].updates == before + 1 &&
              s.counters[1].updates == s.counters[0].updates);
    s.calls[0] = 2;
    JET_CHECK(fixture.Host().Tick(.1));
    JET_CHECK(count() == 0);
    JET_CHECK(fixture.Host().Tick(.1));
    JET_CHECK(count() == 1);
    JET_CHECK(s.counters[0].starts == 1 && s.counters[1].starts == 1 && s.counters[0].stops == 0 &&
              s.counters[1].stops == 0);
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(fixture.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    (void)fixture.Host().RenderFrame();
    JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount() == 1);
    JET_CHECK(visibilityLevel.SetVisible(false).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    std::thread other([&] { code = visibilityLevel.SetVisible(false).Code(); });
    other.join();
    JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(fixture.Close());
    JET_CHECK(visibilityLevel.SetVisible(false).Code() == Core::RuntimeResultCode::Cancelled);
}
JET_TEST(
    "AssetId manager gates a dynamic Level without rewriting member visibility or stopping either member") {
    ManagerProbe probe;
    probe.visualPair = true;
    probe.action =
        +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage, Asset::AssetId) {
            if (stage == ManagerPhase::Stop || stage == ManagerPhase::Release ||
                stage == ManagerPhase::Closing) {
                JET_CHECK(!levels.SetLevelVisible(ManagerAsset(5), true));
                return Core::RuntimeResult::Success();
            }
            if (stage != ManagerPhase::Frame)
                return Core::RuntimeResult::Success();
            if (p.phase == 0) {
                auto r = levels.LoadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.load = r.operation;
                ++p.phase;
            } else if (p.phase == 2 || p.phase == 4) {
                JET_CHECK(levels.SetLevelVisible(ManagerAsset(5), p.phase == 4));
                p.retained = levels;
                ++p.phase;
            }
            return Core::RuntimeResult::Success();
        };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(probe));
    fixture.Ready();
    for (unsigned i = 0; i < 8 && !probe.visibleMember.IsValid(); ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(probe.visibleMember.IsValid() && probe.hiddenMember.IsValid());
    auto* world = fixture.runtime->CurrentWorld();
    const auto identity = world->Id();
    auto count = [&] {
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder builder(scene);
        builder.Begin();
        world->ExtractRenderScene(builder);
        return scene.items.size();
    };
    JET_CHECK(count() == 1 && probe.populates[5] == 1);
    probe.phase = 2;
    JET_CHECK(fixture.Tick() && probe.phase == 3 && count() == 1);
    JET_CHECK(fixture.Tick() && count() == 0);
    const auto updates = probe.updates[5];
    for (unsigned i = 0; i < 12; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(probe.updates[5] == updates + 24 && count() == 0 && probe.stops[5] == 0 &&
              probe.releases[5] == 0);
    JET_CHECK(probe.retained.SetLevelVisible(ManagerAsset(5), true).Code() ==
              Core::RuntimeResultCode::Cancelled);
    probe.phase = 4;
    JET_CHECK(fixture.Tick() && probe.phase == 5 && count() == 0);
    JET_CHECK(fixture.Tick() && count() == 1);
    JET_CHECK(world->Id() == identity && probe.populates[5] == 1 &&
              fixture.runtime->Objects().Resolve(probe.hiddenMember.Object()));
    JET_CHECK(fixture.runtime->FinalizeShutdown());
    JET_CHECK(probe.stops[5] == 2 && probe.releases[5] == 2);
}
}
