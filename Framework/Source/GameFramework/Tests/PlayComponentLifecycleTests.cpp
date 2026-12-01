#include "PlayComponentTestFixture.h"
#include "LevelManagerTestFixture.h"
#include "../Private/PlayComponentDispatcher.h"
#include "../Private/PlayDispatcher.h"
#include "TestFramework.h"
#include <vector>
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
        d.updateEnabled = true;
        auto a = b.AddComponent<TestComponent>(d, s);
        s.a = a.component;
        if (!a)
            return a.result;
        d.key = "second";
        auto c = b.AddComponent<TestComponent>(d, s);
        s.b = c.component;
        return c.result;
    };
}
struct CandidateWitness {
    std::array<PlayComponentRef, 8> refs{};
    PlayContentRequestId command{};
    unsigned starts = 0, stops = 0, releases = 0;
    bool issued = false, failStop = false;
};
CandidateWitness* candidate = nullptr;
class CandidateComponent final : public PlayComponent {
    JET_OBJECT_BODY(CandidateComponent, PlayComponent)
public:
    explicit CandidateComponent(Asset::AssetId asset) : asset_(asset) {
    }

private:
    Core::RuntimeResult OnStart() override {
        ++candidate->starts;
        candidate->refs[asset_.bytes[0]] = Reference();
        auto levels = GetLevelManager();
        PlayLevel own, peer;
        PlayContentStatistics stats;
        JET_CHECK(levels.GetLevel(asset_, own) && levels.ContentStatistics(stats));
        JET_CHECK(
            levels.GetLevel(asset_ == ManagerAsset(1) ? ManagerAsset(3) : ManagerAsset(1), peer)
                .Code() == Core::RuntimeResultCode::InvalidTransition);
        JET_CHECK(activeManagerProbe->game->GetLevelManager().TrimContentCache().Code() ==
                  Core::RuntimeResultCode::InvalidTransition);
        if (asset_ == ManagerAsset(3)) {
            auto r = levels.LoadStreamLevel(ManagerAsset(4));
            JET_CHECK(r);
            candidate->command = r.operation;
            candidate->issued = true;
            JET_CHECK(activeManagerProbe->prepares[4] == 0 &&
                      activeManagerProbe->populates[4] == 0);
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++candidate->stops;
        return candidate->failStop
                   ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                  "Component.Stop.Retained",
                                                  "Expected cleanup failure.")
                   : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        ++candidate->releases;
        return Core::RuntimeResult::Success();
    }
    Asset::AssetId asset_;
};
JET_OBJECT_IMPL_NO_FACTORY(CandidateComponent, PlayComponent)
}

JET_TEST(
    "Components initial Start exception is same owner only while native BeginPlay precedes Start") {
    ComponentScenario s;
    Pair(s);
    std::vector<unsigned> events;
    s.context = &events;
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        auto& e = *static_cast<std::vector<unsigned>*>(s.context);
        e.push_back(h);
        if (h == 0) {
            auto peer = c.FindComponent<TestComponent>(s.a);
            JET_CHECK(peer && peer.state == PlayReferenceState::Pending && !peer.borrow);
        }
        if (h == 1) {
            auto& w = A::State(*s.receiver);
            JET_CHECK(A::Native(w).Phase() == World::WorldPhase::Playing);
            auto self = c.FindComponent<TestComponent>(c.Reference());
            JET_CHECK(self && self.state == PlayReferenceState::Pending && !self.borrow);
            auto owner = c.FindOwner<PlayObject>();
            JET_CHECK(owner && !owner.borrow);
            if (c.Reference() == s.b) {
                auto earlier = c.FindComponent<TestComponent>(s.a);
                JET_CHECK(earlier && earlier.borrow);
            }
        }
        return Core::RuntimeResult::Success();
    };
    s.prepare = +[](PlayObject&, ComponentScenario& s) {
        static_cast<std::vector<unsigned>*>(s.context)->push_back(10);
        return Core::RuntimeResult::Success();
    };
    s.start = +[](PlayObject& o, ComponentScenario& s) {
        static_cast<std::vector<unsigned>*>(s.context)->push_back(11);
        JET_CHECK(o.FindComponent<TestComponent>(s.a).borrow &&
                  o.FindComponent<TestComponent>(s.b).borrow);
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(events == std::vector<unsigned>({0, 0, 10, 1, 1, 11}));
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components dynamic Prepare and Start failure contain the new member and preserve independent updates") {
    for (unsigned failed : {0u, 1u}) {
        ComponentScenario s;
        Pair(s);
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s));
        auto& w = A::State(*s.receiver);
        PlayComponentRef added;
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            ComponentSpawnDesc d;
            d.key = "failed";
            d.updateEnabled = true;
            auto r = s.receiver->AddComponent<TestComponent>(d, s);
            JET_CHECK(r);
            added = r.component;
        }
        struct Control {
            unsigned hook;
            PlayComponentRef ref;
        };
        Control control{failed, added};
        s.context = &control;
        s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
            auto& control = *static_cast<Control*>(s.context);
            return c.Reference() == control.ref && h == control.hook
                       ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                      "Component.Dynamic", "Injected failure.")
                       : Core::RuntimeResult::Success();
        };
        JET_CHECK(f.Host().Tick(.01) && f.Host().Tick(.01));
        JET_CHECK(s.hooks[2] == 4 && s.hooks[3] == 0 && s.hooks[4] == 1 && s.destroyed == 1 &&
                  s.ownerStarts == 1 && s.ownerStops == 0);
        JET_CHECK(f.Close() && s.hooks[3] == 2 && s.hooks[4] == 3);
    }
}

JET_TEST(
    "Components scene Update failure ends its pending descendants while an independent branch continues") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<TestSceneComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "branch";
        d.updateEnabled = true;
        auto a = b.AddComponent<TestSceneComponent>(d, s);
        s.a = a.component;
        if (!a)
            return a.result;
        d.key = "peer";
        auto peer = b.AddComponent<TestComponent>(d, s);
        s.b = peer.component;
        return peer.result;
    };
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        if (c.Reference() == s.a && h == 2) {
            auto owner = c.FindOwner<ComponentOwner>();
            JET_CHECK(owner.borrow.Use([&](ComponentOwner& o) {
                ComponentSpawnDesc d;
                d.key = "pending_child";
                d.scene = ScenePlacementDesc{};
                d.scene->parent = s.a;
                auto r = o.AddComponent<TestSceneComponent>(d, s);
                s.root = r.component;
                return r.result;
            }));
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Component.SceneUpdate",
                                                "Injected subtree failure.");
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    JET_CHECK(f.Host().Tick(.01) && f.Host().Tick(0));
    JET_CHECK(s.destroyed == 2 && s.hooks[0] == 2 && s.hooks[3] == 1 && s.ownerStops == 0 &&
              s.hooks[2] == 2);
    JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount() == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components root failure containment closes its owner and every owned component with first cause") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    // Fault the built-in root dispatch outcome through the private containment
    // seam; the built-in no-op root has no user-defined throwing hook.
    auto& root = A::Member(w, s.receiver->GetRootComponent());
    PlayComponentDispatcher::Fail(w, root, PlayEndReason::UpdateFailed);
    JET_CHECK(A::Owner(w, s.owner).phase == RecordPhase::Ending &&
              root.reason == PlayEndReason::UpdateFailed);
    JET_CHECK(PlayDispatcher::Drain(w));
    JET_CHECK(s.ownerStops == 1 && s.ownerReleases == 1 && s.hooks[3] == 2 && s.hooks[4] == 2);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Components candidate Start inherits own Level ceiling and intent commits later or cancels on rollback") {
    for (bool rollback : {false, true}) {
        CandidateWitness witness;
        candidate = &witness;
        ManagerProbe p;
        p.failCandidate = rollback;
        p.configure = +[](PlayTypeRegistry& t) {
            return t.RegisterComponent<CandidateComponent>();
        };
        p.compose = +[](ComponentBuilder& b, Asset::AssetId a) {
            ComponentSpawnDesc d;
            d.key = "candidate";
            return b.AddComponent<CandidateComponent>(d, a).result;
        };
        ManagerFixture f;
        JET_CHECK(f.Open(p));
        f.Ready();
        EngineRuntime::LevelRequestReceipt receipt;
        JET_CHECK(f.runtime->RequestLevel(2, EngineRuntime::LevelTarget::Active, receipt));
        for (unsigned i = 0; i < 5 && !witness.issued; ++i)
            JET_CHECK(f.Tick());
        JET_CHECK(witness.issued);
        auto id = witness.command;
        EngineRuntime::LevelOperationStatus status;
        for (unsigned i = 0; i < 10; ++i) {
            JET_CHECK(f.runtime->LevelStatus(
                {id.domain, id.world, id.attempt, id.slot, id.generation}, status));
            if (status.state == EngineRuntime::ContentOperationState::Succeeded ||
                status.state == EngineRuntime::ContentOperationState::Cancelled)
                break;
            JET_CHECK(f.Tick());
        }
        JET_CHECK(status.state == (rollback ? EngineRuntime::ContentOperationState::Cancelled
                                            : EngineRuntime::ContentOperationState::Succeeded));
        if (rollback)
            JET_CHECK(p.prepares[4] == 0 && p.populates[4] == 0 && witness.stops == 1 &&
                      witness.releases == 1);
        const auto closed = witness.refs[3];
        JET_CHECK(!f.runtime->Objects().Resolve(closed.Object()) == rollback);
        if (!rollback) {
            JET_CHECK(f.runtime->RequestLevel(2, EngineRuntime::LevelTarget::Unloaded, receipt));
            for (unsigned i = 0; i < 8 && f.runtime->Objects().Resolve(closed.Object()); ++i)
                JET_CHECK(f.Tick());
            JET_CHECK(!f.runtime->Objects().Resolve(closed.Object()) &&
                      f.runtime->Objects().Resolve(witness.refs[1].Object()));
        }
        JET_CHECK(f.runtime->FinalizeShutdown());
        JET_CHECK(witness.stops == witness.starts && witness.releases == witness.starts);
    }
}
JET_TEST(
    "Components safe Stop error survives retained provider close without replay or premature lease release") {
    CandidateWitness witness;
    candidate = &witness;
    witness.failStop = true;
    ManagerProbe p;
    p.retainProvider = true;
    p.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<CandidateComponent>();
    };
    p.compose = +[](ComponentBuilder& b, Asset::AssetId a) {
        ComponentSpawnDesc d;
        d.key = "retained";
        return b.AddComponent<CandidateComponent>(d, a).result;
    };
    ManagerFixture f;
    struct RetryGuard {
        ManagerProbe& p;
        ~RetryGuard() {
            p.retainProvider = false;
        }
    } guard{p};
    JET_CHECK(f.Open(p));
    f.Ready();
    JET_CHECK(!f.runtime->FinalizeShutdown());
    JET_CHECK(witness.stops == 1 && witness.releases == 1 && p.providerCloses == 1 &&
              p.providerDestroyed == 0 && f.runtime->Objects().AliveCount() == 0);
    EngineRuntime::GameInstancePtr replacement;
    JET_CHECK(f.source->Create(replacement).Code() == Core::RuntimeResultCode::CapacityExceeded &&
              !replacement);
    JET_CHECK(!f.runtime->FinalizeShutdown() && witness.stops == 1 && witness.releases == 1 &&
              p.providerCloses == 2 && p.providerDestroyed == 0);
    p.retainProvider = false;
    const auto closed = f.runtime->FinalizeShutdown();
    JET_CHECK(!closed && closed.Stage() == "Component.Stop.Retained");
    JET_CHECK(f.runtime->Session() == EngineRuntime::SessionState::Terminated &&
              p.providerDestroyed == 1 && witness.stops == 1 && witness.releases == 1);
}
