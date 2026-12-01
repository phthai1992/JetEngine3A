#include "GameFrameworkTestFixture.h"
#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include <thread>
#include <limits>
#include <cstdlib>
#include <exception>

namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
class NativeCleanupTally final : public ObjectRuntime::Object {
public:
    explicit NativeCleanupTally(int& destroyed) : destroyed_(destroyed) {
    }
    ~NativeCleanupTally() override {
        ++destroyed_;
    }

private:
    int& destroyed_;
};
JET_TEST(
    "US4 retained close skips native flush after managed hooks complete and retries no author hook") {
    ScriptScenario s;
    int destroyed = 0;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    auto& runtime = fixture.Host().Runtime();
    auto native = runtime.Objects().Create<NativeCleanupTally>(destroyed);
    JET_CHECK(runtime.Objects().Destroy(native));
    fixture.cleanup.retainWorld = true;
    JET_CHECK(!runtime.BeginShutdown());
    JET_CHECK(runtime.CurrentWorld() == nullptr &&
              runtime.Session() == EngineRuntime::SessionState::ShuttingDown);
    JET_CHECK(destroyed == 0 && runtime.Objects().PendingDestroyCount() == 1 &&
              runtime.Objects().AliveCount() == 1);
    JET_CHECK(s.gameClosings == 1 && !s.world.IsOpen());
    JET_CHECK(!runtime.Tick(0.1, {}) && !runtime.FinalizeShutdown());
    JET_CHECK(destroyed == 0 && s.gameClosings == 1);
    fixture.cleanup.retainWorld = false;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(destroyed == 1 && s.gameShutdowns == 1);
    for (int i = 0; i < 2; ++i)
        JET_CHECK(s.counters[i].stops == 1 && s.counters[i].releases == 1);
}
JET_TEST(
    "US4 retained checked session cleanup preserves adapter and native storage without shutdown replay") {
    ScriptScenario s;
    int destroyed = 0;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    auto& runtime = fixture.Host().Runtime();
    JET_CHECK(runtime.Objects().Create<NativeCleanupTally>(destroyed).IsValid());
    fixture.cleanup.retainSession = true;
    JET_CHECK(!runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::ShuttingDown &&
              runtime.Objects().AliveCount() == 1 && destroyed == 0);
    JET_CHECK(s.gameShutdowns == 1);
    JET_CHECK(!runtime.FinalizeShutdown() && s.gameShutdowns == 1 && destroyed == 0);
    fixture.cleanup.retainSession = false;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(destroyed == 1 && s.gameShutdowns == 1);
}
JET_TEST(
    "US4 completed Stop failure remains reported through a retained close retry without duplicate cleanup") {
    ScriptScenario s;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        if (actor.index == 0 && event == HookEvent::Stop)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Stop.Once",
                                                "Expected stop failure.");
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    fixture.cleanup.retainWorld = true;
    JET_CHECK(!fixture.Host().Runtime().BeginShutdown());
    fixture.cleanup.retainWorld = false;
    auto closed = fixture.Close();
    JET_CHECK(!closed && closed.Stage() == "Stop.Once");
    JET_CHECK(fixture.Host().Runtime().Session() == EngineRuntime::SessionState::Terminated);
    JET_CHECK(s.gameClosings == 1 && s.gameShutdowns == 1);
    for (int i = 0; i < 2; ++i)
        JET_CHECK(s.counters[i].stops == 1 && s.counters[i].releases == 1);
}
JET_TEST(
    "US4 partial setup exceptions release pending objects without invented preparation hooks") {
    ScriptScenario s;
    s.onSetup = +[](PlayGame&, ScriptScenario&, PlayWorld) -> Core::RuntimeResult {
        throw std::runtime_error("setup injection");
    };
    GameFrameworkFixture fixture;
    JET_CHECK(!OpenScript(fixture, s));
    JET_CHECK(s.gameClosings == 1 && s.gameShutdowns == 1 && !s.world.IsOpen());
    for (int i = 0; i < 2; ++i)
        JET_CHECK(s.counters[i].constructors == 1 && s.counters[i].destroyed == 1 &&
                  s.counters[i].count == 0);
}
JET_TEST("US4 outgoing population is Ending before manager close and cleanup views cannot create") {
    ScriptScenario s;
    s.onClosing = +[](PlayGame& game, ScriptScenario& state, PlayEndReason) {
        auto view = game.GetWorld();
        state.savedWorld = view;
        auto first = view.Inspect(state.refs[0]), second = state.world.Inspect(state.refs[1]);
        auto forbidden = state.world.Create<CountedPlayObject>({});
        auto duplicate = view.RequestDestroy(state.refs[0]);
        state.flags[0] = first && second && first.state == PlayReferenceState::Ending &&
                         second.state == PlayReferenceState::Ending;
        state.flags[1] =
            !forbidden && forbidden.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
            duplicate && duplicate.disposition == PlayRequestDisposition::AlreadyEnding;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Close());
    JET_CHECK(s.flags[0] && s.flags[1] && !s.savedWorld.IsOpen());
}
JET_TEST("US4 failed configure is cleaned locally before native OnInit returns failure") {
    for (bool throwing : {false, true}) {
        ScriptScenario s;
        if (throwing)
            s.configure = +[](PlayTypeRegistry&) -> Core::RuntimeResult {
                throw std::runtime_error("configure injection");
            };
        else
            s.configure = +[](PlayTypeRegistry&) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Configure.Primary",
                                                    "Expected configure failure.");
            };
        s.onShutdown = +[](PlayGame& game, ScriptScenario& state) {
            state.flags[0] = !game.GetWorld().IsOpen();
            return game.RecordDiagnostic("Configure.Cleanup", "Local session cleanup.");
        };
        GameFrameworkFixture fixture;
        auto result = OpenScript(fixture, s);
        JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::GameFailure);
        JET_CHECK(s.flags[0] && s.gameSetups == 0 && s.gameClosings == 0 && s.gameShutdowns == 1 &&
                  s.counters[0].constructors == 0);
        JET_CHECK(fixture.Close() && s.gameShutdowns == 1);
    }
}
JET_TEST("US4 returned and throwing game shutdown errors remain completed and never replay") {
    for (bool throwing : {false, true}) {
        ScriptScenario s;
        s.flags[9] = throwing;
        s.onShutdown = +[](PlayGame& game, ScriptScenario& state) -> Core::RuntimeResult {
            auto old = state.world.RequestDestroy(state.refs[0]);
            state.flags[0] = !game.GetWorld().IsOpen() && !old &&
                             old.result.Code() == Core::RuntimeResultCode::Cancelled;
            if (state.flags[9])
                throw std::runtime_error("shutdown injection");
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Shutdown.Once", "Expected shutdown failure.");
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        auto result = fixture.Close();
        JET_CHECK(!result && s.flags[0] && s.gameShutdowns == 1 &&
                  fixture.Host().Runtime().Session() == EngineRuntime::SessionState::Terminated);
        JET_CHECK(!fixture.Close() && s.gameShutdowns == 1);
    }
}
JET_TEST("US4 candidate level request is forwarded only after a later committed callback") {
    ScriptScenario s;
    s.onSetup = +[](PlayGame& game, ScriptScenario& state, PlayWorld) {
        if (state.gameSetups == 1) {
            auto request = game.RequestLevel({"CandidateNext"});
            state.flags[0] = static_cast<bool>(request);
            return request;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    const auto initial = fixture.Host().Runtime().GameWorldId();
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && s.gameSetups == 1 && fixture.Host().Runtime().GameWorldId() == initial);
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.gameSetups == 2 && fixture.Host().Runtime().GameWorldId() != initial);
    JET_CHECK(fixture.Close());
}
JET_TEST("US4 worldless manager can recover after a completed failed transition") {
    ScriptScenario s;
    s.onSetup = +[](PlayGame&, ScriptScenario& state, PlayWorld) {
        return state.gameSetups == 2
                   ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                  "Level.Setup", "Reject second population.")
                   : Core::RuntimeResult::Success();
    };
    s.onGameFrame = +[](PlayGame& game, ScriptScenario& state, float) {
        if (state.gameSetups == 2 && !state.flags[0]) {
            auto requested = game.RequestLevel({"Recovery"});
            state.flags[0] = static_cast<bool>(requested);
            return requested;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().RequestOpenWorld({"Rejected"}));
    JET_CHECK(!fixture.Host().Tick(0) && fixture.Host().Runtime().CurrentWorld() == nullptr);
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && fixture.Host().Runtime().CurrentWorld() == nullptr);
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.gameSetups == 3 && fixture.Host().Runtime().CurrentWorld() != nullptr);
    JET_CHECK(fixture.Close());
}
JET_TEST("US4 failed candidate level requests do not leak into a recovered World") {
    ScriptScenario s;
    s.onSetup = +[](PlayGame& game, ScriptScenario& state, PlayWorld) {
        if (state.gameSetups == 2) {
            auto requested = game.RequestLevel({"MustNotLeak"});
            state.flags[0] = static_cast<bool>(requested);
            return requested;
        }
        return Core::RuntimeResult::Success();
    };
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
        if (actor.scenario->gameSetups == 2 && event == HookEvent::Start)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Candidate.Start", "Reject candidate.");
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().RequestOpenWorld({"BadCandidate"}));
    JET_CHECK(!fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && fixture.Host().Runtime().CurrentWorld() == nullptr);
    JET_CHECK(fixture.Host().RequestOpenWorld({"Recovered"}));
    JET_CHECK(fixture.Host().Tick(0));
    const auto recovered = fixture.Host().Runtime().GameWorldId();
    JET_CHECK(fixture.Host().Tick(0) && fixture.Host().Tick(0));
    JET_CHECK(s.gameSetups == 3 && fixture.Host().Runtime().GameWorldId() == recovered);
    JET_CHECK(fixture.Close());
}
JET_TEST("US4 cleanup cannot request a later level and game operations reject another thread") {
    ScriptScenario s;
    s.onClosing = +[](PlayGame& game, ScriptScenario& state, PlayEndReason) {
        auto request = game.RequestLevel({"ForbiddenClose"});
        state.flags[0] = !request && request.Code() == Core::RuntimeResultCode::InvalidTransition;
        return Core::RuntimeResult::Success();
    };
    s.onShutdown = +[](PlayGame& game, ScriptScenario& state) {
        auto request = game.RequestLevel({"ForbiddenShutdown"});
        state.flags[1] = !request && request.Code() == Core::RuntimeResultCode::InvalidTransition;
        return Core::RuntimeResult::Success();
    };
    s.onGameFrame = +[](PlayGame& game, ScriptScenario& state, float) {
        auto level = Core::RuntimeResultCode::Success, diagnostic = level;
        bool world = false;
        std::thread other([&] {
            level = game.RequestLevel({"WrongThread"}).Code();
            diagnostic = game.RecordDiagnostic("WrongThread", "Rejected").Code();
            world = game.GetWorld().IsOpen();
        });
        other.join();
        state.flags[2] = level == Core::RuntimeResultCode::ThreadViolation &&
                         diagnostic == Core::RuntimeResultCode::ThreadViolation && !world;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(fixture.Close());
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
}
JET_TEST(
    "US5 initial Prepare and Start failures release partial state without Stop for failed Start") {
    for (auto phase : {HookEvent::Prepare, HookEvent::Start})
        for (bool throwing : {false, true}) {
            ScriptScenario s;
            s.calls[0] = static_cast<int>(phase);
            s.flags[9] = throwing;
            s.onHook = +[](CountedPlayObject&, HookEvent event, float,
                           ScriptActor& actor) -> Core::RuntimeResult {
                auto& state = *actor.scenario;
                if (actor.index == 0 && static_cast<int>(event) == state.calls[0]) {
                    if (state.flags[9])
                        throw std::runtime_error("initial hook injection");
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Initial.Hook", "Initial hook failure.");
                }
                return Core::RuntimeResult::Success();
            };
            GameFrameworkFixture fixture;
            JET_CHECK(!OpenScript(fixture, s));
            JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 0);
            JET_CHECK(s.counters[0].prepares == 1 && s.counters[0].releases == 1 &&
                      s.counters[0].stops == 0);
            JET_CHECK(s.counters[1].releases == (phase == HookEvent::Start ? 1u : 0u));
            JET_CHECK(s.gameClosings == 1 && s.gameShutdowns == 1);
            JET_CHECK(fixture.Close());
        }
}
JET_TEST(
    "US5 runtime preparation or Start failure ends only the new instance while peers continue") {
    for (auto phase : {HookEvent::Prepare, HookEvent::Start})
        for (bool throwing : {false, true}) {
            ScriptScenario s;
            s.initial[1] = false;
            s.desc[0].updateEnabled = true;
            s.calls[0] = static_cast<int>(phase);
            s.flags[9] = throwing;
            s.onHook = +[](CountedPlayObject&, HookEvent event, float,
                           ScriptActor& actor) -> Core::RuntimeResult {
                auto& state = *actor.scenario;
                if (actor.index == 0 && event == HookEvent::Update && !state.flags[0]) {
                    state.flags[0] = true;
                    PlaySpawnDesc desc;
                    desc.updateEnabled = true;
                    return state.Spawn(1, desc);
                }
                if (actor.index == 1 && static_cast<int>(event) == state.calls[0]) {
                    if (state.flags[9])
                        throw std::runtime_error("runtime hook injection");
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Runtime.Hook", "Runtime hook failure.");
                }
                return Core::RuntimeResult::Success();
            };
            GameFrameworkFixture fixture;
            JET_CHECK(OpenScript(fixture, s));
            JET_CHECK(fixture.Host().Tick(0.1) && fixture.Host().Tick(0.1) &&
                      fixture.Host().Tick(0.1));
            JET_CHECK(s.counters[0].updates == 3 && s.counters[0].stops == 0 &&
                      s.counters[1].updates == 0 && s.counters[1].stops == 0 &&
                      s.counters[1].releases == 1);
            JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 2);
            JET_CHECK(fixture.Close());
        }
}
JET_TEST(
    "US5 returned or thrown update failure after removal keeps Removed with independent provenance") {
    for (bool removed : {false, true})
        for (bool throwing : {false, true}) {
            ScriptScenario s;
            s.desc[0].updateEnabled = true;
            s.desc[1].updateEnabled = true;
            s.flags[8] = removed;
            s.flags[9] = throwing;
            s.onHook = +[](CountedPlayObject& object, HookEvent event, float,
                           ScriptActor& actor) -> Core::RuntimeResult {
                auto& state = *actor.scenario;
                if (actor.index == 0 && event == HookEvent::Update) {
                    if (state.flags[8]) {
                        auto request = object.RequestDestroy();
                        if (!request)
                            return request.result;
                    }
                    if (state.flags[9])
                        throw std::runtime_error("update failure after accepted removal");
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Update.AfterRemoval",
                                                        "Update failed independently.");
                }
                return Core::RuntimeResult::Success();
            };
            GameFrameworkFixture fixture;
            JET_CHECK(OpenScript(fixture, s));
            JET_CHECK(fixture.Host().Tick(0.1));
            JET_CHECK(s.counters[0].updates == 1 && s.counters[0].stops == 1 &&
                      s.counters[0].releases == 1 && s.counters[1].updates == 1 &&
                      s.counters[1].stops == 0);
            JET_CHECK(s.counters[0].reason ==
                      (removed ? PlayEndReason::Removed : PlayEndReason::UpdateFailed));
            JET_CHECK(
                fixture.diagnostics.Contains("event=Update") &&
                fixture.diagnostics.Contains(removed ? "reason=Removed" : "reason=UpdateFailed") &&
                fixture.diagnostics.Contains("obj="));
            JET_CHECK(fixture.Host().Tick(0.1));
            JET_CHECK(s.counters[0].updates == 1 && s.counters[1].updates == 2);
            JET_CHECK(fixture.Close());
        }
}
JET_TEST("US5 manager frame failure closes logical gameplay before checked native shutdown") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onGameFrame = +[](PlayGame&, ScriptScenario&, float) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Manager.Frame",
                                            "Critical manager failure.");
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    auto failed = fixture.Host().Tick(0.1);
    JET_CHECK(!failed && failed.Stage() == "Manager.Frame");
    for (int i = 0; i < 2; ++i)
        JET_CHECK(s.counters[i].updates == 0 && s.counters[i].stops == 1 &&
                  s.counters[i].releases == 1 && s.counters[i].destroyed == 0);
    JET_CHECK(!s.world.IsOpen() && s.gameClosings == 1 &&
              fixture.Host().Runtime().Objects().AliveCount() == 4);
    JET_CHECK(!fixture.Host().Tick(0.1) && s.frames == 1);
    JET_CHECK(fixture.Close());
    JET_CHECK(s.gameClosings == 1 && s.counters[0].destroyed == 1 && s.counters[1].destroyed == 1);
}
JET_TEST("US5 Stop and Release errors continue peer cleanup and preserve first cleanup failure") {
    for (bool throwing : {false, true}) {
        ScriptScenario s;
        s.flags[9] = throwing;
        s.onHook = +[](CountedPlayObject&, HookEvent event, float,
                       ScriptActor& actor) -> Core::RuntimeResult {
            if (actor.index == 0 && (event == HookEvent::Stop || event == HookEvent::Release)) {
                if (actor.scenario->flags[9])
                    throw std::runtime_error("terminal hook injection");
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    event == HookEvent::Stop ? "Stop.First"
                                                                             : "Release.Second",
                                                    "Terminal hook failed.");
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        auto result = fixture.Close();
        JET_CHECK(!result);
        if (!throwing)
            JET_CHECK(result.Stage() == "Stop.First");
        for (int i = 0; i < 2; ++i)
            JET_CHECK(s.counters[i].stops == 1 && s.counters[i].releases == 1 &&
                      s.counters[i].destroyed == 1);
        JET_CHECK(!fixture.Close() && s.counters[0].stops == 1 && s.counters[0].releases == 1);
    }
}
JET_TEST("US5 failure text is bounded and additional failures retain independent provenance") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor&) {
        if (event == HookEvent::Update)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                std::string(100, 'S'), std::string(1000, 'M'));
        if (event == HookEvent::Stop || event == HookEvent::Release)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Cleanup.Additional", "Another cleanup failure.");
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(fixture.diagnostics.Contains("truncated=1") &&
              fixture.diagnostics.Contains("event=Update") &&
              fixture.diagnostics.Contains("event=Stop") &&
              fixture.diagnostics.Contains("event=Release"));
    JET_CHECK(fixture.diagnostics.Contains("extra=2"));
    for (std::uint32_t i = 0; i < fixture.diagnostics.count; ++i)
        JET_CHECK(std::strlen(fixture.diagnostics.entries[i].message.data()) < 512);
    JET_CHECK(!fixture.Close());
}
JET_TEST(
    "US5 terminal epoch reserve closes a running population after normal dispatch exhaustion") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    PlayLimits limits;
    limits.maxObjects = 1;
    limits.maxComponents = 1;
    limits.maxLevels = 0;
    limits.maxInvocationEpoch = 21; // Includes root Prepare/Start.
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, limits));
    JET_CHECK(fixture.Host().Tick(0.1));
    auto exhausted = fixture.Host().Tick(0.1);
    JET_CHECK(!exhausted && exhausted.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(s.counters[0].updates == 1 && s.counters[0].stops == 1 &&
              s.counters[0].releases == 1 && !s.world.IsOpen());
    JET_CHECK(fixture.Close() && s.gameShutdowns == 1 && s.counters[0].destroyed == 1);
}
JET_TEST(
    "US5 positive delta underflow and overflow reject before manager or object updates and preserve state") {
    for (double delta : {std::numeric_limits<double>::denorm_min(),
                         static_cast<double>(std::numeric_limits<float>::max()) * 2}) {
        ScriptScenario s;
        s.desc[0].updateEnabled = true;
        s.desc[1].updateEnabled = true;
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        auto rejected = fixture.Host().Tick(delta);
        JET_CHECK(!rejected && rejected.Code() == Core::RuntimeResultCode::InvalidArgument);
        JET_CHECK(s.frames == 0 && s.counters[0].updates == 0 && s.counters[1].updates == 0 &&
                  s.counters[0].stops == 0);
        JET_CHECK(fixture.Host().Tick(0.01));
        JET_CHECK(s.frames == 1 && s.counters[0].updates == 1 && s.counters[1].updates == 1);
        JET_CHECK(fixture.Close());
    }
}
JET_TEST(
    "US5 a rejected oversized level request preserves the previously accepted coalesced command") {
    ScriptScenario s;
    s.onGameFrame = +[](PlayGame& game, ScriptScenario& state, float) {
        if (state.frames == 1) {
            auto first = game.RequestLevel({"Accepted"});
            PlayLevelDesc huge;
            huge.name.assign(4 * 1024 * 1024, 'x');
            auto rejected = game.RequestLevel(std::move(huge));
            state.flags[0] =
                first && !rejected && rejected.Code() == Core::RuntimeResultCode::CapacityExceeded;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    const auto old = fixture.Host().Runtime().GameWorldId();
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && fixture.Host().Runtime().GameWorldId() == old);
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.gameSetups == 2 && fixture.Host().Runtime().GameWorldId() != old);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 critical Frame failure closes owner and dynamic component once before native disposal") {
    ComponentScenario member;
    componentSeed = &member;
    ScriptScenario s;
    s.initial[1] = false;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<TestComponent>();
    };
    s.onHook = +[](CountedPlayObject& o, HookEvent event, float, ScriptActor&) {
        if (event == HookEvent::Prepare) {
            ComponentSpawnDesc d;
            d.key = "deferred";
            return o.AddComponent<TestComponent>(d, *componentSeed).result;
        }
        return Core::RuntimeResult::Success();
    };
    s.onGameFrame = +[](PlayGame&, ScriptScenario&, float) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Frame.ComponentClose",
                                            "Expected fatal game callback.");
    };
    PlayLimits limits;
    limits.maxObjects = 1;
    limits.maxComponents = 2;
    limits.maxLevels = 0;
    GameFrameworkFixture f;
    JET_CHECK(OpenScript(f, s, limits));
    JET_CHECK(!f.Host().Tick(.01));
    JET_CHECK(member.hooks[0] == 1 && member.hooks[1] == 1 && member.hooks[3] == 1 &&
              member.hooks[4] == 1 && member.destroyed == 0);
    JET_CHECK(s.counters[0].stops == 1 && s.counters[0].releases == 1 &&
              f.Host().Runtime().Objects().AliveCount() == 3);
    JET_CHECK(f.Close() && member.destroyed == 1 && s.counters[0].destroyed == 1 &&
              member.hooks[3] == 1 && member.hooks[4] == 1);
}
JET_CHILD_PROBE("framework-world-cleanup-terminal") {
    std::set_terminate([] { std::_Exit(86); });
    ScriptScenario s;
    GameFrameworkFixture fixture;
    if (!OpenScript(fixture, s))
        std::_Exit(87);
    fixture.cleanup.retainWorld = true;
    using Runtime = EngineRuntime::EngineRuntime;
    fixture.Host().Runtime().~Runtime();
    std::_Exit(88);
}
JET_CHILD_PROBE("framework-session-cleanup-terminal") {
    std::set_terminate([] { std::_Exit(86); });
    ScriptScenario s;
    GameFrameworkFixture fixture;
    if (!OpenScript(fixture, s))
        std::_Exit(87);
    fixture.cleanup.retainSession = true;
    using Runtime = EngineRuntime::EngineRuntime;
    fixture.Host().Runtime().~Runtime();
    std::_Exit(88);
}
}
