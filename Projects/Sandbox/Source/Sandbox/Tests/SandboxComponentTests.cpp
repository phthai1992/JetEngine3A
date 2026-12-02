#include "RuntimeDiagnostic.h"
#include "../Private/SandboxComponents.h"
#include "Host/PlayApplication.h"
#include "PlayGame.h"
#include "HeadlessHost.h"
#include "LevelStartupFixture.h"
#include "ResidencyTestBackend.h"
#include "TestFramework.h"
#include "ReloadReason.h"
#include <climits>
#include <string>
#include <vector>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace
using namespace JetEngine;
using namespace GameFramework;
using namespace Sandbox;
namespace {
int maximum = 100;
unsigned visits = 0;
class HealthSettingsOwner final : public PlayObject {
    JET_OBJECT_BODY(HealthSettingsOwner, PlayObject)
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ComponentSpawnDesc d;
        d.key = "health";
        return b.AddComponent<SandboxHealthComponent>(d, maximum).result;
    }
};
JET_OBJECT_IMPL(HealthSettingsOwner, PlayObject)
class HealthGame final : public PlayGame {
    PlayObjectRef player{}, destructible{};
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
        auto r = RegisterSandboxComponents(t);
        return r ? t.Register<HealthSettingsOwner>() : r;
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld w) override {
        auto a = w.Create<SandboxPlayer>({});
        player = a.object;
        if (!a)
            return a.result;
        auto b = w.Create<SandboxDestructible>({});
        destructible = b.object;
        if (!b)
            return b.result;
        return w.Create<HealthSettingsOwner>({}).result;
    }
    Core::RuntimeResult OnFrame(float) override {
        for (auto ref : {player, destructible}) {
            auto o = GetWorld().Find<PlayObject>(ref);
            if (!o || !o.borrow)
                return o.result;
            auto r = o.borrow.Use([](PlayObject& owner) {
                auto c = owner.FindComponentByKey<SandboxHealthComponent>("health");
                JET_CHECK(c && c.borrow);
                return c.borrow.Use([](SandboxHealthComponent& health) {
                    JET_CHECK(health.Current() == health.Maximum());
                    health.ApplyDamage(-1);
                    JET_CHECK(health.Current() == health.Maximum());
                    health.ApplyDamage(INT_MAX);
                    JET_CHECK(health.Current() == 0);
                    ++visits;
                    return Core::RuntimeResult::Success();
                });
            });
            if (!r)
                return r;
        }
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeHealth() {
    return std::make_unique<HealthGame>();
}
struct HealthLifecycleState {
    std::array<PlayObjectRef, 2> owners{};
    std::array<PlayComponentRef, 2> members{}, roots{};
    unsigned frames = 0;
    bool remove = false;
};
HealthLifecycleState* healthLifecycle = nullptr;
class HealthLifecycleGame final : public PlayGame {
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
        return RegisterSandboxComponents(t);
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld w) override {
        auto a = w.Create<SandboxPlayer>({});
        if (!a)
            return a.result;
        auto b = w.Create<SandboxDestructible>({});
        healthLifecycle->owners = {a.object, b.object};
        return b.result;
    }
    Core::RuntimeResult OnFrame(float) override {
        auto& s = *healthLifecycle;
        ++s.frames;
        for (unsigned i = 0; i < 2; ++i) {
            if (s.remove && i == 0) {
                auto r = GetWorld().RequestDestroy(s.owners[i]);
                if (!r)
                    return r.result;
                continue;
            }
            auto owner = GetWorld().Find<PlayObject>(s.owners[i]);
            JET_CHECK(owner.borrow);
            JET_CHECK(owner.borrow.Use([&](PlayObject& o) {
                auto c = o.FindComponentByKey<SandboxHealthComponent>("health");
                JET_CHECK(c.borrow);
                if (!s.members[i].IsValid()) {
                    s.members[i] = c.component;
                    s.roots[i] = o.GetRootComponent();
                } else
                    JET_CHECK(s.members[i] == c.component && s.roots[i] == o.GetRootComponent());
                return c.borrow.Use([&](SandboxHealthComponent& health) {
                    if (s.frames == 1)
                        health.ApplyDamage(7);
                    JET_CHECK(health.Current() == health.Maximum() - 7);
                    return Core::RuntimeResult::Success();
                });
            }));
        }
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeHealthLifecycle() {
    return std::make_unique<HealthLifecycleGame>();
}
struct HealthMutationState {
    std::array<PlayObjectRef, 2> owners{};
    std::array<PlayComponentRef, 2> members{}, previous{};
    unsigned step = 0, cycles = 0;
};
HealthMutationState* mutation = nullptr;
class HealthMutationGame final : public PlayGame {
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
        return RegisterSandboxComponents(t);
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld w) override {
        auto a = w.Create<SandboxPlayer>({});
        if (!a)
            return a.result;
        auto b = w.Create<SandboxDestructible>({});
        mutation->owners = {a.object, b.object};
        return b.result;
    }
    Core::RuntimeResult OnFrame(float) override {
        auto& s = *mutation;
        for (unsigned i = 0; i < 2; ++i) {
            auto owner = GetWorld().Find<PlayObject>(s.owners[i]);
            JET_CHECK(owner.borrow);
            JET_CHECK(owner.borrow.Use([&](PlayObject& o) {
                auto health = o.FindComponentByKey<SandboxHealthComponent>("health");
                JET_CHECK(health.borrow);
                JET_CHECK(health.borrow.Use([&](SandboxHealthComponent& c) {
                    JET_CHECK(c.Maximum() == (i ? 250 : 100));
                    return Core::RuntimeResult::Success();
                }));
                if (s.step == 0) {
                    if (s.previous[i].IsValid())
                        JET_CHECK(o.InspectComponent(s.previous[i]).state ==
                                  PlayReferenceState::Expired);
                    ComponentSpawnDesc d;
                    d.key = "event_health";
                    auto made = o.AddComponent<SandboxHealthComponent>(d, 17);
                    JET_CHECK(made && made.component != s.previous[i]);
                    s.members[i] = made.component;
                    JET_CHECK(o.InspectComponent(made.component).state ==
                              PlayReferenceState::Pending);
                    JET_CHECK(!o.AddComponent<SandboxHealthComponent>(d, 17));
                } else if (s.step == 1) {
                    auto c = o.FindComponent<SandboxHealthComponent>(s.members[i]);
                    JET_CHECK(c.borrow);
                    JET_CHECK(c.borrow.Use([](SandboxHealthComponent& h) {
                        JET_CHECK(h.Current() == 17);
                        h.ApplyDamage(7);
                        JET_CHECK(h.Current() == 10);
                        h.ApplyDamage(-9);
                        JET_CHECK(h.Current() == 10);
                        h.ApplyDamage(INT_MAX);
                        JET_CHECK(h.Current() == 0);
                        return Core::RuntimeResult::Success();
                    }));
                    JET_CHECK(o.RequestRemoveComponent(s.members[i]));
                    JET_CHECK(o.InspectComponent(s.members[i]).state == PlayReferenceState::Ending);
                    JET_CHECK(!c.borrow.Use(
                        [](SandboxHealthComponent&) { return Core::RuntimeResult::Success(); }));
                    ComponentSpawnDesc d;
                    d.key = "event_health";
                    JET_CHECK(!o.AddComponent<SandboxHealthComponent>(d));
                } else if (s.step == 3) {
                    ComponentSpawnDesc d;
                    d.key = "over_limit";
                    auto made = o.AddComponent<SandboxHealthComponent>(d);
                    JET_CHECK(!made &&
                              made.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
                    PlayComponentRef refs[2];
                    auto list = o.FindComponents<PlayComponent>(refs, 2);
                    JET_CHECK(list && list.written == 2);
                }
                return Core::RuntimeResult::Success();
            }));
        }
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeHealthMutation() {
    return std::make_unique<HealthMutationGame>();
}
}
JET_TEST("Sandbox health is reused by two owners with public checked borrows and clamped damage") {
    maximum = 1;
    visits = 0;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(&MakeHealth, {}, source));
    Tests::HeadlessHost host(*source, 1410);
    JET_CHECK(host.Initialize({}) && host.Tick(0));
    JET_CHECK(visits == 2);
    JET_CHECK(host.Shutdown());
}
JET_TEST("Sandbox health maximum validates integer boundaries during Prepare") {
    for (auto value : {0, 10001, INT_MAX, 1, 10000}) {
        maximum = value;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(&MakeHealth, {}, source));
        Tests::HeadlessHost host(*source, 1411);
        auto r = host.Initialize({});
        JET_CHECK(bool(r) == (value >= 1 && value <= 10000));
        JET_CHECK(host.Shutdown());
    }
}
JET_TEST(
    "Sandbox component identity and state survive surface reload and owner close expires only that owner") {
    HealthLifecycleState state;
    healthLifecycle = &state;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(&MakeHealthLifecycle, {}, source));
    Tests::HeadlessHost host(*source, 1412);
    JET_CHECK(host.Initialize({}) && host.Tick(0));
    const auto members = state.members, roots = state.roots;
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(host.UnloadRenderSurface(Application::ReloadReason::Resize) && host.Tick(0));
    surface.generation = 2;
    JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::Resize, surface) && host.Tick(.01));
    JET_CHECK(state.members == members && state.roots == roots);
    state.remove = true;
    JET_CHECK(host.Tick(0));
    JET_CHECK(!host.Runtime().Objects().Resolve(members[0].Object()) &&
              !host.Runtime().Objects().Resolve(roots[0].Object()));
    JET_CHECK(host.Runtime().Objects().Resolve(members[1].Object()) &&
              host.Runtime().Objects().Resolve(roots[1].Object()));
    JET_CHECK(host.Shutdown());
    JET_CHECK(!host.Runtime().Objects().Resolve(members[1].Object()));
}
JET_TEST(
    "Sandbox health events removal and key reuse run one hundred cycles on both default owner classes") {
    HealthMutationState state;
    mutation = &state;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(&MakeHealthMutation, {}, source));
    Tests::HeadlessHost host(*source, 1413);
    JET_CHECK(host.Initialize({}));
    const auto baseline = host.Runtime().Objects().AliveCount();
    for (unsigned n = 0; n < 100; ++n) {
        state.step = 0;
        JET_CHECK(host.Tick(0));
        state.step = 1;
        JET_CHECK(host.Tick(0));
        state.step = 2;
        JET_CHECK(host.Tick(0) && host.Tick(0));
        state.previous = state.members;
        JET_CHECK(host.Runtime().Objects().AliveCount() == baseline);
        ++state.cycles;
    }
    JET_CHECK(state.cycles == 100 && host.Shutdown());
}
JET_TEST(
    "Sandbox per owner and World component limits include both default health members and roots") {
    for (bool perOwner : {false, true}) {
        HealthMutationState state;
        mutation = &state;
        state.step = 3;
        PlayLimits limits;
        if (perOwner)
            limits.maxComponentsPerOwner = 2;
        else
            limits.maxComponents = 4;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(&MakeHealthMutation, limits, source));
        Tests::HeadlessHost host(*source, 1414);
        JET_CHECK(host.Initialize({}) && host.Tick(0) && host.Shutdown());
    }
}
JET_TEST(
    "T058 Sandbox opt-in four-part house model prototype executes end-to-end with instance isolation") {
    Tests::FixtureLevelRecords content("Sandbox");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreateSandboxModelPrototypeApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::ResidencyTestBackend graphics;
    graphics.submitReady = true;
    struct Witness final : EngineRuntime::IGameDiagnosticSink {
        std::vector<std::string> logs;
        bool done = false;
        void Record(const char* s, const char* m) noexcept override {
            if (s && m && std::string_view(s) == "Sandbox.ModelPrototype") {
                logs.emplace_back(m);
                if (logs.back().find("event=done;") != std::string::npos)
                    done = true;
            }
        }
    } witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 15800,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    surf.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    surf.imageCount = 2;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surf));
    for (int i = 0; i < 256 && !witness.done; ++i)
        JET_CHECK(runtime.Tick(.016, {}) && runtime.RenderFrame());
    for (const auto& l : witness.logs)
        std::printf("[T058.Sandbox] %s\n", l.c_str());
    if (!witness.done) {
        const auto st = runtime.GetStartupStatus();
        std::printf("[T058.Fail] startupState=%u code=%u world=%d\n", unsigned(st.state),
                    unsigned(st.code), runtime.CurrentWorld() != nullptr);
        for (const auto& e : runtime.Diagnostics().Events())
            std::printf("[T058.Diag] %s: %s\n", e.stage.c_str(), e.message.c_str());
    }
    JET_CHECK(witness.done);
    JET_CHECK(runtime.FinalizeShutdown());
}
