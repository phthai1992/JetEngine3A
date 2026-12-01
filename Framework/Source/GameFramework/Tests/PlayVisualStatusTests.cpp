#include "GameFrameworkTestFixture.h"
#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "PlayComponentTestFixture.h"
#include "StaticMeshComponent.h"
#include <limits>

namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
JET_TEST("US3 empty visuals remain logical None without a display or lifecycle restart") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        if (event == HookEvent::Prepare || event == HookEvent::Update)
            return object.GetVisualStatus(actor.scenario->visualStatus[0]);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::None && s.counters[0].starts == 1 &&
              s.counters[0].updates == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 qualified synthetic visual loading Ready failure and unavailable states do not alter lifetime") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            auto result = object.GetWorld().StartupVisual(state.visual);
            if (!result)
                return result;
            return object.SetVisual(state.visual);
        }
        if (event == HookEvent::Update)
            return object.GetVisualStatus(state.visualStatus[0]);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::Loading;
    fixture.visuals.observation.deviceEpoch = 1;
    fixture.visuals.observation.surfaceGeneration = 1;
    JET_CHECK(OpenScript(fixture, s, {}, true, &bytes, &project.descriptor));
    const auto before = fixture.Host().Runtime().AssetStats();
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::Loading);
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::Ready;
    fixture.visuals.observation.frame = 8;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::Ready && s.visualStatus[0].frame == 8);
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::Failed;
    fixture.visuals.observation.code = Core::RuntimeResultCode::IoFailure;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::Failed &&
              s.visualStatus[0].code == Core::RuntimeResultCode::IoFailure);
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::Unavailable;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::Unavailable);
    JET_CHECK(s.counters[0].prepares == 1 && s.counters[0].starts == 1 &&
              s.counters[0].updates == 4 && s.counters[0].stops == 0);
    const auto after = fixture.Host().Runtime().AssetStats();
    JET_CHECK(before.demands == after.demands && before.requests == after.requests);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 hidden unobserved content and clear visual do not request residency or restart gameplay") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("FixtureAlt");
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.desc[0].visible = false;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            auto result = object.GetWorld().StartupVisual(state.visual);
            if (!result)
                return result;
            return object.SetVisual(state.visual);
        }
        if (event == HookEvent::Update) {
            if (state.counters[0].updates == 2) {
                auto result = object.ClearVisual();
                if (!result)
                    return result;
            }
            return object.GetVisualStatus(state.visualStatus[0]);
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::NotRequested;
    JET_CHECK(OpenScript(fixture, s, {}, true, &bytes, &project.descriptor));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::NotRequested);
    const auto calls = fixture.visuals.calls;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::None && fixture.visuals.calls == calls);
    JET_CHECK(s.counters[0].starts == 1 && s.counters[0].updates == 2 && s.counters[0].stops == 0);
    JET_CHECK(fixture.Close());
}
JET_TEST("US3 selected viewpoint placement and parameters reject invalid changes atomically") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare)
            return state.world.SetViewpoint({state.refs[0]});
        if (event == HookEvent::Update) {
            auto prior = Math::Transform::Identity();
            auto read = object.GetTransform(prior);
            if (!read)
                return read;
            auto invalid = prior;
            invalid.scale = Math::Vec3(0, 1, 1);
            auto singular = object.SetTransform(invalid);
            invalid = prior;
            invalid.rotation = Math::Quaternion(0, 0, 0, 0);
            auto quaternion = object.SetTransform(invalid);
            invalid = prior;
            invalid.translation = Math::Vec3(std::numeric_limits<float>::infinity(), 0, 0);
            auto finite = object.SetTransform(invalid);
            PlayViewpoint bad{state.refs[0]};
            bad.nearPlane = 10;
            bad.farPlane = 1;
            auto projection = state.world.SetViewpoint(bad);
            auto after = Math::Transform::Identity();
            read = object.GetTransform(after);
            if (!read)
                return read;
            state.flags[0] = !singular && !quaternion && !finite && !projection &&
                             static_cast<float>(after.scale.x) == 1 &&
                             static_cast<float>(after.translation.x) == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0]);
    JET_CHECK(fixture.Close());
}
JET_TEST("US3 finite unit quaternion and composed matrix checks preserve accepted placement") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        if (event != HookEvent::Update)
            return Core::RuntimeResult::Success();
        auto local = Math::Transform::Identity();
        local.translation = Math::Vec3(3, 4, 5);
        auto accepted = object.SetTransform(local);
        if (!accepted)
            return accepted;
        auto invalid = local;
        invalid.translation = Math::Vec3(std::numeric_limits<float>::quiet_NaN(), 4, 5);
        auto finite = object.SetTransform(invalid);
        invalid = local;
        invalid.rotation = Math::Quaternion(0, 0, 0, 0);
        auto unit = object.SetTransform(invalid);
        invalid = local;
        invalid.rotation = Math::Quaternion(0.70712f, 0, 0, 0.70712f);
        invalid.scale = Math::Vec3(std::numeric_limits<float>::max());
        auto matrix = object.SetTransform(invalid);
        auto after = Math::Transform::Identity();
        auto read = object.GetTransform(after);
        if (!read)
            return read;
        actor.scenario->flags[0] = !finite && !unit && !matrix &&
                                   static_cast<float>(after.translation.x) == 3 &&
                                   static_cast<float>(after.scale.x) == 1;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0]);
    JET_CHECK(fixture.Close());
}
JET_TEST("US3 headless selected visuals are unavailable without allocating per-object demands") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            auto result = state.world.StartupVisual(state.visual);
            if (!result)
                return result;
            return object.SetVisual(state.visual);
        }
        if (event == HookEvent::Update)
            return object.GetVisualStatus(state.visualStatus[0]);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, {}, false, &bytes, &project.descriptor));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.visualStatus[0].state == PlayVisualState::Unavailable);
    JET_CHECK(fixture.Host().Runtime().AssetStats().demands == 0 &&
              fixture.Host().Runtime().AssetStats().scopes == 2);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 wrong visual kinds and mismatched observation identity leave accepted values unchanged") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            auto result = state.world.StartupVisual(state.visual);
            if (!result)
                return result;
            return object.SetVisual(state.visual);
        }
        if (event == HookEvent::Update) {
            auto rejected = object.SetVisual({state.visual.material, state.visual.mesh});
            state.flags[0] =
                !rejected && rejected.Code() == Core::RuntimeResultCode::InvalidArgument;
            PlayVisualStatus out;
            out.frame = 77;
            auto observed = object.GetVisualStatus(out);
            if (state.counters[0].updates == 1)
                state.flags[1] = !observed &&
                                 observed.Code() == Core::RuntimeResultCode::DataInvalid &&
                                 out.frame == 77;
            else
                state.flags[2] = observed && out.state == PlayVisualState::Ready;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    fixture.visuals.stampIdentity = false;
    fixture.visuals.observation.state = EngineRuntime::GameVisualState::Ready;
    fixture.visuals.observation.deviceEpoch = 1;
    fixture.visuals.observation.surfaceGeneration = 1;
    JET_CHECK(OpenScript(fixture, s, {}, true, &bytes, &project.descriptor));
    JET_CHECK(fixture.Host().Tick(0.1));
    fixture.visuals.stampIdentity = true;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
    JET_CHECK(fixture.visuals.lastQuery.mesh == s.visual.mesh &&
              fixture.visuals.lastQuery.material == s.visual.material);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 visibility restores native content and removal of the selected viewpoint produces an empty view") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ScriptScenario s;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            if (actor.index == 0)
                return state.world.SetViewpoint({state.refs[0]});
            auto result = state.world.StartupVisual(state.visual);
            if (!result)
                return result;
            return object.SetVisual(state.visual);
        }
        if (event == HookEvent::Update && actor.index == 1) {
            if (state.calls[0] < 2)
                return object.SetVisible(state.calls[0] == 1);
            return state.world.RequestDestroy(state.refs[0]).result;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, {}, false, &bytes, &project.descriptor));
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    fixture.Host().Graphics().submitStatus = RenderBackend::SubmitStatus::Submitted;
    JET_CHECK(fixture.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    // NullGraphics intentionally rejects content upload. Extraction still proves
    // full logical submission; this is not a physical rendering/Ready claim.
    JET_CHECK(!fixture.Host().RenderFrame());
    JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount() == 1);
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(fixture.Host().RenderFrame());
    JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount() == 0);
    s.calls[0] = 1;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(!fixture.Host().RenderFrame());
    JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount() == 1);
    s.calls[0] = 2;
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(fixture.Host().RenderFrame());
    JET_CHECK(fixture.Host().Runtime().LastExtractedItemCount() == 0);
    JET_CHECK(s.counters[0].stops == 1 && s.counters[1].stops == 0 && s.counters[1].updates == 3);
    JET_CHECK(fixture.Close());
}
JET_TEST("US3 visual tuple capacity rejects before the gameplay constructor") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].visual = {project.descriptor.files[0].payload.id,
                        project.descriptor.files[2].payload.id};
    PlayLimits limits;
    limits.maxVisualTuples = 0;
    GameFrameworkFixture fixture;
    auto result = OpenScript(fixture, s, limits, false, &bytes, &project.descriptor);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
              s.counters[0].constructors == 0 && s.counters[0].count == 0);
}
JET_TEST(
    "Mesh visual observations reuse the Level scope and qualify display readiness independently of component Ready") {
    using A = Detail::PlayComponentTestAccess;
    using namespace Detail;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<StaticMeshComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario&) {
        for (unsigned i = 0; i < 4; ++i) {
            const auto key = std::string("part_") + std::to_string(i);
            auto made = b.AddComponent<StaticMeshComponent>({key});
            if (!made)
                return made.result;
        }
        return Core::RuntimeResult::Success();
    };
    componentSeed = &s;
    GameFrameworkFixture f;
    JET_CHECK(f.Open(&MakeComponentGame, {}, true, &bytes, &project.descriptor));
    auto& w = A::State(*s.receiver);
    const auto before = f.Host().Runtime().AssetStats();
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayVisual visual;
        JET_CHECK(s.world.StartupVisual(visual) && s.receiver->SetVisual(visual));
        std::array<PlayComponentRef, 4> refs{};
        JET_CHECK(s.receiver->FindComponents<StaticMeshComponent>(refs.data(), refs.size()));
        PlayVisualStatus legacy;
        f.visuals.observation.state = EngineRuntime::GameVisualState::Loading;
        JET_CHECK(s.receiver->GetVisualStatus(legacy));
        const auto ownerQuery = f.visuals.lastQuery;
        for (auto ref : refs) {
            auto found = s.receiver->FindComponent<StaticMeshComponent>(ref);
            JET_CHECK(found.state == PlayReferenceState::Ready && found.borrow);
            JET_CHECK(found.borrow.Use([&](StaticMeshComponent& m) {
                JET_CHECK(m.SetVisual(visual));
                PlayVisualStatus out;
                JET_CHECK(m.GetVisualStatus(out) && out.state == PlayVisualState::Loading);
                JET_CHECK(f.visuals.lastQuery.sceneScope.domain == ownerQuery.sceneScope.domain &&
                          f.visuals.lastQuery.sceneScope.index == ownerQuery.sceneScope.index &&
                          f.visuals.lastQuery.sceneScope.generation ==
                              ownerQuery.sceneScope.generation);
                f.visuals.observation.state = EngineRuntime::GameVisualState::Ready;
                f.visuals.observation.deviceEpoch = 2;
                f.visuals.observation.surfaceGeneration = 3;
                JET_CHECK(m.GetVisualStatus(out) && out.state == PlayVisualState::Ready &&
                          out.deviceEpoch == 2 && out.surfaceGeneration == 3);
                f.visuals.stampIdentity = false;
                out.frame = 77;
                JET_CHECK(m.GetVisualStatus(out).Code() == Core::RuntimeResultCode::DataInvalid &&
                          out.frame == 77);
                f.visuals.stampIdentity = true;
                f.visuals.observation.surfaceGeneration = 0;
                JET_CHECK(m.GetVisualStatus(out).Code() == Core::RuntimeResultCode::DataInvalid &&
                          out.frame == 77);
                f.visuals.observation.state = EngineRuntime::GameVisualState::Unavailable;
                JET_CHECK(m.GetVisualStatus(out) && out.state == PlayVisualState::Unavailable);
                f.visuals.observation.state = EngineRuntime::GameVisualState::Failed;
                f.visuals.observation.code = Core::RuntimeResultCode::IoFailure;
                JET_CHECK(m.GetVisualStatus(out) && out.state == PlayVisualState::Failed &&
                          out.code == Core::RuntimeResultCode::IoFailure);
                f.visuals.observation.state = EngineRuntime::GameVisualState::Loading;
                return Core::RuntimeResult::Success();
            }));
        }
        const auto after = f.Host().Runtime().AssetStats();
        JET_CHECK(before.scopes == after.scopes && before.demands == after.demands &&
                  before.requests == after.requests);
    }
    JET_CHECK(f.Close());
}
}
