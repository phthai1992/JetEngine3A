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
        ComponentSpawnDesc d;
        d.key = "first";
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
}
}
JET_TEST(
    "Components getters copy exact identity and FindOwner remains Pending during initial component Start") {
    ComponentScenario s;
    Pair(s);
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned hook, float) {
        JET_CHECK(c.Reference().Object() == c.Id() && c.GetOwnerRef() == s.owner &&
                  c.Reference().Owner() == s.owner);
        JET_CHECK(c.GetKey().View() == (c.Reference() == s.a ? "first" : "second"));
        if (hook == 1) {
            auto owner = c.FindOwner<ComponentOwner>();
            JET_CHECK(owner && owner.state == PlayReferenceState::Pending && !owner.borrow);
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components Ending issuer cancels saved and reacquired World Level input owner and game manager authority") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame,
                        &EngineRuntime::SessionInput(f.Host().Runtime()));
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found.borrow);
        JET_CHECK(found.borrow.Use([&](TestComponent& c) {
            auto world = c.GetWorld();
            auto level = c.GetLevel();
            auto input = c.Input();
            auto manager = c.GetLevelManager();
            auto game = s.game->GetLevelManager();
            auto owner = c.FindOwner<ComponentOwner>();
            PlayContentStatistics stats;
            Application::InputSnapshot sample;
            JET_CHECK(world.IsOpen() && level.IsOpen() && input.ReadSnapshot(sample) &&
                      manager.ContentStatistics(stats) && game.ContentStatistics(stats) &&
                      owner.borrow);
            A::Member(w, s.a).phase = ComponentPhase::Ending;
            JET_CHECK(world.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(level.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(input.ReadSnapshot(sample).Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(manager.ContentStatistics(stats).Code() ==
                          Core::RuntimeResultCode::Cancelled &&
                      game.ContentStatistics(stats).Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(
                !owner.borrow.Use([](ComponentOwner&) { return Core::RuntimeResult::Success(); }));
            JET_CHECK(!c.GetWorld().Inspect(s.owner) && !c.GetLevel().Inspect(s.owner) &&
                      !c.FindOwner<ComponentOwner>());
            JET_CHECK(!c.GetLevelManager().ContentStatistics(stats) &&
                      !s.receiver->GetLevelManager().ContentStatistics(stats) &&
                      !s.game->GetLevelManager().ContentStatistics(stats));
            JET_CHECK(!s.game->GetWorld().Inspect(s.owner) && !s.game->ContentStatistics(stats));
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
JET_TEST("Components nested owner visitor retains captured peer issuer alongside outer component") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto first = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(first.borrow.Use([&](TestComponent& a) {
            auto second = a.FindComponent<TestComponent>(s.b);
            JET_CHECK(second.borrow.Use([&](TestComponent& b) {
                auto owner = b.FindOwner<ComponentOwner>();
                JET_CHECK(owner.borrow);
                JET_CHECK(owner.borrow.Use([&](ComponentOwner& o) {
                    auto saved = o.GetWorld();
                    A::Member(w, s.b).phase = ComponentPhase::Ending;
                    JET_CHECK(!saved.Inspect(s.owner) && !o.GetWorld().Inspect(s.owner));
                    PlayContentStatistics stats;
                    JET_CHECK(!s.game->GetLevelManager().ContentStatistics(stats));
                    return Core::RuntimeResult::Success();
                }));
                return Core::RuntimeResult::Success();
            }));
            JET_CHECK(a.FindComponent<TestComponent>(s.a).borrow);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components World and manager derived facades retain a saved peer receiver after its visitor unwinds") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto first = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(first.borrow.Use([&](TestComponent& a) {
            PlayLevel worldLevel, managerLevel;
            PlayObjectBorrow<ComponentOwner> owner;
            auto second = a.FindComponent<TestComponent>(s.b);
            JET_CHECK(second.borrow.Use([&](TestComponent& b) {
                worldLevel = b.GetWorld().PersistentLevel();
                auto manager = b.GetLevelManager();
                JET_CHECK(manager.GetPersistentLevel(managerLevel));
                owner = std::move(b.GetWorld().Find<ComponentOwner>(s.owner).borrow);
                JET_CHECK(owner && worldLevel.IsOpen() && managerLevel.IsOpen());
                return Core::RuntimeResult::Success();
            }));
            A::Member(w, s.b).phase = ComponentPhase::Ending;
            JET_CHECK(
                worldLevel.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled &&
                managerLevel.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(
                owner.Use([](ComponentOwner&) { return Core::RuntimeResult::Success(); }).Code() ==
                Core::RuntimeResultCode::Cancelled);
            JET_CHECK(a.FindOwner<ComponentOwner>().borrow);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components owner invalidation revokes an otherwise Ready component and forged hints grant no authority") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto issuer = A::Issuer(w, s.a);
        issuer.componentHint = UINT32_MAX;
        issuer.ownerHint = UINT32_MAX;
        JET_CHECK(w.ValidateIssuer(issuer));
        auto forged = issuer;
        forged.owner.generation++;
        JET_CHECK(!w.ValidateIssuer(forged));
        forged = issuer;
        forged.component.generation++;
        JET_CHECK(!w.ValidateIssuer(forged));
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found.borrow.Use([&](TestComponent& c) {
            JET_CHECK(!c.FindOwner<CountedPlayObject>());
            A::Owner(w, s.owner).phase = RecordPhase::Ending;
            JET_CHECK(c.FindOwner<ComponentOwner>().result.Code() ==
                          Core::RuntimeResultCode::Cancelled &&
                      !c.GetWorld().IsOpen());
            PlayContentStatistics stats;
            JET_CHECK(!c.GetLevelManager().ContentStatistics(stats));
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Components copied facades and owner borrows expire and wrong thread checks precede provider access") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    PlayWorld world;
    PlayLevel level;
    PlayInputView input;
    PlayLevelManager manager;
    PlayObjectBorrow<ComponentOwner> owner;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        TestComponent* component = nullptr;
        JET_CHECK(found.borrow.Use([&](TestComponent& c) {
            component = &c;
            world = c.GetWorld();
            level = c.GetLevel();
            input = c.Input();
            manager = c.GetLevelManager();
            owner = std::move(c.FindOwner<ComponentOwner>().borrow);
            return Core::RuntimeResult::Success();
        }));
        std::exception_ptr failure;
        std::thread worker([&] {
            try {
                PlayContentStatistics stats;
                Application::InputSnapshot sample;
                JET_CHECK(world.Inspect(s.owner).result.Code() ==
                              Core::RuntimeResultCode::ThreadViolation &&
                          level.Inspect(s.owner).result.Code() ==
                              Core::RuntimeResultCode::ThreadViolation);
                JET_CHECK(manager.ContentStatistics(stats).Code() ==
                              Core::RuntimeResultCode::ThreadViolation &&
                          input.ReadSnapshot(sample).Code() ==
                              Core::RuntimeResultCode::ThreadViolation);
                JET_CHECK(component->FindOwner<ComponentOwner>().result.Code() ==
                          Core::RuntimeResultCode::ThreadViolation);
                JET_CHECK(component->RequestRemove().result.Code() ==
                          Core::RuntimeResultCode::ThreadViolation);
                JET_CHECK(s.receiver->RequestRemoveComponent(s.a).result.Code() ==
                          Core::RuntimeResultCode::ThreadViolation);
                JET_CHECK(!component->Reference().IsValid() && !component->GetOwnerRef().IsValid());
            } catch (...) {
                failure = std::current_exception();
            }
        });
        worker.join();
        if (failure)
            std::rethrow_exception(failure);
    }
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayContentStatistics stats;
        Application::InputSnapshot sample;
        JET_CHECK(world.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled &&
                  level.Inspect(s.owner).result.Code() == Core::RuntimeResultCode::Cancelled);
        JET_CHECK(manager.ContentStatistics(stats).Code() == Core::RuntimeResultCode::Cancelled &&
                  input.ReadSnapshot(sample).Code() == Core::RuntimeResultCode::Cancelled);
        JET_CHECK(
            owner.Use([](ComponentOwner&) { return Core::RuntimeResult::Success(); }).Code() ==
            Core::RuntimeResultCode::Cancelled);
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components public self removal expires owner and game getters on the same visitor stack") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto found = s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(found.borrow.Use([&](TestComponent& c) {
            auto world = c.GetWorld();
            auto level = c.GetLevel();
            auto input = c.Input();
            auto manager = c.GetLevelManager();
            auto owner = c.FindOwner<ComponentOwner>();
            JET_CHECK(c.RequestRemove());
            PlayContentStatistics stats;
            Application::InputSnapshot sample;
            JET_CHECK(!world.Inspect(s.owner) && !level.Inspect(s.owner) &&
                      !input.ReadSnapshot(sample) && !manager.ContentStatistics(stats));
            JET_CHECK(
                !owner.borrow.Use([](ComponentOwner&) { return Core::RuntimeResult::Success(); }));
            JET_CHECK(!c.FindOwner<ComponentOwner>() &&
                      !s.receiver->GetLevelManager().ContentStatistics(stats) &&
                      !s.game->GetLevelManager().ContentStatistics(stats));
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Host().Tick(0) && f.Close());
}
