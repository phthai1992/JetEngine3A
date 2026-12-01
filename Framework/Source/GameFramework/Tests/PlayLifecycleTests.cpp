#include "SceneComponent.h"
#include "GameFrameworkTestFixture.h"
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include "../Private/PlaySessionAdapter.h"

namespace {
using namespace JetEngine;
using namespace GameFramework;
using GameFramework::Tests::GameFrameworkFixture;
using GameFramework::Tests::HookCounters;
using GameFramework::Tests::HookEvent;
struct ScaleItem {
    PlayObjectRef ref{};
    std::uint64_t sequence = 0, born = 0, updates = 0, expected = 0, prepares = 0, starts = 0,
                  stops = 0, releases = 0, destroyed = 0;
    bool enabled = false, desired = false, visible = true;
};
static_assert(std::is_trivially_copyable<PlayWorld>::value,
              "World copies cannot allocate or retain providers.");
static_assert(std::is_trivially_copyable<PlayObjectRef>::value,
              "Object references are inert values.");
static_assert(std::is_trivially_copyable<PlayInputView>::value,
              "Input views carry validation values only.");
struct ScaleScenario {
    std::array<ScaleItem, 1000> items{};
    std::array<std::uint32_t, 1000> order{}, expectedOrder{};
    PlayWorld world;
    PlayObjectRef retired{};
    std::uint64_t step = 0, nextSequence = 0, total = 0, expectedTotal = 0;
    std::uint32_t expectedCount = 0, observed = 0;
    bool valid = true;
};
ScaleScenario* scaleSeed = nullptr;
class ScaleObject final : public PlayObject {
    JET_OBJECT_BODY(ScaleObject, PlayObject)
public:
    ScaleObject(ScaleScenario& state, std::uint32_t index, std::uint64_t sequence)
        : state_(state), index_(index), sequence_(sequence) {
        state_.valid = state_.valid && !Id().IsValid() && !GetWorld().IsOpen();
    }
    ~ScaleObject() override {
        ++state_.items[index_].destroyed;
    }

protected:
    Core::RuntimeResult OnPrepare() override {
        auto& item = state_.items[index_];
        ++item.prepares;
        state_.valid = state_.valid && Id() == item.ref.Object() && sequence_ == item.sequence;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        ++state_.items[index_].starts;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++state_.items[index_].stops;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        ++state_.items[index_].releases;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnUpdate(float delta) override {
        auto& item = state_.items[index_];
        ++item.updates;
        ++state_.total;
        state_.valid = state_.valid && state_.observed < state_.expectedCount &&
                       state_.expectedOrder[state_.observed] == index_ &&
                       sequence_ == item.sequence;
        ++state_.observed;
        auto local = Math::Transform::Identity();
        auto result = GetTransform(local);
        if (!result)
            return result;
        local.translation += Math::Vec3(delta * 0.02f, 0, 0);
        return SetTransform(local);
    }

private:
    ScaleScenario& state_;
    std::uint32_t index_;
    std::uint64_t sequence_;
};
JET_OBJECT_IMPL_NO_FACTORY(ScaleObject, PlayObject)
class ScaleGame final : public PlayGame {
public:
    explicit ScaleGame(ScaleScenario& state) : state_(state) {
    }

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        return types.Register<ScaleObject>();
    }
    Core::RuntimeResult Spawn(std::uint32_t index) {
        auto& item = state_.items[index];
        item.sequence = ++state_.nextSequence;
        item.born = state_.step;
        PlaySpawnDesc desc;
        desc.updateEnabled = item.enabled;
        desc.visible = item.visible;
        auto made = state_.world.Create<ScaleObject>(desc, state_, index, item.sequence);
        if (made)
            item.ref = made.object;
        return made.result;
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        state_.world = world;
        for (std::uint32_t i = 0; i < state_.items.size(); ++i) {
            auto& item = state_.items[i];
            item.enabled = item.desired = (i % 2) == 0;
            item.visible = (i % 3) != 0;
            state_.order[i] = i;
            auto result = Spawn(i);
            if (!result)
                return result;
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float) override {
        ++state_.step;
        state_.observed = 0;
        state_.expectedCount = 0;
        if (state_.retired.IsValid()) {
            auto expired = state_.world.Inspect(state_.retired);
            state_.valid = state_.valid && expired && expired.state == PlayReferenceState::Expired;
            state_.retired = {};
        }
        for (auto& item : state_.items)
            item.enabled = item.desired;
        if (state_.step % 25 == 0) {
            const auto index =
                static_cast<std::uint32_t>((state_.step / 25 * 29) % state_.items.size());
            auto& item = state_.items[index];
            const auto old = item.ref;
            auto removed = state_.world.RequestDestroy(old);
            if (!removed)
                return removed.result;
            auto ending = state_.world.Find<ScaleObject>(old);
            state_.valid = state_.valid && ending && ending.state == PlayReferenceState::Ending &&
                           !ending.borrow;
            state_.retired = old;
            item.enabled = item.desired = (state_.step / 25 % 2) == 0;
            auto result = Spawn(index);
            if (!result)
                return result;
            auto pending = state_.world.Find<ScaleObject>(item.ref);
            state_.valid = state_.valid && pending &&
                           pending.state == PlayReferenceState::Pending && !pending.borrow;
            std::size_t at = 0;
            while (state_.order[at] != index)
                ++at;
            for (; at + 1 < state_.order.size(); ++at)
                state_.order[at] = state_.order[at + 1];
            state_.order.back() = index;
        }
        const auto index = static_cast<std::uint32_t>((state_.step * 17) % state_.items.size());
        auto& selected = state_.items[index];
        auto found = state_.world.Find<ScaleObject>(selected.ref);
        if (!found)
            return found.result;
        if (found.borrow) {
            selected.desired = !selected.enabled;
            selected.visible = !selected.visible;
            auto result = found.borrow.Use([&](ScaleObject& object) {
                auto changed = object.SetUpdateEnabled(selected.enabled);
                if (!changed)
                    return changed;
                changed = object.SetUpdateEnabled(selected.desired);
                return changed ? object.SetVisible(selected.visible) : changed;
            });
            if (!result)
                return result;
        }
        for (auto current : state_.order) {
            auto& item = state_.items[current];
            if (item.born < state_.step && item.enabled) {
                state_.expectedOrder[state_.expectedCount++] = current;
                ++item.expected;
                ++state_.expectedTotal;
            }
        }
        return Core::RuntimeResult::Success();
    }

private:
    ScaleScenario& state_;
};
Core::Owned<PlayGame> MakeScaleGame() {
    return std::make_unique<ScaleGame>(*scaleSeed);
}
JET_TEST(
    "Scale 1000 mixed objects across 10000 steps follows exact cohort setting removal and admission order oracle") {
    auto state = std::make_unique<ScaleScenario>();
    scaleSeed = state.get();
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeScaleGame));
    // Copy storage belongs to the test. No scope/token allocation is performed
    // by copying values, and requested Framework metadata stays fixed.
    const auto requested = GameFramework::Detail::PlaySessionAdapter::RequestedBytes({});
    std::vector<PlayWorld> copies(10000, state->world);
    std::vector<PlayObjectRef> refs(10000, state->items[0].ref);
    for (const auto& copy : copies)
        JET_CHECK(copy.IsOpen());
    for (int step = 0; step < 10000; ++step) {
        JET_CHECK(fixture.Host().Tick(0.001));
        JET_CHECK(state->valid && state->observed == state->expectedCount &&
                  state->total == state->expectedTotal);
        JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 2000);
    }
    JET_CHECK(GameFramework::Detail::PlaySessionAdapter::RequestedBytes({}) == requested);
    for (const auto& item : state->items)
        JET_CHECK(item.updates == item.expected);
    JET_CHECK(fixture.Close());
    std::uint64_t prepares = 0, starts = 0, stops = 0, releases = 0, destroyed = 0;
    for (const auto& item : state->items) {
        prepares += item.prepares;
        starts += item.starts;
        stops += item.stops;
        releases += item.releases;
        destroyed += item.destroyed;
    }
    JET_CHECK(prepares == 1399 && starts == 1399 && stops == 1399 && releases == 1399 &&
              destroyed == 1400);
    for (const auto& copy : copies)
        JET_CHECK(!copy.IsOpen());
    std::printf(
        "PlayScale objects=1000;steps=10000;updates=%llu;prepare=%llu;start=%llu;stop=%llu;release=%llu;destroyed=%llu;frameworkRequested=%llu;arenaRequested=%llu;testOwned=%llu\n",
        static_cast<unsigned long long>(state->total), static_cast<unsigned long long>(prepares),
        static_cast<unsigned long long>(starts), static_cast<unsigned long long>(stops),
        static_cast<unsigned long long>(releases), static_cast<unsigned long long>(destroyed),
        static_cast<unsigned long long>(requested),
        static_cast<unsigned long long>(sizeof(GameFramework::Detail::PlayApplication)),
        static_cast<unsigned long long>(sizeof(ScaleScenario) +
                                        copies.capacity() * sizeof(PlayWorld) +
                                        refs.capacity() * sizeof(PlayObjectRef)));
}
struct LifecycleScenario {
    HookCounters counters[2];
    PlayObjectRef refs[2]{};
    PlayWorld world;
    bool enabled[2] = {true, false}, hidden = false, pending = false, identity[2] = {false, false};
    float positions[2] = {0, 0}, deltas[2] = {0, 0};
    std::uint64_t input[2] = {0, 0};
    std::array<int, 16> updateOrder{};
    std::size_t orderCount = 0;
};
// Captureless test factory seed only; each created game retains its own
// observation reference. It is never used for access validation or resolution.
LifecycleScenario* lifecycleSeed = nullptr;
class LifecycleMover final : public GameFramework::Tests::CountedPlayObject {
    JET_OBJECT_BODY(LifecycleMover, GameFramework::Tests::CountedPlayObject)
public:
    LifecycleMover(LifecycleScenario& scenario, int index)
        : CountedPlayObject(&scenario.counters[index]), s_(scenario), index_(index) {
    }

protected:
    Core::RuntimeResult OnPrepare() override {
        auto result = CountedPlayObject::OnPrepare();
        if (!result)
            return result;
        s_.identity[index_] = Id() == s_.refs[index_].Object() && GetWorld().IsOpen();
        auto placement = Math::Transform::Identity();
        result = GetTransform(placement);
        if (result)
            s_.positions[index_] = static_cast<float>(placement.translation.x);
        return result;
    }
    Core::RuntimeResult OnUpdate(float delta) override {
        auto result = CountedPlayObject::OnUpdate(delta);
        if (!result)
            return result;
        Application::InputSnapshot input;
        result = Input().ReadSnapshot(input);
        if (!result)
            return result;
        s_.input[index_] = input.sampleSequence;
        s_.deltas[index_] = delta;
        if (s_.orderCount < s_.updateOrder.size())
            s_.updateOrder[s_.orderCount++] = index_;
        auto local = Math::Transform::Identity();
        result = GetTransform(local);
        if (!result)
            return result;
        if (input.IsDown(Application::InputButton::W))
            local.translation += Math::Vec3((index_ ? 4.0f : 2.0f) * delta, 0, 0);
        result = SetTransform(local);
        if (result)
            s_.positions[index_] = static_cast<float>(local.translation.x);
        return result;
    }

private:
    LifecycleScenario& s_;
    int index_;
};
JET_OBJECT_IMPL_NO_FACTORY(LifecycleMover, GameFramework::Tests::CountedPlayObject)
class LifecycleGame final : public PlayGame {
public:
    explicit LifecycleGame(LifecycleScenario& scenario) : s_(scenario) {
    }

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        return types.Register<LifecycleMover>();
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        s_.world = world;
        for (int i = 0; i < 2; ++i) {
            PlaySpawnDesc desc;
            desc.transform.translation = Math::Vec3(i ? 5.0f : 2.0f, 0, 0);
            desc.updateEnabled = s_.enabled[i];
            desc.visible = !s_.hidden;
            auto made = world.Create<LifecycleMover>(desc, s_, i);
            if (!made)
                return made.result;
            s_.refs[i] = made.object;
        }
        auto inspected = world.Inspect(s_.refs[0]);
        s_.pending = inspected && inspected.state == PlayReferenceState::Pending;
        return inspected.result;
    }

private:
    LifecycleScenario& s_;
};
Core::Owned<PlayGame> MakeLifecycleGame() {
    return std::make_unique<LifecycleGame>(*lifecycleSeed);
}
Application::InputSnapshot Held(std::uint64_t sequence) {
    Application::InputSnapshot input;
    input.sampleSequence = sequence;
    input.down = Application::ToInputButtonMask(Application::InputButton::W);
    return input;
}

JET_TEST(
    "Movement is stable across 30 60 and 120 partitions and zero paused disabled steps do not integrate") {
    std::array<float, 3> final{};
    std::size_t partition = 0;
    for (const int steps : {30, 60, 120}) {
        LifecycleScenario s;
        lifecycleSeed = &s;
        GameFrameworkFixture fixture;
        JET_CHECK(fixture.Open(&MakeLifecycleGame));
        for (int tick = 0; tick < steps; ++tick)
            JET_CHECK(fixture.Host().Tick(1.0 / static_cast<double>(steps), Held(tick + 1)));
        final[partition++] = s.positions[0];
        JET_CHECK(std::fabs(s.positions[0] - 4.0f) <= 0.001f && s.positions[1] == 5.0f);
        JET_CHECK(s.counters[0].updates == static_cast<std::uint64_t>(steps) &&
                  s.counters[1].updates == 0);
        fixture.Host().SetPaused(true);
        JET_CHECK(fixture.Host().Tick(1.0, Held(1000)));
        fixture.Host().SetPaused(false);
        JET_CHECK(fixture.Host().Tick(0, Held(1001)));
        JET_CHECK(s.positions[0] == final[partition - 1] &&
                  s.counters[0].updates == static_cast<std::uint64_t>(steps));
        JET_CHECK(fixture.Close());
    }
    JET_CHECK(std::fabs(final[0] - final[1]) <= 0.001f && std::fabs(final[1] - final[2]) <= 0.001f);
    std::printf(
        "PlayMovement seconds=1;steps=30,60,120;positions=%.8f,%.8f,%.8f;tolerance=0.001;pausedAndZeroUpdates=0;disabledUpdates=0\n",
        final[0], final[1], final[2]);
}

JET_TEST(
    "US1 automatic hooks see native identity configured placement and one independent lifetime") {
    LifecycleScenario s;
    lifecycleSeed = &s;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeLifecycleGame));
    JET_CHECK(s.pending && s.identity[0] && s.identity[1] && s.refs[0] != s.refs[1]);
    JET_CHECK(s.positions[0] == 2 && s.positions[1] == 5);
    JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 4);
    JET_CHECK(s.counters[0].prepares == 1 && s.counters[0].starts == 1 &&
              s.counters[0].updates == 0);
    JET_CHECK(!s.counters[0].constructorHadIdentity);
    JET_CHECK(fixture.Host().Tick(0.25, Held(17)));
    JET_CHECK(fixture.Host().Tick(0.25, Held(18)));
    JET_CHECK(s.counters[0].updates == 2 && s.counters[1].updates == 0);
    JET_CHECK(std::fabs(s.positions[0] - 3.0f) < 0.0001f && s.positions[1] == 5);
    JET_CHECK(s.input[0] == 18 && s.deltas[0] == 0.25f);
    JET_CHECK(fixture.Close());
    for (const auto& c : s.counters)
        JET_CHECK(c.prepares == 1 && c.starts == 1 && c.stops == 1 && c.releases == 1 &&
                  c.reason == PlayEndReason::SessionEnded);
    const std::array<HookEvent, 6> expected = {HookEvent::Prepare, HookEvent::Start,
                                               HookEvent::Update,  HookEvent::Update,
                                               HookEvent::Stop,    HookEvent::Release};
    JET_CHECK(s.counters[0].count == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
        JET_CHECK(s.counters[0].order[i] == expected[i]);
}
JET_TEST("US1 admission ordered updates share committed input without cross instance state") {
    LifecycleScenario s;
    s.enabled[1] = true;
    lifecycleSeed = &s;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeLifecycleGame));
    JET_CHECK(fixture.Host().Tick(0.25, Held(42)));
    JET_CHECK(fixture.Host().Tick(0.25, Held(42)));
    JET_CHECK(s.orderCount == 4 && s.updateOrder[0] == 0 && s.updateOrder[1] == 1 &&
              s.updateOrder[2] == 0 && s.updateOrder[3] == 1);
    JET_CHECK(s.input[0] == 42 && s.input[1] == 42);
    JET_CHECK(std::fabs(s.positions[0] - 3.0f) < 0.0001f &&
              std::fabs(s.positions[1] - 7.0f) < 0.0001f);
    JET_CHECK(fixture.Close());
}
JET_TEST("US1 hidden objects with default disabled updates still prepare start stop and release") {
    LifecycleScenario s;
    s.enabled[0] = false;
    s.hidden = true;
    lifecycleSeed = &s;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeLifecycleGame));
    JET_CHECK(fixture.Host().Tick(1, Held(8)));
    JET_CHECK(fixture.Close());
    for (const auto& c : s.counters)
        JET_CHECK(c.prepares == 1 && c.starts == 1 && c.updates == 0 && c.stops == 1 &&
                  c.releases == 1);
}
JET_TEST(
    "US1 zero and paused time suppress updates while scaled positive time reaches float callback") {
    LifecycleScenario s;
    lifecycleSeed = &s;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeLifecycleGame));
    JET_CHECK(fixture.Host().Tick(0, Held(9)));
    fixture.Host().SetPaused(true);
    JET_CHECK(fixture.Host().Tick(1, Held(9)));
    JET_CHECK(s.counters[0].updates == 0);
    fixture.Host().SetPaused(false);
    JET_CHECK(fixture.Host().SetTimeDilation(0.5));
    JET_CHECK(fixture.Host().Tick(1, Held(9)));
    JET_CHECK(s.counters[0].updates == 1 && s.deltas[0] == 0.5f);
    JET_CHECK(s.counters[0].starts == 1 && s.counters[0].stops == 0);
    JET_CHECK(fixture.Close());
}

JET_TEST(
    "US2 creation from Prepare Start and Update defers the new lifecycle to the next boundary") {
    using namespace GameFramework::Tests;
    for (auto phase : {HookEvent::Prepare, HookEvent::Start, HookEvent::Update}) {
        ScriptScenario s;
        s.initial[1] = false;
        s.desc[0].updateEnabled = true;
        s.calls[0] = static_cast<int>(phase);
        s.onHook = +[](CountedPlayObject&, HookEvent event, float, ScriptActor& actor) {
            auto& state = *actor.scenario;
            if (actor.index == 0 && static_cast<int>(event) == state.calls[0] && !state.flags[0]) {
                state.flags[0] = true;
                PlaySpawnDesc spawn;
                spawn.updateEnabled = true;
                auto result = state.Spawn(1, spawn);
                if (!result)
                    return result;
                auto observed = state.world.Inspect(state.refs[1]);
                state.flags[1] = observed && observed.state == PlayReferenceState::Pending &&
                                 state.counters[1].prepares == 0 && state.counters[1].starts == 0;
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        if (phase == HookEvent::Update) {
            JET_CHECK(fixture.Host().Tick(0.1));
            JET_CHECK(s.counters[1].prepares == 0 && s.counters[1].starts == 0);
        }
        JET_CHECK(fixture.Host().Tick(0.1));
        JET_CHECK(s.flags[0] && s.flags[1] && s.maxDepth == 1);
        JET_CHECK(s.counters[1].prepares == 1 && s.counters[1].starts == 1 &&
                  s.counters[1].updates == 1);
        JET_CHECK(fixture.Close());
    }
}
JET_TEST(
    "US2 update settings coalesce at the next boundary and preserve lifetime across reenable") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Update && state.counters[0].updates == 1) {
            auto a = object.SetUpdateEnabled(false), b = object.SetUpdateEnabled(true),
                 c = object.SetUpdateEnabled(false);
            state.flags[0] = a && b && c;
        }
        return Core::RuntimeResult::Success();
    };
    s.onFrame = +[](ScriptScenario& state, float) {
        if (state.frames == 4) {
            auto* receiver = ObjectRuntime::Cast<CountedPlayObject>(
                state.runtime->Objects().Resolve(state.refs[0].Object()));
            state.flags[1] = receiver && receiver->SetUpdateEnabled(true).Succeeded();
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    for (int frame = 0; frame < 4; ++frame)
        JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.counters[0].updates == 1 && s.flags[0] && s.flags[1]);
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.counters[0].updates == 2 && s.counters[0].starts == 1 && s.counters[0].stops == 0);
    JET_CHECK(fixture.Close());
    JET_CHECK(s.counters[0].stops == 1 && s.counters[0].releases == 1);
}
JET_TEST("US2 visibility changes preserve eligible updates and cause no lifetime callbacks") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.initial[1] = false;
    s.desc[0].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (event == HookEvent::Update) {
            auto result = object.SetVisible((state.counters[0].updates % 2) == 0);
            if (!result)
                return result;
            state.flags[0] = state.counters[0].starts == 1 && state.counters[0].stops == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    for (int i = 0; i < 3; ++i)
        JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.counters[0].updates == 3 && s.counters[0].starts == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US2 accepted self and peer removal suppresses later updates and cleans only after outer return") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update) {
            auto peer = state.world.RequestDestroy(state.refs[1]);
            auto duplicate = state.world.RequestDestroy(state.refs[1]);
            auto self = object.RequestDestroy();
            auto inspected = state.world.Inspect(state.refs[1]);
            state.flags[0] = peer && self && duplicate &&
                             duplicate.disposition == PlayRequestDisposition::AlreadyEnding &&
                             inspected && inspected.state == PlayReferenceState::Ending;
            state.flags[1] = state.counters[0].stops == 0 && state.counters[1].releases == 0;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.flags[1] && s.maxDepth == 1 && s.counters[0].updates == 1 &&
              s.counters[1].updates == 0);
    for (const auto& c : s.counters)
        if (c.prepares)
            JET_CHECK(c.stops == 1 && c.releases == 1 && c.reason == PlayEndReason::Removed);
    JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 0);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US2 self removal during Prepare or successful Start delivers only the required terminal hooks") {
    using namespace GameFramework::Tests;
    for (auto phase : {HookEvent::Prepare, HookEvent::Start}) {
        ScriptScenario s;
        s.initial[1] = false;
        s.calls[0] = static_cast<int>(phase);
        s.desc[0].updateEnabled = true;
        s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
            auto& state = *actor.scenario;
            if (static_cast<int>(event) == state.calls[0])
                state.flags[0] = static_cast<bool>(object.RequestDestroy());
            if (event == HookEvent::Release) {
                auto duplicate = object.RequestDestroy();
                state.flags[1] = duplicate &&
                                 duplicate.disposition == PlayRequestDisposition::AlreadyEnding &&
                                 !object.GetWorld().IsOpen();
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s));
        JET_CHECK(s.flags[0] && s.flags[1] && s.counters[0].prepares == 1 &&
                  s.counters[0].releases == 1);
        JET_CHECK(s.counters[0].starts == (phase == HookEvent::Start ? 1u : 0u) &&
                  s.counters[0].stops == (phase == HookEvent::Start ? 1u : 0u));
        JET_CHECK(fixture.Host().Tick(0));
        JET_CHECK(s.counters[0].updates == 0);
        JET_CHECK(fixture.Close());
    }
}
}
