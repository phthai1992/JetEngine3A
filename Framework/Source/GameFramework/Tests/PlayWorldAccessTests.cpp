#include "SceneComponent.h"
#include "GameFrameworkTestFixture.h"
#include "TestFramework.h"
#include <stdexcept>
#include <cstdio>

namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;

JET_TEST(
    "US2 raw native Destroy in a gameplay scope follows logical Ending and duplicate admission") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update) {
            const auto id = state.refs[1].Object();
            const bool first = state.runtime->Objects().Destroy(id),
                       duplicate = state.runtime->Objects().Destroy(id);
            auto inspected = state.world.Inspect(state.refs[1]);
            state.flags[0] =
                first && duplicate && inspected && inspected.state == PlayReferenceState::Ending;
            state.flags[1] = state.counters[1].stops == 0 && state.counters[1].releases == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1]);
    JET_CHECK(s.counters[1].updates == 0 && s.counters[1].stops == 1 &&
              s.counters[1].releases == 1);
    JET_CHECK(!s.runtime->Objects().Resolve(s.refs[1].Object()));
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US2 malformed foreign expired and closed World requests never select an unrelated object") {
    ScriptScenario other;
    GameFrameworkFixture foreign;
    JET_CHECK(OpenScript(foreign, other));
    ScriptScenario s;
    s.foreign = other.refs[0];
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update && !state.flags[0])
            state.flags[0] = static_cast<bool>(state.world.RequestDestroy(state.refs[1]));
        return Core::RuntimeResult::Success();
    };
    s.onFrame = +[](ScriptScenario& state, float) {
        auto malformed = state.world.RequestDestroy({}),
             foreign = state.world.RequestDestroy(state.foreign);
        state.flags[1] =
            !malformed && malformed.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
            !foreign && foreign.result.Code() == Core::RuntimeResultCode::InvalidArgument;
        if (state.frames == 2) {
            auto stale = state.world.RequestDestroy(state.refs[1]);
            state.flags[2] = !stale && stale.result.Code() == Core::RuntimeResultCode::NotFound;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
    JET_CHECK(other.counters[0].stops == 0 && foreign.Host().Runtime().Objects().AliveCount() == 4);
    JET_CHECK(fixture.Close());
    auto closed = s.world.RequestDestroy(s.refs[0]);
    JET_CHECK(!closed && closed.result.Code() == Core::RuntimeResultCode::Cancelled);
    JET_CHECK(foreign.Close());
}
JET_TEST("US2 cancelling a callback-created pending object invents no lifecycle hooks") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Update && actor.index == 0 && !state.flags[0]) {
            auto made = state.Spawn(1, {});
            if (!made)
                return made;
            auto removed = state.world.RequestDestroy(state.refs[1]);
            state.flags[0] = static_cast<bool>(removed);
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.counters[1].count == 0);
    JET_CHECK(!fixture.Host().Runtime().Objects().Resolve(s.refs[1].Object()));
    JET_CHECK(fixture.Close());
    JET_CHECK(s.counters[1].count == 0);
}
class NativeDestroyRelay final : public ObjectRuntime::Object {
public:
    NativeDestroyRelay(ObjectRuntime::ObjectAccess access, ObjectRuntime::ObjectId peer,
                       ScriptScenario& state)
        : access_(access), peer_(peer), state_(state) {
    }
    ~NativeDestroyRelay() override {
        ++state_.calls[1];
        state_.flags[0] = access_.Destroy(peer_);
    }

private:
    ObjectRuntime::ObjectAccess access_;
    ObjectRuntime::ObjectId peer_;
    ScriptScenario& state_;
};
JET_TEST("US2 idle and native destructor requests cannot release an uncleaned managed peer") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update && state.calls[0]++ == 0) {
            auto access = state.runtime->Objects();
            auto proxy = access.Create<NativeDestroyRelay>(access, state.refs[1].Object(), state);
            if (!proxy.IsValid() || !access.Destroy(proxy))
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Fixture.Proxy", "Proxy request failed.");
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(!s.runtime->Objects().Destroy(s.refs[1].Object()));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.calls[1] == 1 && !s.flags[0] && s.counters[1].updates == 1 &&
              s.counters[1].stops == 0);
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.counters[1].updates == 2);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US2 cleaned native disposal succeeds without its detached provider during the release pass") {
    ScriptScenario s;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Release) {
            state.flags[0] = state.runtime->Objects().Destroy(state.refs[1].Object());
            auto forbidden = state.world.RequestDestroy(state.refs[1]);
            state.flags[1] =
                !forbidden && forbidden.result.Code() == Core::RuntimeResultCode::InvalidTransition;
            auto duplicate = object.RequestDestroy();
            state.flags[2] =
                duplicate && duplicate.disposition == PlayRequestDisposition::AlreadyEnding;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(fixture.Close());
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
    JET_CHECK(s.counters[0].stops == 1 && s.counters[1].stops == 1 && s.counters[0].releases == 1 &&
              s.counters[1].releases == 1);
}
JET_TEST("US2 stop cascades drain a finite population before any release without nested hooks") {
    ScriptScenario s;
    s.initial[2] = true;
    for (auto& desc : s.desc)
        desc.updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update) {
            auto removed = object.RequestDestroy();
            if (!removed)
                return removed.result;
        }
        if (event == HookEvent::Stop && actor.index < 2) {
            auto removed = object.GetWorld().RequestDestroy(state.refs[actor.index + 1]);
            if (!removed)
                return removed.result;
            auto forbidden = state.world.Create<CountedPlayObject>({});
            state.flags[actor.index] =
                !forbidden &&
                forbidden.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
                state.counters[actor.index + 1].stops == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1] && s.maxDepth == 1);
    std::size_t lastStop = 0, firstRelease = s.eventCount;
    for (std::size_t i = 0; i < s.eventCount; ++i) {
        if (s.events[i].hook == HookEvent::Stop)
            lastStop = i;
        if (s.events[i].hook == HookEvent::Release && firstRelease == s.eventCount)
            firstRelease = i;
    }
    JET_CHECK(lastStop < firstRelease);
    for (int i = 0; i < 3; ++i)
        JET_CHECK(s.counters[i].stops == 1 && s.counters[i].releases == 1 &&
                  s.counters[i].reason == PlayEndReason::Removed);
    JET_CHECK(fixture.Close());
}
JET_TEST("US2 whole close stops the reverse population before its reverse release pass") {
    ScriptScenario s;
    s.initial[2] = true;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    const auto mark = s.eventCount;
    JET_CHECK(fixture.Close());
    JET_CHECK(s.eventCount == mark + 6);
    for (std::size_t i = 0; i < 3; ++i) {
        JET_CHECK(s.events[mark + i].hook == HookEvent::Stop && s.events[mark + i].actor == 2 - i);
        JET_CHECK(s.events[mark + 3 + i].hook == HookEvent::Release &&
                  s.events[mark + 3 + i].actor == 2 - i);
    }
}
class ConstructorGuardProbe final : public PlayObject {
    JET_OBJECT_BODY(ConstructorGuardProbe, PlayObject)
public:
    ConstructorGuardProbe(ScriptScenario& s, bool throwing) {
        ++s.calls[6];
        auto created = s.world.Create<CountedPlayObject>({});
        auto inspected = s.world.Inspect(s.refs[0]);
        auto removed = s.world.RequestDestroy(s.refs[0]);
        auto lookup = s.world.Find<CountedPlayObject>(s.refs[0]);
        s.flags[6] = !Id().IsValid() && !GetWorld().IsOpen() && !created && !inspected &&
                     !removed && !lookup &&
                     lookup.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
                     created.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
                     inspected.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
                     removed.result.Code() == Core::RuntimeResultCode::InvalidTransition;
        if (throwing)
            throw std::runtime_error("guarded constructor injection");
    }
};
JET_OBJECT_IMPL_NO_FACTORY(ConstructorGuardProbe, PlayObject)
JET_TEST(
    "US2 constructors and failed construction cannot use saved World views and restore the caller stage") {
    for (bool throwing : {false, true}) {
        ScriptScenario s;
        s.initial[1] = false;
        s.desc[0].updateEnabled = true;
        s.flags[8] = throwing;
        s.configure = +[](PlayTypeRegistry& types) {
            return types.Register<ConstructorGuardProbe>();
        };
        s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
            auto& state = *actor.scenario;
            if (event == HookEvent::Update && !state.calls[0]++) {
                auto made = state.world.Create<ConstructorGuardProbe>({}, state, state.flags[8]);
                state.flags[7] = state.flags[8] ? !made : static_cast<bool>(made);
                auto restored = state.world.Inspect(state.refs[0]);
                state.flags[9] = restored && restored.state == PlayReferenceState::Ready;
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        JET_CHECK(fixture.Host().Tick(0.1));
        JET_CHECK(s.calls[6] == 1 && s.flags[6] && s.flags[7] && s.flags[9]);
        JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == (throwing ? 2u : 4u));
        JET_CHECK(fixture.Close());
    }
}
JET_TEST("US2 native retiring instances remain charged until the owner flush is observed") {
    for (bool bytes : {false, true}) {
        ScriptScenario s;
        s.initial[1] = false;
        PlayLimits limits;
        limits.maxObjects = bytes ? 2 : 1;
        if (bytes)
            limits.nativeObjectBytes = sizeof(CountedPlayObject) + sizeof(SceneComponent);
        s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
            if (actor.index == 0 && event == HookEvent::Prepare)
                return object.RequestDestroy().result;
            return Core::RuntimeResult::Success();
        };
        s.onFrame = +[](ScriptScenario& state, float) {
            if (state.frames == 1) {
                auto made = state.Spawn(1, {});
                state.flags[0] = !made && made.Code() == Core::RuntimeResultCode::CapacityExceeded;
            }
            if (state.frames == 2) {
                auto made = state.Spawn(1, {});
                state.flags[1] = static_cast<bool>(made);
                auto stale = state.world.Inspect(state.refs[0]);
                state.flags[2] = stale && stale.state == PlayReferenceState::Expired;
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s, limits));
        JET_CHECK(fixture.Host().Tick(0));
        JET_CHECK(fixture.Host().Tick(0));
        JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
        JET_CHECK(s.counters[1].prepares == 0);
        JET_CHECK(fixture.Close());
        JET_CHECK(s.counters[1].count == 0);
    }
}
JET_TEST(
    "US4 same-level replacement expires old views and refuses old references in the fresh scope") {
    ScriptScenario s;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.savedWorld = s.world;
    s.foreign = s.refs[0];
    const auto old = fixture.Host().Runtime().GameWorldId();
    s.onFrame = +[](ScriptScenario& state, float) {
        auto foreign = state.world.Inspect(state.foreign),
             expired = state.savedWorld.Inspect(state.refs[0]);
        state.flags[0] = !foreign &&
                         foreign.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                         !expired && expired.result.Code() == Core::RuntimeResultCode::Cancelled;
        return Core::RuntimeResult::Success();
    };
    JET_CHECK(fixture.Host().RequestOpenWorld({"Startup"}));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && !s.savedWorld.IsOpen() && s.world.IsOpen() &&
              fixture.Host().Runtime().GameWorldId() != old && s.refs[0] != s.foreign);
    JET_CHECK(s.gameSetups == 2 && s.gameClosings == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US4 twenty source-preserving session resets create fresh identities and keep old views expired") {
    ScriptScenario s;
    s.initial[1] = false;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    for (int reset = 0; reset < 20; ++reset) {
        const auto oldWorld = s.world;
        const auto oldRef = s.refs[0];
        const auto domain = oldRef.Object().domain;
        JET_CHECK(ResetScript(fixture, s));
        JET_CHECK(!oldWorld.IsOpen() && s.world.IsOpen() && s.refs[0] != oldRef &&
                  s.refs[0].Object().domain != domain);
        auto expired = oldWorld.Inspect(s.refs[0]);
        JET_CHECK(!expired && expired.result.Code() == Core::RuntimeResultCode::Cancelled);
    }
    JET_CHECK(s.counters[0].prepares == 21 && s.counters[0].starts == 21 &&
              s.counters[0].stops == 20 && s.gameShutdowns == 20);
    JET_CHECK(fixture.Close());
    JET_CHECK(s.counters[0].stops == 21 && s.counters[0].releases == 21 &&
              s.counters[0].destroyed == 21 && s.gameShutdowns == 21);
}
JET_TEST(
    "Lifetime 100 World changes including same-level reload expire all retained old views without accumulating native ownership") {
    ScriptScenario s;
    s.initial[1] = false;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    std::array<PlayWorld, 100> oldViews{};
    std::array<PlayObjectRef, 100> oldRefs{};
    for (std::size_t change = 0; change < oldViews.size(); ++change) {
        oldViews[change] = s.world;
        oldRefs[change] = s.refs[0];
        const auto prior = fixture.Host().Runtime().GameWorldId();
        JET_CHECK(fixture.Host().RequestOpenWorld({change % 3 ? "Startup" : "Alternate"}));
        JET_CHECK(fixture.Host().Tick(0));
        JET_CHECK(s.world.IsOpen() && s.refs[0] != oldRefs[change] &&
                  fixture.Host().Runtime().GameWorldId() != prior);
        for (std::size_t old = 0; old <= change; ++old) {
            auto rejected = oldViews[old].Inspect(oldRefs[old]);
            JET_CHECK(!oldViews[old].IsOpen() && !rejected &&
                      rejected.result.Code() == Core::RuntimeResultCode::Cancelled);
        }
        JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 2 &&
                  fixture.Host().Runtime().AssetStats().demands == 0 &&
                  fixture.Host().Runtime().AssetStats().scopes == 2);
    }
    JET_CHECK(s.counters[0].prepares == 101 && s.counters[0].starts == 101 &&
              s.counters[0].stops == 100 && s.counters[0].releases == 100 && s.gameClosings == 100);
    JET_CHECK(fixture.Close());
    JET_CHECK(s.counters[0].stops == 101 && s.counters[0].releases == 101 &&
              s.counters[0].destroyed == 101 &&
              fixture.Host().Runtime().Objects().AliveCount() == 0);
    std::printf(
        "PlayLifetime worldChanges=100;prepare=101;start=101;stop=101;release=101;destroyed=101;retainedViews=100;nativeAlive=0;demands=0\n");
}
JET_TEST(
    "US4 twenty headless surface cycles preserve World access identity settings and lifetime") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        if (event == HookEvent::Update)
            return object.SetVisible((actor.scenario->counters[0].updates % 2) == 0);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    const auto view = s.world;
    const auto ref = s.refs[0];
    const auto world = fixture.Host().Runtime().GameWorldId();
    for (std::uint64_t surface = 1; surface <= 20; ++surface) {
        RenderBackend::RenderSurfaceDesc desc;
        desc.width = 640;
        desc.height = 480;
        desc.generation = surface;
        JET_CHECK(
            fixture.Host().LoadRenderSurface(Application::ReloadReason::SurfaceRecreated, desc));
        JET_CHECK(fixture.Host().Tick(0.1));
        JET_CHECK(fixture.Host().UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated));
        JET_CHECK(fixture.Host().Tick(0.1));
        JET_CHECK(view.IsOpen() && s.refs[0] == ref &&
                  fixture.Host().Runtime().GameWorldId() == world);
    }
    JET_CHECK(s.counters[0].updates == 40 && s.counters[0].starts == 1 && s.counters[0].stops == 0);
    JET_CHECK(fixture.Close());
}
JET_TEST("US6 plain manager creates finds and removes with no object callback active") {
    ScriptScenario s;
    s.initial.fill(false);
    s.onFrame = +[](ScriptScenario& state, float) {
        if (state.depth != 0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Manager.Depth",
                                                "Object callback unexpectedly active.");
        if (state.frames == 1) {
            auto made = state.Spawn(0, {});
            if (!made)
                return made;
            auto observed = state.world.Find<CountedPlayObject>(state.refs[0]);
            state.flags[0] =
                observed && observed.state == PlayReferenceState::Pending && !observed.borrow;
        }
        if (state.frames == 2) {
            auto found = state.world.Find<CountedPlayObject>(state.refs[0]);
            if (!found)
                return found.result;
            auto used = found.borrow.Use(
                [](CountedPlayObject& object) { return object.SetUpdateEnabled(true); });
            auto removed = state.world.RequestDestroy(state.refs[0]);
            auto ending = state.world.Inspect(state.refs[0]);
            state.flags[1] = used && removed && ending &&
                             ending.state == PlayReferenceState::Ending &&
                             state.counters[0].stops == 0;
        }
        if (state.frames == 3) {
            auto stale = state.world.Find<CountedPlayObject>(state.refs[0]);
            state.flags[2] = stale && stale.state == PlayReferenceState::Expired && !stale.borrow;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 0);
    JET_CHECK(fixture.Host().Tick(0) && fixture.Host().Tick(0) && fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2] && s.counters[0].starts == 1 &&
              s.counters[0].stops == 1 && s.counters[0].releases == 1 &&
              s.counters[0].updates == 0);
    JET_CHECK(fixture.Close());
}
JET_TEST("US6 World lookup rejects idle and wrong thread before inspecting a target") {
    ScriptScenario s;
    s.initial[1] = false;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    auto idle = s.world.Find<CountedPlayObject>({});
    JET_CHECK(!idle && idle.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
              !idle.borrow);
    auto code = Core::RuntimeResultCode::Success;
    bool borrow = true;
    std::thread other([&] {
        auto found = s.world.Find<CountedPlayObject>(s.refs[0]);
        code = found.result.Code();
        borrow = static_cast<bool>(found.borrow);
    });
    other.join();
    JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation && !borrow);
    JET_CHECK(fixture.Close());
    auto expired = s.world.Find<CountedPlayObject>(s.refs[0]);
    JET_CHECK(!expired && expired.result.Code() == Core::RuntimeResultCode::Cancelled &&
              !expired.borrow);
}
JET_TEST("US6 foreign and malformed typed references reject without any usable borrow") {
    ScriptScenario other;
    GameFrameworkFixture foreign;
    JET_CHECK(OpenScript(foreign, other));
    ScriptScenario s;
    s.initial[1] = false;
    s.foreign = other.refs[0];
    s.onFrame = +[](ScriptScenario& state, float) {
        auto invalid = state.world.Find<CountedPlayObject>({}),
             foreign = state.world.Find<CountedPlayObject>(state.foreign);
        state.flags[0] = !invalid &&
                         invalid.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                         !invalid.borrow && !invalid.object.IsValid() && !foreign &&
                         foreign.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                         !foreign.borrow && !foreign.object.IsValid();
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && other.counters[0].stops == 0);
    JET_CHECK(fixture.Close());
    JET_CHECK(foreign.Close());
    PlayWorld unissued;
    auto absent = unissued.Find<CountedPlayObject>({});
    JET_CHECK(!absent && absent.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
              !absent.borrow);
}
JET_TEST("US6 compatible Ready receiver can remove itself through a plain manager borrow") {
    ScriptScenario s;
    s.initial[1] = false;
    s.onFrame = +[](ScriptScenario& state, float) {
        auto found = state.world.Find<CountedPlayObject>(state.refs[0]);
        if (!found)
            return found.result;
        auto removed = found.borrow.Use(
            [](CountedPlayObject& object) { return object.RequestDestroy().result; });
        state.flags[0] = removed && state.depth == 0 && state.counters[0].stops == 0;
        return removed;
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && s.counters[0].stops == 1 && s.counters[0].releases == 1 &&
              s.counters[0].reason == PlayEndReason::Removed);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US6 native shutdown requested inside a visitor retains every active borrow until outer return") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update) {
            auto peer = state.world.Find<CountedPlayObject>(state.refs[1]);
            if (!peer)
                return peer.result;
            return peer.borrow.Use([&](CountedPlayObject&) {
                auto close = state.runtime->BeginShutdown();
                auto denied = state.world.Create<CountedPlayObject>({});
                state.flags[0] = !close && !denied && state.counters[0].stops == 0 &&
                                 state.counters[1].releases == 0 &&
                                 state.runtime->Objects().AliveCount() == 4;
                return Core::RuntimeResult::Success();
            });
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(!fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.gameClosings == 0 && s.counters[0].stops == 0 &&
              s.counters[1].releases == 0 && s.runtime->Objects().AliveCount() == 4);
    JET_CHECK(fixture.Close());
    JET_CHECK(s.gameClosings == 1 && s.counters[0].stops == 1 && s.counters[1].releases == 1);
}
}
