#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include <vector>
#include <algorithm>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
namespace {
std::vector<unsigned> events;
unsigned updates = 0;
class InitialScene final : public SceneComponent {
    JET_OBJECT_BODY(InitialScene, SceneComponent)
public:
    explicit InitialScene(unsigned label) : label_(label) {
    }

protected:
    Core::RuntimeResult OnPrepare() override {
        events.push_back(label_);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        events.push_back(label_ + 10);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        events.push_back(label_ + 20);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        events.push_back(label_ + 30);
        return Core::RuntimeResult::Success();
    }

private:
    unsigned label_;
};
JET_OBJECT_IMPL_NO_FACTORY(InitialScene, SceneComponent)
void Defaults(ComponentScenario& s) {
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "active";
        d.updateEnabled = true;
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        if (!a)
            return a.result;
        d.key = "passive";
        d.updateEnabled = false;
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
}
}
JET_TEST(
    "Component initial hooks precede owner hooks with Ready only in Start and independent update flags") {
    events.clear();
    updates = 0;
    ComponentScenario s;
    Defaults(s);
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        events.push_back(h);
        if (h == 1) {
            auto a = c.FindComponent<TestComponent>(s.a);
            JET_CHECK(a);
        }
        if (h == 2) {
            ++updates;
            return c.SetUpdateEnabled(false);
        }
        return Core::RuntimeResult::Success();
    };
    s.prepare = +[](PlayObject& o, ComponentScenario& s) {
        events.push_back(10);
        JET_CHECK(o.FindComponent<TestComponent>(s.a).state == PlayReferenceState::Pending);
        return Core::RuntimeResult::Success();
    };
    s.start = +[](PlayObject& o, ComponentScenario& s) {
        events.push_back(11);
        auto a = o.FindComponent<TestComponent>(s.a);
        JET_CHECK(a && a.borrow);
        return a.borrow.Use([](TestComponent& c) {
            c.value = 29;
            return Core::RuntimeResult::Success();
        });
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(events == std::vector<unsigned>({0, 0, 10, 1, 1, 11}));
    JET_CHECK(f.Host().Tick(0) && updates == 0);
    JET_CHECK(f.Host().Tick(0.1f) && updates == 1);
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0.1f) && updates == 1);
    JET_CHECK(f.Close());
    JET_CHECK(s.destroyed == 2);
    auto firstRelease = std::find(events.begin(), events.end(), 4u);
    JET_CHECK(firstRelease != events.end());
    JET_CHECK(std::count(events.begin(), firstRelease, 3u) == 2 &&
              std::count(firstRelease, events.end(), 3u) == 0);
}
JET_TEST("Component initial Prepare failure pairs Release without Start or Stop") {
    events.clear();
    ComponentScenario s;
    Defaults(s);
    s.componentHook = +[](PlayComponent&, ComponentScenario&, unsigned h, float) {
        events.push_back(h);
        return h == 0 ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                     "Component.PrepareControl", "failed")
                      : Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(!OpenComponents(f, s));
    JET_CHECK(f.Close());
    JET_CHECK(events == std::vector<unsigned>({0, 4}));
    JET_CHECK(s.destroyed == 2);
}
JET_TEST(
    "Component initial forward-parent scene composition prepares starts and closes in graph order") {
    events.clear();
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<InitialScene>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "child";
        auto child = b.AddComponent<InitialScene>(d, 2u);
        s.a = child.component;
        if (!child)
            return child.result;
        d.key = "parent";
        auto parent = b.AddComponent<InitialScene>(d, 1u);
        s.b = parent.component;
        if (!parent)
            return parent.result;
        ScenePlacementDesc p;
        p.parent = parent.component;
        return b.SetScenePlacement(child.component, p);
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(events == std::vector<unsigned>({1, 2, 11, 12}));
    JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount() == 3);
    JET_CHECK(f.Close());
    JET_CHECK(events == std::vector<unsigned>({1, 2, 11, 12, 22, 21, 32, 31}));
}
