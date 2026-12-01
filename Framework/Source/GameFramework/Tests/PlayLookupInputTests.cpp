#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include <cmath>
#include <thread>

namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
JET_TEST("US3 committed input copies are independent and retained views expire between callbacks") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Prepare) {
            Application::InputSnapshot initial;
            auto result = object.Input().ReadSnapshot(initial);
            if (!result)
                return result;
            state.flags[actor.index] = initial.sampleSequence == 0;
        }
        if (event == HookEvent::Update) {
            Application::InputSnapshot sample;
            auto view = object.Input();
            auto result = view.ReadSnapshot(sample);
            if (!result)
                return result;
            if (actor.index == 0) {
                state.retainedInput = view;
                state.copiedInput = sample;
                sample.sampleSequence = 999;
                Application::InputSnapshot again;
                result = view.ReadSnapshot(again);
                state.flags[2] = result && again.sampleSequence == state.copiedInput.sampleSequence;
            } else {
                Application::InputSnapshot sentinel;
                sentinel.sampleSequence = 88;
                auto expired = state.retainedInput.ReadSnapshot(sentinel);
                state.flags[3] = !expired && expired.Code() == Core::RuntimeResultCode::Cancelled &&
                                 sentinel.sampleSequence == 88 &&
                                 sample.sampleSequence == state.copiedInput.sampleSequence;
            }
            state.flags[4 + actor.index] = sample.focused == state.copiedInput.focused &&
                                           sample.discontinuity == state.copiedInput.discontinuity;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    Application::InputSnapshot input;
    input.sampleSequence = 901;
    input.inputEpoch = 7;
    input.focused = true;
    JET_CHECK(fixture.Host().Tick(0.1, input));
    input.sampleSequence = 902;
    input.inputEpoch = 8;
    input.focused = false;
    input.discontinuity = true;
    JET_CHECK(fixture.Host().Tick(0.1, input));
    for (int i = 0; i < 6; ++i)
        JET_CHECK(s.flags[i]);
    Application::InputSnapshot sentinel;
    sentinel.sampleSequence = 67;
    JET_CHECK(!s.retainedInput.ReadSnapshot(sentinel) && sentinel.sampleSequence == 67);
    JET_CHECK(s.copiedInput.sampleSequence == 902 && s.copiedInput.discontinuity &&
              !s.copiedInput.focused);
    JET_CHECK(fixture.Close());
}
JET_TEST("US3 input view checks the immutable owner before slot state on another thread") {
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        if (event == HookEvent::Update) {
            auto view = object.Input();
            auto code = Core::RuntimeResultCode::Success;
            Application::InputSnapshot output;
            output.sampleSequence = 99;
            std::thread other([&] { code = view.ReadSnapshot(output).Code(); });
            other.join();
            actor.scenario->flags[0] =
                code == Core::RuntimeResultCode::ThreadViolation && output.sampleSequence == 99;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0]);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US3 one second movement agrees at 30 60 and 120 steps and paused or zero time adds no updates") {
    for (int steps : {30, 60, 120}) {
        ScriptScenario s;
        s.initial[1] = false;
        s.desc[0].updateEnabled = true;
        s.onHook =
            +[](CountedPlayObject& object, HookEvent event, float delta, ScriptActor& actor) {
                if (event == HookEvent::Update) {
                    Application::InputSnapshot input;
                    auto result = object.Input().ReadSnapshot(input);
                    if (!result)
                        return result;
                    auto local = Math::Transform::Identity();
                    result = object.GetTransform(local);
                    if (!result)
                        return result;
                    if (input.IsDown(Application::InputButton::W))
                        local.translation += Math::Vec3(3 * delta, 0, 0);
                    result = object.SetTransform(local);
                    if (result)
                        actor.scenario->positions[0] = static_cast<float>(local.translation.x);
                    return result;
                }
                return Core::RuntimeResult::Success();
            };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        Application::InputSnapshot input;
        input.down = Application::ToInputButtonMask(Application::InputButton::W);
        for (int i = 0; i < steps; ++i)
            JET_CHECK(fixture.Host().Tick(1.0 / steps, input));
        JET_CHECK(std::fabs(s.positions[0] - 3.0f) <= 0.001f &&
                  s.counters[0].updates == static_cast<std::uint64_t>(steps));
        JET_CHECK(fixture.Host().Tick(0, input));
        fixture.Host().SetPaused(true);
        JET_CHECK(fixture.Host().Tick(1, input));
        JET_CHECK(s.counters[0].updates == static_cast<std::uint64_t>(steps));
        JET_CHECK(fixture.Close());
    }
}
class OtherLookupType final : public PlayObject {
    JET_OBJECT_BODY(OtherLookupType, PlayObject)
};
JET_OBJECT_IMPL(OtherLookupType, PlayObject)
JET_TEST(
    "US6 typed result matrix distinguishes pending Ready Ending Expired and live type errors") {
    ScriptScenario s;
    s.initial[1] = false;
    s.configure = +[](PlayTypeRegistry& types) {
        return types.Register<OtherLookupType>();
    };
    s.onSetup = +[](PlayGame&, ScriptScenario& state, PlayWorld world) {
        auto pending = world.Find<CountedPlayObject>(state.refs[0]);
        auto mismatch = world.Find<OtherLookupType>(state.refs[0]);
        state.flags[0] = pending && pending.state == PlayReferenceState::Pending &&
                         !pending.borrow && !mismatch &&
                         mismatch.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                         !mismatch.borrow;
        return Core::RuntimeResult::Success();
    };
    s.onFrame = +[](ScriptScenario& state, float) {
        if (state.frames == 1) {
            auto found = state.world.Find<CountedPlayObject>(state.refs[0]);
            auto wrong = state.world.Find<OtherLookupType>(state.refs[0]);
            state.flags[1] = found && found.state == PlayReferenceState::Ready && found.borrow &&
                             !wrong &&
                             wrong.result.Code() == Core::RuntimeResultCode::InvalidArgument;
            state.retainedBorrow = std::move(found.borrow);
            state.flags[2] = !found.borrow;
        }
        if (state.frames == 2) {
            bool called = false;
            auto expired = state.retainedBorrow.Use([&](CountedPlayObject&) {
                called = true;
                return Core::RuntimeResult::Success();
            });
            auto current = state.world.Find<CountedPlayObject>(state.refs[0]);
            auto removed = state.world.RequestDestroy(state.refs[0]);
            auto ending = state.world.Find<CountedPlayObject>(state.refs[0]);
            auto wrong = state.world.Find<OtherLookupType>(state.refs[0]);
            auto denied = current.borrow.Use([&](CountedPlayObject&) {
                called = true;
                return Core::RuntimeResult::Success();
            });
            state.flags[3] =
                !expired && expired.Code() == Core::RuntimeResultCode::Cancelled && !called &&
                removed && ending && ending.state == PlayReferenceState::Ending && !ending.borrow &&
                !wrong && wrong.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                !denied && denied.Code() == Core::RuntimeResultCode::Cancelled;
        }
        if (state.frames == 3) {
            auto replacement = state.world.Create<OtherLookupType>({});
            if (!replacement)
                return replacement.result;
            state.refs[2] = replacement.object;
            auto stale = state.world.Find<OtherLookupType>(state.refs[0]);
            auto mismatch = state.world.Find<CountedPlayObject>(state.refs[2]);
            // The new owner takes the old root slot; its root takes the old
            // owner slot. Exercise real native-slot ABA without assuming an
            // owner-only ObjectTable free list.
            auto* native = ObjectRuntime::Cast<OtherLookupType>(
                state.runtime->Objects().Resolve(state.refs[2].Object()));
            const auto recycled =
                native ? native->GetRootComponent().Object() : ObjectRuntime::ObjectId{};
            state.flags[4] = stale && stale.state == PlayReferenceState::Expired && !stale.borrow &&
                             !mismatch &&
                             mismatch.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                             recycled.IsValid() && state.refs[0].Object().index == recycled.index &&
                             state.refs[0].Object().generation != recycled.generation;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(fixture.Host().Tick(0) && fixture.Host().Tick(0) && fixture.Host().Tick(0));
    for (int i = 0; i < 5; ++i)
        JET_CHECK(s.flags[i]);
    JET_CHECK(fixture.Close());
}
JET_TEST("US6 nested visitors preserve outer input and cannot clean an executing object") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Update && actor.index == 0) {
            auto input = object.Input();
            auto found = state.world.Find<CountedPlayObject>(state.refs[1]);
            if (!found)
                return found.result;
            auto visited = found.borrow.Use([&](CountedPlayObject& peer) {
                auto nested = state.world.Find<CountedPlayObject>(state.refs[1]);
                if (!nested)
                    return nested.result;
                auto inner = nested.borrow.Use([&](CountedPlayObject&) {
                    return state.world.RequestDestroy(state.refs[0]).result;
                });
                if (!inner)
                    return inner;
                Application::InputSnapshot sample;
                auto outer = input.ReadSnapshot(sample);
                state.flags[0] = outer && sample.sampleSequence == 500;
                Application::InputSnapshot other;
                auto same = peer.Input().ReadSnapshot(other);
                state.flags[1] = same && other.sampleSequence == 500;
                return Core::RuntimeResult::Success();
            });
            Application::InputSnapshot still;
            auto valid = input.ReadSnapshot(still);
            state.flags[2] = visited && valid && still.sampleSequence == 500 &&
                             state.counters[0].stops == 0 && state.counters[0].releases == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    Application::InputSnapshot input;
    input.sampleSequence = 500;
    JET_CHECK(fixture.Host().Tick(0.1, input));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2] && s.counters[0].stops == 1 &&
              s.counters[0].releases == 1 && s.counters[1].updates == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST("US6 Stop permits Inspect but forbids Find and retained cleanup views expire by epoch") {
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update)
            return object.RequestDestroy().result;
        if (actor.index == 0 && event == HookEvent::Stop) {
            state.savedWorld = object.GetWorld();
            auto inspected = state.savedWorld.Inspect(state.refs[1]);
            auto found = state.world.Find<CountedPlayObject>(state.refs[1]);
            state.flags[0] = inspected && inspected.state == PlayReferenceState::Ready && !found &&
                             found.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
                             !found.borrow;
        }
        if (actor.index == 0 && event == HookEvent::Release) {
            auto found = state.world.Find<CountedPlayObject>(state.refs[1]);
            state.flags[1] =
                !found && found.result.Code() == Core::RuntimeResultCode::InvalidTransition;
        }
        if (actor.index == 1 && event == HookEvent::Update && state.counters[1].updates == 2) {
            auto stale = state.savedWorld.Inspect(state.refs[1]);
            state.flags[2] = !stale && stale.result.Code() == Core::RuntimeResultCode::Cancelled;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(!s.savedWorld.IsOpen());
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2]);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US6 Ready borrow rejects another thread and game closing rejects lookup before target access") {
    ScriptScenario s;
    s.initial[1] = false;
    s.onFrame = +[](ScriptScenario& state, float) {
        auto found = state.world.Find<CountedPlayObject>(state.refs[0]);
        if (!found)
            return found.result;
        auto code = Core::RuntimeResultCode::Success;
        bool called = false;
        std::thread other([&] {
            code = found.borrow
                       .Use([&](CountedPlayObject&) {
                           called = true;
                           return Core::RuntimeResult::Success();
                       })
                       .Code();
        });
        other.join();
        state.flags[0] = code == Core::RuntimeResultCode::ThreadViolation && !called;
        return Core::RuntimeResult::Success();
    };
    s.onClosing = +[](PlayGame&, ScriptScenario& state, PlayEndReason) {
        auto found = state.world.Find<OtherLookupType>({});
        auto inspected = state.world.Inspect(state.refs[0]);
        state.flags[1] =
            !found && found.result.Code() == Core::RuntimeResultCode::InvalidTransition &&
            !found.borrow && inspected && inspected.state == PlayReferenceState::Ending;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(fixture.Close());
    JET_CHECK(s.flags[0] && s.flags[1]);
}
JET_TEST("US2 component borrow exceptions unwind issuer guards before zero delta removal cleanup") {
    using namespace GameFramework::Detail;
    using A = PlayComponentTestAccess;
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "throwing_visitor";
        auto made = b.AddComponent<TestComponent>(d, s);
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenComponents(fixture, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        bool caught = false;
        try {
            auto found = s.receiver->FindComponent<TestComponent>(s.a);
            found.borrow.Use([&](TestComponent& component) -> Core::RuntimeResult {
                auto owner = component.FindOwner<ComponentOwner>();
                return owner.borrow.Use([&](ComponentOwner&) -> Core::RuntimeResult {
                    JET_CHECK(component.RequestRemove());
                    JET_CHECK(s.hooks[3] == 0 && s.hooks[4] == 0 && s.destroyed == 0);
                    throw std::runtime_error("visitor unwind control");
                });
            });
        } catch (const std::runtime_error&) {
            caught = true;
        }
        JET_CHECK(caught && s.world.Find<ComponentOwner>(s.owner).borrow &&
                  s.receiver->InspectComponent(s.a).state == PlayReferenceState::Ending);
        JET_CHECK(s.hooks[3] == 0 && s.hooks[4] == 0 && s.destroyed == 0);
    }
    JET_CHECK(fixture.Host().Tick(0) && s.hooks[3] == 1 && s.hooks[4] == 1 && s.destroyed == 1);
    JET_CHECK(fixture.Host().Tick(0) && s.ownerStarts == 1 && s.ownerPrepares == 1);
    JET_CHECK(fixture.Close());
}
}
