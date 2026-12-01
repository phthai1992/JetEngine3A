#include "PlayComponentTestFixture.h"
#include "../Private/PlayDispatcher.h"
#include "TestFramework.h"
#include "FrameTime.h"
#include <algorithm>
#include <stdexcept>
#include <vector>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
namespace {
using A = PlayComponentTestAccess;
void Defaults(ComponentScenario& s) {
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "fault";
        d.updateEnabled = true;
        auto r = b.AddComponent<TestComponent>(d, s);
        s.a = r.component;
        return r.result;
    };
}
}

JET_TEST(
    "Components every returned and throwing hook failure pairs only entered successful lifecycle steps") {
    for (unsigned failed = 0; failed < 5; ++failed)
        for (bool throwing : {false, true}) {
            struct Control {
                unsigned hook;
                bool throwing;
            };
            Control control{failed, throwing};
            ComponentScenario s;
            Defaults(s);
            s.context = &control;
            s.componentHook = +[](PlayComponent&, ComponentScenario& s, unsigned h,
                                  float) -> Core::RuntimeResult {
                auto& control = *static_cast<Control*>(s.context);
                if (h != control.hook)
                    return Core::RuntimeResult::Success();
                if (control.throwing)
                    throw std::runtime_error("component hook injection");
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Component.HookControl",
                                                    "Expected hook failure.");
            };
            GameFrameworkFixture f;
            const auto opened = OpenComponents(f, s);
            JET_CHECK(bool(opened) == (failed >= 2));
            if (failed == 2)
                JET_CHECK(f.Host().Tick(.01));
            auto closed = f.Close();
            JET_CHECK(bool(closed) == (failed < 3));
            JET_CHECK(s.hooks[0] == 1 && s.hooks[1] == (failed == 0 ? 0u : 1u));
            JET_CHECK(s.hooks[3] == (failed < 2 ? 0u : 1u) && s.hooks[4] == 1 && s.destroyed == 1);
            const auto hooks = s.hooks;
            JET_CHECK(bool(f.Close()) == bool(closed) && s.hooks == hooks);
            JET_CHECK(f.Host().Runtime().Objects().AliveCount() == 0);
        }
}

JET_TEST(
    "Components complete population Stops precede all Releases with child first root last and owner last") {
    ComponentScenario s;
    std::vector<unsigned> events;
    s.context = &events;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<TestSceneComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "child";
        auto c = b.AddComponent<TestSceneComponent>(d, s);
        s.a = c.component;
        if (!c)
            return c.result;
        d.key = "parent";
        auto p = b.AddComponent<TestSceneComponent>(d, s);
        s.b = p.component;
        if (!p)
            return p.result;
        ScenePlacementDesc placement;
        placement.parent = s.b;
        return b.SetScenePlacement(s.a, placement);
    };
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        if (h < 3)
            return Core::RuntimeResult::Success();
        auto& w = A::State(*s.receiver);
        JET_CHECK(s.ownerStops == 1 && s.ownerReleases == 0);
        const auto& root = A::Member(w, s.receiver->GetRootComponent());
        if (h == 4)
            JET_CHECK(s.hooks[3] == 2 && (root.flags & ComponentStopAttempted) &&
                      !(root.flags & ComponentReleaseAttempted));
        static_cast<std::vector<unsigned>*>(s.context)->push_back((h == 3 ? 10u : 20u) +
                                                                  (c.Reference() == s.a ? 1u : 2u));
        return Core::RuntimeResult::Success();
    };
    s.terminal = +[](PlayObject& o, ComponentScenario& s, bool release) {
        auto& w = A::State(o);
        auto& root = A::Member(w, o.GetRootComponent());
        if (release)
            JET_CHECK(s.hooks[4] == 2 && (root.flags & ComponentReleaseAttempted));
        static_cast<std::vector<unsigned>*>(s.context)->push_back(release ? 30u : 1u);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(f.Close());
    JET_CHECK(events == std::vector<unsigned>({1, 11, 12, 21, 22, 30}));
}

JET_TEST(
    "Components unsafe native close retains identities and backing World then retries without hook replay") {
    ComponentScenario s;
    Defaults(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto& adapter = A::Adapter(w);
    auto* native = f.Host().Runtime().CurrentWorld();
    const auto ref = s.a, root = s.receiver->GetRootComponent();
    const auto owner = s.owner;
    const auto bytes = A::Bytes(w);
    // Invalid close authority prevents immediate disposal after managed cleanup.
    // This is a real ObjectTable refusal, not an author-hook error.
    auto close =
        adapter.OnWorldClosingChecked(*native, {}, EngineRuntime::WorldCloseReason::SessionEnded);
    JET_CHECK(!close.result && !close.releaseReady && s.hooks[3] == 1 && s.hooks[4] == 1 &&
              s.destroyed == 0);
    JET_CHECK(f.Host().Runtime().Objects().Resolve(ref.Object()) &&
              f.Host().Runtime().Objects().Resolve(root.Object()) &&
              f.Host().Runtime().Objects().Resolve(owner.Object()));
    JET_CHECK(A::Bytes(w) == bytes && f.Host().Runtime().CurrentWorld() == native);
    const auto hooks = s.hooks;
    Application::FrameTime time;
    Application::InputSnapshot input;
    JET_CHECK(!adapter.OnTick({time, input, native}) && s.frames == 0 && s.hooks == hooks);
    JET_CHECK(!adapter.OnShutdownChecked().releaseReady);
    JET_CHECK(f.Close() && s.destroyed == 1 && s.hooks == hooks && s.ownerStops == 1 &&
              s.ownerReleases == 1);
}

JET_TEST("Components active visitor close retains native members until the outer borrow unwinds") {
    ComponentScenario s;
    Defaults(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto* native = f.Host().Runtime().CurrentWorld();
    const auto time = native->TimeSeconds();
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found.borrow.Use([&](TestComponent&) {
            auto closed = f.Host().Runtime().BeginShutdown();
            JET_CHECK(!closed && closed.Stage() == "World.Close");
            JET_CHECK(s.hooks[3] == 0 && s.hooks[4] == 0 && s.destroyed == 0 &&
                      !f.Host().Runtime().CurrentWorld());
            return Core::RuntimeResult::Success();
        }));
    }
    // Runtime reports retained cleanup from BeginShutdown, rejects Tick, and
    // treats unavailable rendering as a successful skipped frame.
    JET_CHECK(!f.Host().Tick(.01) && f.Host().RenderFrame());
    JET_CHECK(native->TimeSeconds() == time && f.Host().Runtime().Objects().Resolve(s.a.Object()) &&
              s.hooks[3] == 0 && s.frames == 0);
    JET_CHECK(f.Close() && s.hooks[3] == 1 && s.hooks[4] == 1 && s.destroyed == 1);
}

JET_TEST(
    "Components root wrapper leaves borrowed Entity alive through owner Release until native safe point") {
    ComponentScenario s;
    Defaults(s);
    GameFrameworkFixture f;
    s.terminal = +[](PlayObject& o, ComponentScenario& s, bool release) {
        if (release) {
            auto& w = A::State(o);
            auto& root = A::Member(w, o.GetRootComponent());
            JET_CHECK(root.flags & ComponentReleaseAttempted);
            JET_CHECK(A::Native(w).IsAlive(A::Owner(w, s.owner).entity));
        }
        return Core::RuntimeResult::Success();
    };
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto* native = f.Host().Runtime().CurrentWorld();
    auto entity = A::Owner(w, s.owner).entity;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->RequestDestroy());
    }
    JET_CHECK(PlayDispatcher::Drain(w));
    JET_CHECK(native->IsAlive(entity) && s.destroyed == 0);
    JET_CHECK(f.Host().Tick(0) && !native->IsAlive(entity) && s.destroyed == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components normal epoch exhaustion spends prepaid teardown on every component and owner once") {
    ComponentScenario s;
    Defaults(s);
    PlayLimits l;
    l.maxObjects = 1;
    l.maxComponents = 2;
    l.maxLevels = 0;
    l.maxInvocationEpoch = 22;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto result = f.Host().Tick(.01);
    JET_CHECK(!result && result.Stage() == "Play.Dispatch.Epoch");
    JET_CHECK(s.hooks[3] == 1 && s.hooks[4] == 1 && s.ownerStops == 1 && s.ownerReleases == 1);
    JET_CHECK(f.Close() && s.destroyed == 1 && s.hooks[3] == 1 && s.hooks[4] == 1);
}

JET_TEST(
    "Components low root Prepare ceiling rolls back unpublished owner without invented hooks") {
    ComponentScenario s;
    PlayLimits l;
    l.maxObjects = 1;
    l.maxComponents = 1;
    l.maxLevels = 0;
    l.maxInvocationEpoch = 14;
    GameFrameworkFixture f;
    auto result = OpenComponents(f, s, l);
    JET_CHECK(!result && result.Stage() == "Play.Dispatch.Epoch");
    JET_CHECK(s.composes == 1 && s.ownerPrepares == 0 && s.ownerStarts == 0 && s.ownerStops == 0 &&
              s.ownerReleases == 0);
    JET_CHECK(f.Host().Runtime().Objects().AliveCount() == 0 && f.Close());
}

JET_TEST("Components owner removal inside component Prepare or Start skips later owner hooks") {
    for (unsigned removed : {0u, 1u}) {
        ComponentScenario s;
        Defaults(s);
        s.context = &removed;
        s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
            return h == *static_cast<unsigned*>(s.context)
                       ? c.GetWorld().RequestDestroy(s.owner).result
                       : Core::RuntimeResult::Success();
        };
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s));
        JET_CHECK(s.ownerPrepares == (removed == 1 ? 1u : 0u) && s.ownerStarts == 0);
        JET_CHECK(s.ownerStops == 0 && s.ownerReleases == (removed == 1 ? 1u : 0u) &&
                  s.hooks[3] == (removed == 1 ? 1u : 0u) && s.hooks[4] == 1);
        JET_CHECK(f.Close());
    }
}

JET_TEST("Components all owners finish their Stop pass before any owner's component Release") {
    ComponentScenario s, second;
    Defaults(s);
    Defaults(second);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto r = s.world.Create<ComponentOwner>({}, second);
        JET_CHECK(r);
        second.owner = r.object;
    }
    JET_CHECK(f.Host().Tick(0));
    s.context = &second;
    second.context = &s;
    auto observe = +[](PlayComponent&, ComponentScenario& s, unsigned h, float) {
        if (h == 4) {
            auto& peer = *static_cast<ComponentScenario*>(s.context);
            JET_CHECK(s.ownerStops == 1 && peer.ownerStops == 1 && s.hooks[3] == 1 &&
                      peer.hooks[3] == 1);
        }
        return Core::RuntimeResult::Success();
    };
    s.componentHook = second.componentHook = observe;
    JET_CHECK(f.Close());
    JET_CHECK(s.destroyed == 1 && second.destroyed == 1);
}
