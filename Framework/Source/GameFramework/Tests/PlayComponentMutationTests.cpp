#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include "../Private/PlayDispatcher.h"
#include <vector>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
namespace {
using A = PlayComponentTestAccess;
class ThrowingComponent final : public TestComponent {
    JET_OBJECT_BODY(ThrowingComponent, TestComponent)
public:
    ThrowingComponent(ComponentScenario& s, bool allocation) : TestComponent(s) {
        if (allocation)
            throw std::bad_alloc();
        throw std::runtime_error("constructor control");
    }
};
JET_OBJECT_IMPL_NO_FACTORY(ThrowingComponent, TestComponent)
}

JET_TEST(
    "Components dynamic Prepare and Start finish before Frame on a zero delta boundary without owner restart") {
    ComponentScenario s;
    s.prepare = +[](PlayObject& owner, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "runtime";
        auto made = owner.AddComponent<TestComponent>(d, s);
        JET_CHECK(made && s.hooks[0] == 0 && s.hooks[1] == 0);
        s.a = made.component;
        JET_CHECK(owner.InspectComponent(s.a).state == PlayReferenceState::Pending);
        return Core::RuntimeResult::Success();
    };
    s.frame = +[](ComponentScenario& s) {
        JET_CHECK(s.hooks[0] == 1 && s.hooks[1] == 1 && s.hooks[2] == 0);
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found && found.borrow);
        return found.borrow.Use([](TestComponent& c) {
            JET_CHECK(c.value == 17);
            return Core::RuntimeResult::Success();
        });
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(s.hooks[0] == 0);
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(s.ownerPrepares == 1 && s.ownerStarts == 1 && s.composes == 1);
    JET_CHECK(f.Close() && s.hooks[3] == 1 && s.hooks[4] == 1 && s.destroyed == 1);
}
JET_TEST(
    "Components copied census counts roots Prepared Ending Retiring and only tagged shared work") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto stats = [&]() {
        PlayContentStatistics out;
        JET_CHECK(s.game->GetLevelManager().ContentStatistics(out));
        return out;
    };
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto base = stats();
        JET_CHECK(base.components == 1 && !base.pendingComponents && !base.componentCommands);
        ComponentSpawnDesc d;
        d.key = "census";
        auto made = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(made);
        s.a = made.component;
        auto pending = stats();
        JET_CHECK(pending.components == 2 && pending.pendingComponents == 1 &&
                  pending.componentCommands == 1);
        auto& member = A::Member(w, s.a);
        member.phase = ComponentPhase::Prepared;
        JET_CHECK(stats().pendingComponents == 1);
        member.phase = ComponentPhase::Pending;
        JET_CHECK(s.receiver->SetUpdateEnabled(true));
        JET_CHECK(stats().componentCommands ==
                  1); // owner command shares capacity, never component census
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto ready = stats();
        JET_CHECK(ready.components == 2 && !ready.pendingComponents && !ready.componentCommands);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
        auto ending = stats();
        JET_CHECK(ending.components == 2 && ending.endingComponents == 1 &&
                  !ending.retiringComponents && ending.componentCommands == 1);
    }
    JET_CHECK(PlayDispatcher::Drain(w));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto retiring = stats();
        JET_CHECK(retiring.components == 2 && !retiring.endingComponents &&
                  retiring.retiringComponents == 1);
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto reaped = stats();
        JET_CHECK(reaped.components == 1 && !reaped.pendingComponents && !reaped.endingComponents &&
                  !reaped.retiringComponents && !reaped.componentCommands);
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components created by Prepare Start Frame and Update cannot enter the frozen component cohort") {
    for (unsigned hook = 0; hook < 4; ++hook) {
        ComponentScenario s;
        s.context = &hook;
        s.prepare = +[](PlayObject& owner, ComponentScenario& s) {
            ComponentSpawnDesc d;
            d.key = "first";
            d.updateEnabled = true;
            auto r = owner.AddComponent<TestComponent>(d, s);
            s.a = r.component;
            return r.result;
        };
        s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned event, float) {
            const auto trigger = *static_cast<unsigned*>(s.context);
            if (c.Reference() == s.a && event == trigger && trigger < 3 && !s.b.IsValid()) {
                auto owner = c.FindOwner<ComponentOwner>();
                JET_CHECK(owner && owner.borrow);
                JET_CHECK(owner.borrow.Use([&](ComponentOwner& o) {
                    ComponentSpawnDesc d;
                    d.key = "later";
                    auto r = o.AddComponent<TestComponent>(d, s);
                    s.b = r.component;
                    return r.result;
                }));
                JET_CHECK(s.receiver->InspectComponent(s.b).state == PlayReferenceState::Pending);
            }
            return Core::RuntimeResult::Success();
        };
        s.frame = +[](ComponentScenario& s) {
            if (*static_cast<unsigned*>(s.context) == 3 && !s.b.IsValid()) {
                ComponentSpawnDesc d;
                d.key = "later";
                auto r = s.receiver->AddComponent<TestComponent>(d, s);
                JET_CHECK(r);
                s.b = r.component;
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s));
        JET_CHECK(f.Host().Tick(0.01));
        JET_CHECK(s.b.IsValid() && s.hooks[0] == 1 && s.hooks[1] == 1);
        JET_CHECK(f.Host().Tick(0));
        JET_CHECK(s.hooks[0] == 2 && s.hooks[1] == 2 && s.ownerStarts == 1);
        JET_CHECK(f.Close());
    }
}

JET_TEST(
    "Components runtime rejection runs zero constructors for shared commands count bytes and sequence limits") {
    for (unsigned mode = 0; mode < 5; ++mode) {
        ComponentScenario s;
        PlayLimits l;
        if (mode == 0)
            l.maxCommands = 0;
        if (mode == 1)
            l.maxComponents = 1;
        if (mode == 2)
            l.maxComponentsPerOwner = 1;
        if (mode == 3)
            l.nativeObjectBytes = sizeof(ComponentOwner) + sizeof(SceneComponent);
        if (mode == 4)
            l.maxCreationSequence = 3;
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s, l));
        auto& w = A::State(*s.receiver);
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            ComponentSpawnDesc d;
            d.key = "rejected";
            auto r = s.receiver->AddComponent<TestComponent>(d, s);
            JET_CHECK(!r && r.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                      s.constructors == 0);
        }
        JET_CHECK(f.Close());
    }
}

JET_TEST(
    "Components candidate due work keeps its shared command reservation until the permitted boundary") {
    ComponentScenario s;
    PlayLimits l;
    l.maxCommands = 1;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto& w = A::State(*s.receiver);
    const auto boundary = A::Boundary(w);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        A::Boundary(w, boundary, true);
        ComponentSpawnDesc d;
        d.key = "candidate";
        auto r = s.receiver->AddComponent<TestComponent>(d, s);
        s.a = r.component;
        JET_CHECK(r);
        A::Boundary(w, boundary, false);
    }
    JET_CHECK(f.Host().Tick(0) && s.hooks[0] == 0);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "blocked";
        auto r = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(!r && r.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  s.constructors == 1);
    }
    JET_CHECK(f.Host().Tick(0) && s.hooks[0] == 1 && s.hooks[1] == 1);
    JET_CHECK(f.Close());
}

JET_TEST("Components ordinary scene additions bind parent first at the next boundary") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    const auto entities = f.Host().Runtime().CurrentWorld()->AliveEntityCount();
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "parent";
        auto a = s.receiver->AddComponent<SceneComponent>(d);
        JET_CHECK(a);
        s.a = a.component;
        d.key = "child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = s.a;
        auto b = s.receiver->AddComponent<SceneComponent>(d);
        JET_CHECK(b);
        s.b = b.component;
        JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount() == entities);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(s.a).borrow &&
                  s.receiver->FindComponent<SceneComponent>(s.b).borrow);
        JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount() == entities + 2);
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components self and peer removal invalidate immediately without cleanup on the visitor stack") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "self";
        auto a = s.receiver->AddComponent<TestComponent>(d, s);
        d.key = "peer";
        auto b = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(a && b);
        s.a = a.component;
        s.b = b.component;
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto a = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(a.borrow.Use([&](TestComponent& c) {
            auto peer = c.FindComponent<TestComponent>(s.b);
            JET_CHECK(peer.borrow);
            JET_CHECK(s.receiver->RequestRemoveComponent(s.b));
            JET_CHECK(
                !peer.borrow.Use([](TestComponent&) { return Core::RuntimeResult::Success(); }));
            JET_CHECK(c.RequestRemove());
            JET_CHECK(c.RequestRemove().disposition == PlayRequestDisposition::AlreadyEnding);
            JET_CHECK(s.destroyed == 0 && s.hooks[3] == 0 && s.hooks[4] == 0);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(f.Close() && s.destroyed == 2);
}
JET_TEST(
    "Components retain Ending keys until certified reap and stale refs never name the hundred replacements") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    const auto bytes = A::Bytes(w);
    PlayComponentRef stale;
    const auto native = f.Host().Runtime().Objects().AliveCount();
    const auto entities = f.Host().Runtime().CurrentWorld()->AliveEntityCount();
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
        PlayComponentRef current;
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            ComponentSpawnDesc d;
            d.key = "reused";
            auto made = s.receiver->AddComponent<TestComponent>(d, s);
            JET_CHECK(made);
            current = made.component;
            JET_CHECK(current != stale);
            if (stale.IsValid()) {
                JET_CHECK(current.Object().index == stale.Object().index &&
                          current.Object().generation != stale.Object().generation);
                JET_CHECK(s.receiver->InspectComponent(stale).state == PlayReferenceState::Expired);
            }
        }
        JET_CHECK(f.Host().Tick(0));
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            auto found = s.receiver->FindComponent<TestComponent>(current);
            JET_CHECK(found.borrow);
            JET_CHECK(found.borrow.Use([](TestComponent& c) { return c.RequestRemove().result; }));
            ComponentSpawnDesc d;
            d.key = "reused";
            const auto born = s.constructors;
            JET_CHECK(!s.receiver->AddComponent<TestComponent>(d, s) && s.constructors == born);
            JET_CHECK(s.receiver->InspectComponent(current).state == PlayReferenceState::Ending);
        }
        JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            JET_CHECK(s.receiver->InspectComponent(current).state == PlayReferenceState::Expired);
        }
        JET_CHECK(A::Bytes(w) == bytes && f.Host().Runtime().Objects().AliveCount() == native &&
                  f.Host().Runtime().CurrentWorld()->AliveEntityCount() == entities);
        stale = current;
    }
    JET_CHECK(s.constructors == 100 && s.destroyed == 100 && s.hooks[0] == 100 &&
              s.hooks[1] == 100 && s.hooks[3] == 100 && s.hooks[4] == 100 && s.ownerStarts == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components Retiring keys remain reserved while native release is queued and only reaping releases them") {
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "retained";
        auto made = b.AddComponent<TestComponent>(d, s);
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    const auto bytes = A::Bytes(w);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
        JET_CHECK(!PlayDispatcher::Drain(w) && s.hooks[3] == 0 && s.hooks[4] == 0);
    }
    JET_CHECK(PlayDispatcher::Drain(w));
    w.ReapComponents();
    JET_CHECK(A::Member(w, s.a).phase == ComponentPhase::Retiring && A::Bytes(w) == bytes &&
              s.destroyed == 0 && f.Host().Runtime().Objects().Resolve(s.a.Object()));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "retained";
        JET_CHECK(s.receiver->InspectComponent(s.a).state == PlayReferenceState::Ending);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a).disposition ==
                  PlayRequestDisposition::AlreadyEnding);
        JET_CHECK(!s.receiver->AddComponent<TestComponent>(d, s) && s.constructors == 1);
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0) && s.destroyed == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components Stop removal cascades finish every Stop before any Release without changing the first cause") {
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "first";
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        if (h == 3) {
            JET_CHECK(c.EndingReason() == PlayEndReason::Removed);
            if (c.Reference() == s.a)
                JET_CHECK(s.receiver->RequestRemoveComponent(s.b));
        }
        if (h == 4)
            JET_CHECK(s.hooks[3] == 2);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
    }
    JET_CHECK(f.Host().Tick(0) && s.hooks[3] == 2 && s.hooks[4] == 2 && s.destroyed == 2 &&
              s.ownerStarts == 1);
    JET_CHECK(f.Close());
}

JET_TEST("Components Pending removal cancels hooks and uses its existing command reservation") {
    ComponentScenario s;
    PlayLimits l;
    l.maxCommands = 1;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto& w = A::State(*s.receiver);
    const auto bytes = A::Bytes(w);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "cancelled";
        auto made = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(made);
        s.a = made.component;
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a).disposition ==
                  PlayRequestDisposition::AlreadyEnding);
        JET_CHECK((s.hooks == std::array<unsigned, 5>{} && s.destroyed == 0));
        JET_CHECK(s.receiver->InspectComponent(s.a).state == PlayReferenceState::Ending);
    }
    JET_CHECK((f.Host().Tick(0) && s.destroyed == 1 && s.hooks == std::array<unsigned, 5>{}));
    JET_CHECK(f.Host().Tick(0) && A::Bytes(w) == bytes);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components removal reserves capacity before Ending and never removes the automatic root") {
    ComponentScenario s;
    PlayLimits l;
    l.maxCommands = 1;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "first";
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(!s.receiver->RequestRemoveComponent(s.receiver->GetRootComponent(),
                                                      ComponentRemovalPolicy::Cascade));
        JET_CHECK(!s.receiver->RequestRemoveComponent({}, ComponentRemovalPolicy::Cascade));
        auto a = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(a.borrow.Use([](TestComponent& c) { return c.SetUpdateEnabled(true); }));
        auto denied = s.receiver->RequestRemoveComponent(s.b);
        JET_CHECK(!denied && denied.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(s.receiver->FindComponent<TestComponent>(s.b).borrow && s.hooks[3] == 0);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
    }
    JET_CHECK(f.Host().Tick(0) && s.hooks[3] == 1 && s.hooks[4] == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components scene removal rejects children unchanged and atomically cascades current and Pending descendants") {
    ComponentScenario s;
    PlayLimits l;
    l.maxCommands = 2;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto& w = A::State(*s.receiver);
    const auto entities = f.Host().Runtime().CurrentWorld()->AliveEntityCount();
    PlayComponentRef peer;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "parent";
        auto p = s.receiver->AddComponent<SceneComponent>(d);
        s.a = p.component;
        d.key = "child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = s.a;
        auto c = s.receiver->AddComponent<SceneComponent>(d);
        s.b = c.component;
        JET_CHECK(p && c);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "pending_child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = s.b;
        auto child = s.receiver->AddComponent<SceneComponent>(d);
        peer = child.component;
        JET_CHECK(child);
        JET_CHECK(!s.receiver->RequestRemoveComponent(s.a));
        auto full = s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::Cascade);
        JET_CHECK(!full && full.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(s.a).borrow &&
                  s.receiver->FindComponent<SceneComponent>(s.b).borrow);
        JET_CHECK(s.receiver->InspectComponent(peer).state == PlayReferenceState::Pending);
    }
    JET_CHECK(f.Host().Tick(0));
    // Three targets cannot fit two free commands; retain the entire graph.
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(!s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::Cascade));
        JET_CHECK(s.receiver->RequestRemoveComponent(peer));
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::Cascade));
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount() == entities);
    JET_CHECK(s.ownerStarts == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components Cascade includes unprepared descendants without ending independent peers or owner") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    PlayComponentRef peer;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "parent";
        auto p = s.receiver->AddComponent<SceneComponent>(d);
        s.a = p.component;
        d.key = "peer";
        auto other = s.receiver->AddComponent<TestComponent>(d, s);
        peer = other.component;
        JET_CHECK(p && other);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = s.a;
        auto child = s.receiver->AddComponent<SceneComponent>(d);
        s.b = child.component;
        JET_CHECK(child);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::Cascade));
        JET_CHECK(s.receiver->InspectComponent(s.b).state == PlayReferenceState::Ending &&
                  s.receiver->FindComponent<TestComponent>(peer).borrow);
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->InspectComponent(s.a).state == PlayReferenceState::Expired &&
                  s.receiver->InspectComponent(s.b).state == PlayReferenceState::Expired);
        JET_CHECK(s.receiver->FindComponent<TestComponent>(peer).borrow &&
                  s.world.Find<ComponentOwner>(s.owner).borrow);
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components flags apply next boundary and removed peers are skipped in frozen creation order") {
    ComponentScenario s;
    std::vector<PlayComponentRef> updates;
    s.context = &updates;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "first";
        d.updateEnabled = true;
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        if (h != 2)
            return Core::RuntimeResult::Success();
        auto& seen = *static_cast<std::vector<PlayComponentRef>*>(s.context);
        seen.push_back(c.Reference());
        if (c.Reference() == s.a) {
            auto peer = c.FindComponent<TestComponent>(s.b);
            JET_CHECK(peer.borrow.Use([](TestComponent& p) { return p.SetUpdateEnabled(false); }));
            JET_CHECK(c.SetUpdateEnabled(false));
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    JET_CHECK(f.Host().Tick(0.1) && updates == std::vector<PlayComponentRef>({s.a, s.b}));
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0.1) && updates.size() == 2);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        for (auto ref : {s.a, s.b}) {
            auto c = s.receiver->FindComponent<TestComponent>(ref);
            JET_CHECK(c.borrow.Use([](TestComponent& c) { return c.SetUpdateEnabled(true); }));
        }
    }
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        if (h == 2) {
            static_cast<std::vector<PlayComponentRef>*>(s.context)->push_back(c.Reference());
            if (c.Reference() == s.a)
                JET_CHECK(s.receiver->RequestRemoveComponent(s.b));
        }
        return Core::RuntimeResult::Success();
    };
    JET_CHECK(f.Host().Tick(0.1) && updates == std::vector<PlayComponentRef>({s.a, s.b, s.a}));
    JET_CHECK(f.Close());
}

JET_TEST("Components self removal from Prepare Start or Update preserves once only hook pairing") {
    for (unsigned target = 0; target < 3; ++target) {
        ComponentScenario s;
        s.context = &target;
        s.prepare = +[](PlayObject& o, ComponentScenario& s) {
            ComponentSpawnDesc d;
            d.key = "self";
            d.updateEnabled = true;
            auto made = o.AddComponent<TestComponent>(d, s);
            s.a = made.component;
            return made.result;
        };
        s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
            if (h == *static_cast<unsigned*>(s.context)) {
                JET_CHECK(c.RequestRemove() &&
                          c.RequestRemove().disposition == PlayRequestDisposition::AlreadyEnding);
                JET_CHECK(c.EndingReason() == PlayEndReason::Removed && s.hooks[3] == 0 &&
                          s.hooks[4] == 0 && s.destroyed == 0);
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s));
        JET_CHECK(f.Host().Tick(0.1) && f.Host().Tick(0));
        JET_CHECK(s.hooks[0] == 1 && s.hooks[1] == (target == 0 ? 0u : 1u) &&
                  s.hooks[3] == (target == 0 ? 0u : 1u) && s.hooks[4] == 1 && s.destroyed == 1 &&
                  s.ownerStarts == 1);
        JET_CHECK(f.Close());
    }
}

JET_TEST(
    "Components constructor exceptions and rejected native binder restore bytes key and command reservations") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<ThrowingComponent>();
    };
    PlayLimits l;
    l.maxCommands = 1;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    auto& w = A::State(*s.receiver);
    const auto bytes = A::Bytes(w);
    const auto alive = f.Host().Runtime().Objects().AliveCount();
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentSpawnDesc d;
        d.key = "retry";
        for (unsigned failure = 0; failure < 3; ++failure) {
            auto rejected =
                failure < 2 ? s.receiver->AddComponent<ThrowingComponent>(d, s, failure == 1)
                            : w.CreateComponent(
                                  s.owner, TestComponent::StaticClass(), sizeof(TestComponent), d,
                                  +[](void*) -> Core::Owned<ObjectRuntime::Object> {
                                      return std::make_unique<OtherTestComponent>();
                                  },
                                  nullptr);
            JET_CHECK(!rejected && !rejected.component.IsValid() && A::Bytes(w) == bytes &&
                      f.Host().Runtime().Objects().AliveCount() == alive);
            JET_CHECK(rejected.result.Code() == (failure == 0 ? Core::RuntimeResultCode::GameFailure
                                                 : failure == 1
                                                     ? Core::RuntimeResultCode::CapacityExceeded
                                                     : Core::RuntimeResultCode::InvalidArgument));
        }
        auto made = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(made && s.constructors == 3 && s.destroyed == 2);
        s.a = made.component;
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a));
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0) && A::Bytes(w) == bytes);
    JET_CHECK(f.Close());
}
