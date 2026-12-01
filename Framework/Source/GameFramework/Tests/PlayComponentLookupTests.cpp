#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include <thread>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
namespace {
using A = PlayComponentTestAccess;
void Pair(ComponentScenario& s) {
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        s.root = b.Root();
        ComponentSpawnDesc d;
        d.key = "first";
        auto a = b.AddComponent<TestComponent>(d, s);
        if (!a)
            return a.result;
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
}
}
JET_TEST(
    "Components lookup Pending typed keys creation order root Ending and unchanged insufficient output") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    A::Member(w, s.a).phase = ComponentPhase::Pending;
    A::Member(w, s.b).phase = ComponentPhase::Pending;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(call.Result());
        auto& o = *s.receiver;
        auto a = o.FindComponent<TestComponent>(s.a);
        JET_CHECK(a && a.state == PlayReferenceState::Pending && !a.borrow);
        JET_CHECK(!o.FindComponent<SceneComponent>(s.a));
        JET_CHECK(o.FindComponentByKey<TestComponent>("first").component == s.a);
        JET_CHECK(o.FindComponentByKey<TestComponent>("missing").result.Code() ==
                  Core::RuntimeResultCode::NotFound);
        PlayComponentRef list[3] = {s.b, s.b, s.b};
        auto small = o.FindComponents<PlayComponent>(list, 2);
        JET_CHECK(!small && small.required == 3 && small.written == 0 && list[0] == s.b &&
                  list[1] == s.b);
        JET_CHECK(!o.FindComponents<PlayComponent>(nullptr, 1));
        auto all = o.FindComponents<PlayComponent>(list, 3);
        JET_CHECK(all && all.written == 3 && list[0] == s.root && list[1] == s.a && list[2] == s.b);
        A::Member(w, s.a).phase = ComponentPhase::Ending;
        auto ending = o.FindComponent<TestComponent>(s.a);
        JET_CHECK(ending && ending.state == PlayReferenceState::Ending && !ending.borrow);
        JET_CHECK(o.FindComponents<TestComponent>(list, 3).written == 2);
        auto& record = A::Member(w, s.a);
        auto saved = record.id;
        record.id.generation++;
        auto expired = o.FindComponent<TestComponent>(s.a);
        JET_CHECK(expired && expired.state == PlayReferenceState::Expired && !expired.borrow);
        record.id = saved;
        JET_CHECK(o.InspectComponent(A::Hint(s.b, UINT32_MAX)).component == s.b);
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components initial Start Ready exception requires exact owner or later same owner component and expires borrows") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    A::Pending(w, s.owner);
    A::Ready(w, s.a);
    A::Member(w, s.b).phase = ComponentPhase::Prepared;
    A::Member(w, s.b).flags &= static_cast<std::uint16_t>(~ComponentStarted);
    PlayComponentBorrow<TestComponent> saved;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Start);
        CallbackIssuer issuer(A::Arena(w), s.owner.Object());
        auto a = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(a && a.borrow);
        JET_CHECK(a.borrow.Use([](TestComponent& c) {
            JET_CHECK(c.value == 17);
            return Core::RuntimeResult::Success();
        }));
        saved = std::move(a.borrow);
    }
    JET_CHECK(saved.Use([](TestComponent&) { return Core::RuntimeResult::Success(); }).Code() ==
              Core::RuntimeResultCode::Cancelled);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Start);
        CallbackIssuer issuer(A::Arena(w), A::Issuer(w, s.b));
        auto* peer = A::Member(w, s.b).object;
        auto a = peer->FindComponentByKey<TestComponent>("first");
        JET_CHECK(a && a.borrow);
        JET_CHECK(a.borrow.Use([](TestComponent&) { return Core::RuntimeResult::Success(); }));
        auto self = peer->FindComponent<TestComponent>(s.b);
        JET_CHECK(self && self.state == PlayReferenceState::Pending && !self.borrow);
    }
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Prepare);
        CallbackIssuer issuer(A::Arena(w), s.owner.Object());
        JET_CHECK(s.receiver->FindComponent<TestComponent>(s.a).state ==
                  PlayReferenceState::Pending);
    }
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Start);
        JET_CHECK(s.receiver->FindComponent<TestComponent>(s.a).state ==
                  PlayReferenceState::Pending);
    }
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    std::thread worker([&] { code = s.receiver->InspectComponent(s.a).result.Code(); });
    worker.join();
    JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(f.Close());
}
JET_TEST("Components foreign owner ref rejects even if the native component hint and type match") {
    ComponentScenario s, t;
    Pair(s);
    Pair(t);
    GameFrameworkFixture f, g;
    JET_CHECK(OpenComponents(f, s) && OpenComponents(g, t));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto bad = s.receiver->FindComponent<TestComponent>(t.a);
        JET_CHECK(!bad && bad.result.Code() == Core::RuntimeResultCode::InvalidArgument);
    }
    JET_CHECK(f.Close() && g.Close());
}
JET_TEST(
    "Components visitor unwinding restores stage and ending issuer cannot regain sibling or owner authority") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    A::Ready(w, s.a);
    A::Ready(w, s.b);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found && found.borrow);
        bool threw = false;
        try {
            found.borrow.Use(
                [](TestComponent&) -> Core::RuntimeResult { throw std::runtime_error("visitor"); });
        } catch (const std::runtime_error&) {
            threw = true;
        }
        JET_CHECK(threw && A::Arena(w).OwnedSlot(A::Key(w))->stage == Stage::GameFrame);
        JET_CHECK(found.borrow.Use([&](TestComponent& c) {
            auto saved = c.FindComponent<TestComponent>(s.b);
            JET_CHECK(saved && saved.borrow);
            A::Member(w, s.a).phase = ComponentPhase::Ending;
            JET_CHECK(
                saved.borrow.Use([](TestComponent&) { return Core::RuntimeResult::Success(); })
                    .Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(s.receiver->FindComponent<TestComponent>(s.b).result.Code() ==
                      Core::RuntimeResultCode::Cancelled);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components nested sibling facade retains its receiver as well as the current outer component issuer") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    A::Ready(w, s.a);
    A::Ready(w, s.b);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto outer = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(outer && outer.borrow);
        JET_CHECK(outer.borrow.Use([&](TestComponent& a) {
            auto target = a.FindComponent<TestComponent>(s.b);
            JET_CHECK(target && target.borrow);
            JET_CHECK(target.borrow.Use([&](TestComponent& b) {
                auto saved = b.FindComponent<TestComponent>(s.a);
                JET_CHECK(saved && saved.borrow);
                A::Member(w, s.b).phase = ComponentPhase::Ending;
                JET_CHECK(
                    saved.borrow.Use([](TestComponent&) { return Core::RuntimeResult::Success(); })
                        .Code() == Core::RuntimeResultCode::Cancelled);
                JET_CHECK(b.FindComponent<TestComponent>(s.a).result.Code() ==
                          Core::RuntimeResultCode::Cancelled);
                return Core::RuntimeResult::Success();
            }));
            auto stillLive = a.FindComponent<TestComponent>(s.a);
            JET_CHECK(stillLive && stillLive.borrow);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
