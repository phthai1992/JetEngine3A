#include "PlayComponentTestFixture.h"
#include "ClassRegistry.h"
#include "TestFramework.h"
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
JET_TEST("Components native owned and registered unbound admission cannot publish identity") {
    ComponentScenario s;
    ObjectRuntime::ObjectTable table;
    auto id = table.Create<TestComponent>(s);
    JET_CHECK(!id.IsValid() && s.constructors == 1 && s.destroyed == 1);
    TestComponent external(s);
    JET_CHECK(!table.Control().Register(external).IsValid() && !external.Id().IsValid());
}
JET_TEST(
    "Components registered admission copies keys and rejects invalid duplicate unregistered inputs before constructors") {
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        s.root = b.Root();
        char key[] = "health";
        ComponentSpawnDesc d;
        d.key = key;
        auto a = b.AddComponent<TestComponent>(d, s);
        JET_CHECK(a);
        s.a = a.component;
        key[0] = 'x';
        PlayComponentRef copy;
        JET_CHECK(b.ReferenceByKey("health", copy) && copy == s.a);
        const auto born = s.constructors;
        for (auto text : {"health", "@root", "@custom", "Bad", "a-b", ""}) {
            d.key = text;
            auto rejected = b.AddComponent<TestComponent>(d, s);
            JET_CHECK(!rejected && !rejected.component.IsValid());
        }
        d.key = "unregistered";
        auto absent = b.AddComponent<OtherTestComponent>(d);
        JET_CHECK(!absent && absent.result.Code() == Core::RuntimeResultCode::NotFound);
        d.key = "behavior_scene";
        d.scene = ScenePlacementDesc{};
        JET_CHECK(!b.AddComponent<TestComponent>(d, s));
        JET_CHECK(s.constructors == born);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(s.composes == 1 && s.root.IsValid() && s.a.Owner() == s.owner && s.constructors == 1);
    JET_CHECK(f.Close() && s.destroyed == 1);
}
JET_TEST(
    "Components root and aggregate owner admission reject capacity before either constructor") {
    for (int mode = 0; mode < 4; ++mode) {
        ComponentScenario s;
        PlayLimits l;
        if (mode == 0)
            l.maxComponents = 0;
        else if (mode == 1)
            l.maxComponentsPerOwner = 0;
        else if (mode == 2)
            l.nativeObjectBytes = sizeof(ComponentOwner) + sizeof(SceneComponent) - 1;
        else
            l.maxCreationSequence = 2;
        GameFrameworkFixture f;
        auto r = OpenComponents(f, s, l);
        JET_CHECK(!r && r.Code() == Core::RuntimeResultCode::CapacityExceeded && !s.receiver &&
                  !s.owner.IsValid());
        JET_CHECK(f.Close());
    }
}
JET_TEST(
    "Components per owner root consumes a slot and rejected addition executes no constructor") {
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "health";
        auto a = b.AddComponent<TestComponent>(d, s);
        JET_CHECK(!a && a.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  s.constructors == 0);
        return Core::RuntimeResult::Success();
    };
    PlayLimits l;
    l.maxComponentsPerOwner = 1;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components second root admission failure retains the unexposed provisional owner charge until safe reap") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto* original = s.receiver;
    auto& w = PlayComponentTestAccess::State(*original);
    const auto before = PlayComponentTestAccess::Bytes(w);
    {
        Invocation call(PlayComponentTestAccess::Arena(w), PlayComponentTestAccess::Key(w),
                        Stage::GameFrame);
        auto result = w.Create(
            ComponentOwner::StaticClass(), sizeof(ComponentOwner), {},
            +[](void* p) -> Core::Owned<ObjectRuntime::Object> {
                return std::make_unique<ComponentOwner>(*static_cast<ComponentScenario*>(p));
            },
            &s, {},
            +[](void*) -> Core::Owned<ObjectRuntime::Object> {
                throw std::runtime_error("injected second admission failure");
            });
        JET_CHECK(!result && !result.object.IsValid() &&
                  PlayComponentTestAccess::Bytes(w) == before + sizeof(ComponentOwner));
        JET_CHECK(f.Host().Runtime().Objects().AliveCount() == 3);
        s.receiver = original;
    }
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(PlayComponentTestAccess::Bytes(w) == before);
    JET_CHECK(f.Close());
}
JET_TEST("Components scene initial graph rejects cycles before owner Prepare") {
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario&) {
        ComponentSpawnDesc d;
        d.key = "one";
        auto a = b.AddComponent<SceneComponent>(d);
        d.key = "two";
        auto c = b.AddComponent<SceneComponent>(d);
        JET_CHECK(a && c);
        ScenePlacementDesc p;
        p.parent = c.component;
        JET_CHECK(b.SetScenePlacement(a.component, p));
        p.parent = a.component;
        return b.SetScenePlacement(c.component, p);
    };
    GameFrameworkFixture f;
    JET_CHECK(!OpenComponents(f, s) && s.composes == 1);
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components ordinary owner Add copies settings without synchronous component hooks or owner restart") {
    ComponentScenario s;
    s.prepare = +[](PlayObject& o, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "runtime";
        d.updateEnabled = true;
        auto a = o.AddComponent<TestComponent>(d, s);
        JET_CHECK(a);
        s.a = a.component;
        auto found = o.FindComponent<TestComponent>(s.a);
        JET_CHECK(found && found.state == PlayReferenceState::Pending && !found.borrow);
        auto& c = PlayComponentTestAccess::Member(PlayComponentTestAccess::State(o), s.a);
        JET_CHECK((c.flags & ComponentDesiredUpdate) && !(c.flags & ComponentPrepareEntered));
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(s.constructors == 1 && s.composes == 1);
    JET_CHECK(f.Host().Tick(0) && s.composes == 1);
    JET_CHECK(f.Close() && s.destroyed == 1);
}
JET_TEST(
    "Components registration shares type ceiling and rejects wrong family base metadata and conflicting names") {
    ScriptScenario s;
    s.initial = {false, false, false, false};
    s.configure = +[](PlayTypeRegistry& t) {
        JET_CHECK(t.RegisterComponent<TestComponent>() && t.RegisterComponent<TestComponent>());
        JET_CHECK(!t.RegisterClass(TestComponent::StaticClass()) &&
                  !t.RegisterComponentClass(ComponentOwner::StaticClass()) &&
                  !t.RegisterComponentClass(PlayComponent::StaticClass()));
        static const ObjectRuntime::ClassInfo conflict{
            "TestComponent", &PlayComponent::StaticClass(), sizeof(TestComponent), nullptr};
        JET_CHECK(!t.RegisterComponentClass(conflict));
        return Core::RuntimeResult::Success();
    };
    PlayLimits l;
    l.maxTypes = 2;
    GameFrameworkFixture f;
    auto r = OpenScript(f, s, l);
    JET_CHECK(!r && r.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(f.Close());
}
JET_TEST("Components ordinary Add reserves the shared command allowance before construction") {
    ComponentScenario s;
    s.prepare = +[](PlayObject& o, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "denied";
        auto r = o.AddComponent<TestComponent>(d, s);
        JET_CHECK(!r && r.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  s.constructors == 0);
        return Core::RuntimeResult::Success();
    };
    PlayLimits l;
    l.maxCommands = 0;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, l));
    JET_CHECK(f.Close());
}
JET_TEST("Components and owners reject candidate due boundary overflow before construction") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto* receiver = s.receiver;
    auto& w = PlayComponentTestAccess::State(*receiver);
    const auto boundary = PlayComponentTestAccess::Boundary(w);
    {
        Invocation call(PlayComponentTestAccess::Arena(w), PlayComponentTestAccess::Key(w),
                        Stage::GameFrame);
        PlayComponentTestAccess::Boundary(w, UINT64_MAX - 1, true);
        ComponentSpawnDesc d;
        d.key = "overflow";
        auto component = receiver->AddComponent<TestComponent>(d, s);
        auto owner = s.world.Create<ComponentOwner>({}, s);
        PlayComponentTestAccess::Boundary(w, boundary, false);
        const bool unconstructed = s.receiver == receiver;
        s.receiver = receiver;
        JET_CHECK(!component && !owner &&
                  component.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  owner.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  s.constructors == 0 && unconstructed);
    }
    JET_CHECK(f.Close());
}
