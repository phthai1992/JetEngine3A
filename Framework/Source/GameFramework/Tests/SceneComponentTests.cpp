#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include <cmath>
#include <thread>

using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;
namespace {
using A = PlayComponentTestAccess;
using Code = Core::RuntimeResultCode;

PlayComponentRef AddScene(ComponentScenario& s, const char* key, PlayComponentRef parent = {}) {
    ComponentSpawnDesc d;
    d.key = key;
    d.scene = ScenePlacementDesc{};
    d.scene->parent = parent;
    auto made = s.receiver->AddComponent<SceneComponent>(d);
    JET_CHECK(made);
    return made.component;
}
void Pair(ComponentScenario& s) {
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "first";
        auto a = b.AddComponent<SceneComponent>(d);
        JET_CHECK(a);
        s.a = a.component;
        d.key = "second";
        auto c = b.AddComponent<SceneComponent>(d);
        s.b = c.component;
        return c.result;
    };
}

JET_TEST(
    "Scene root borrows the owner Entity while ordinary siblings own distinct same-Level Entities") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        const auto root = s.receiver->GetRootComponent();
        const auto owner = A::Owner(w, s.owner).entity;
        JET_CHECK(root.Owner() == s.owner && A::Member(w, root).entity == owner);
        const auto first = A::Member(w, s.a).entity, second = A::Member(w, s.b).entity;
        JET_CHECK(first != owner && second != owner && first != second);
        World::EntityId parent;
        JET_CHECK(A::Native(w).GetParent(first, parent) && parent == owner);
        JET_CHECK(A::Native(w).EntityLevel(first) == A::Native(w).EntityLevel(owner));
        auto found = s.receiver->FindComponent<SceneComponent>(root);
        JET_CHECK(found.borrow.Use([](SceneComponent& c) {
            JET_CHECK(c.IsRoot() && c.GetKey() == ComponentKey::Root());
            return Core::RuntimeResult::Success();
        }));
        JET_CHECK(!s.receiver->RequestRemoveComponent(root, ComponentRemovalPolicy::Cascade));
        JET_CHECK(A::Native(w).IsAlive(owner));
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene initial Pending forward graph binds parent first and validates before any Prepare") {
    for (bool cycle : {false, true}) {
        ComponentScenario s;
        s.context = &cycle;
        s.configure = +[](PlayTypeRegistry& t) {
            return t.RegisterComponent<TestSceneComponent>();
        };
        s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
            ComponentSpawnDesc d;
            d.key = "child";
            auto child = b.AddComponent<TestSceneComponent>(d, s);
            JET_CHECK(child);
            s.a = child.component;
            d.key = "parent";
            auto parent = b.AddComponent<TestSceneComponent>(d, s);
            JET_CHECK(parent);
            s.b = parent.component;
            ScenePlacementDesc p;
            p.parent = s.b;
            p.local.translation = Math::Vec3(2, 0, 0);
            JET_CHECK(b.SetScenePlacement(s.a, p));
            if (*static_cast<bool*>(s.context)) {
                p.parent = s.a;
                JET_CHECK(b.SetScenePlacement(s.b, p));
            }
            JET_CHECK(!b.SetScenePlacement(b.Root(), p));
            return Core::RuntimeResult::Success();
        };
        s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned hook, float) {
            if (hook == 0) {
                JET_CHECK(!*static_cast<bool*>(s.context));
                // Creation is child first, but the parent has to be bound/prepared first.
                JET_CHECK((s.hooks[0] == 1 && c.Reference() == s.b) ||
                          (s.hooks[0] == 2 && c.Reference() == s.a));
            }
            return Core::RuntimeResult::Success();
        };
        GameFrameworkFixture f;
        const auto opened = OpenComponents(f, s);
        if (cycle) {
            JET_CHECK(!opened && opened.Code() == Code::InvalidArgument && s.hooks[0] == 0 &&
                      s.ownerPrepares == 0);
        } else {
            JET_CHECK(opened);
            auto& w = A::State(*s.receiver);
            World::EntityId parent;
            JET_CHECK(A::Native(w).GetParent(A::Member(w, s.a).entity, parent) &&
                      parent == A::Member(w, s.b).entity);
        }
        JET_CHECK(f.Close());
    }
}

JET_TEST("Scene admission rejects foreign-owner behavior and Ending parents before constructors") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto second = s.world.Create<ComponentOwner>({}, s);
        JET_CHECK(second);
        s.other = second.object;
        ComponentSpawnDesc d;
        d.key = "behavior";
        auto behavior = s.receiver->AddComponent<TestComponent>(d, s);
        JET_CHECK(behavior);
        s.a = behavior.component;
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto first = s.world.Find<ComponentOwner>(s.owner);
        JET_CHECK(first.borrow.Use([&](ComponentOwner& owner) {
            ComponentSpawnDesc d;
            d.key = "bad_parent";
            d.scene = ScenePlacementDesc{};
            d.scene->parent = s.receiver->GetRootComponent();
            const auto count = s.constructors;
            auto rejected = owner.AddComponent<TestComponent>(d, s);
            JET_CHECK(!rejected && rejected.result.Code() == Code::InvalidArgument &&
                      s.constructors == count);
            auto spatial = owner.AddComponent<SceneComponent>(d);
            JET_CHECK(!spatial && spatial.result.Code() == Code::InvalidArgument);
            d.scene->parent = s.a;
            spatial = owner.AddComponent<SceneComponent>(d);
            JET_CHECK(!spatial);
            return Core::RuntimeResult::Success();
        }));
        const auto parent = AddScene(s, "ending_parent");
        JET_CHECK(s.receiver->RequestRemoveComponent(parent));
        ComponentSpawnDesc d;
        d.key = "late_child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = parent;
        JET_CHECK(!s.receiver->AddComponent<SceneComponent>(d));
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene RejectChildren is atomic and Cascade includes Pending descendants but leaves siblings and owner") {
    ComponentScenario s;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    PlayComponentRef leaf, peer;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        s.a = AddScene(s, "parent");
        s.b = AddScene(s, "child", s.a);
        peer = AddScene(s, "peer");
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        leaf = AddScene(s, "pending_leaf", s.b);
        JET_CHECK(!s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::RejectChildren));
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(s.a).borrow &&
                  s.receiver->FindComponent<SceneComponent>(s.b).borrow);
        JET_CHECK(s.receiver->InspectComponent(leaf).state == PlayReferenceState::Pending);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.a, ComponentRemovalPolicy::Cascade));
        for (auto ref : {s.a, s.b, leaf})
            JET_CHECK(s.receiver->InspectComponent(ref).state == PlayReferenceState::Ending);
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(peer).borrow &&
                  s.world.Find<ComponentOwner>(s.owner).borrow);
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        for (auto ref : {s.a, s.b, leaf})
            JET_CHECK(s.receiver->InspectComponent(ref).state == PlayReferenceState::Expired);
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(peer).borrow);
    }
    JET_CHECK(f.Close());
}

// Public topology oracles authored in T049 now run in the ordinary suite.
template <class Visitor> void Use(ComponentScenario& s, PlayComponentRef ref, Visitor&& visitor) {
    auto found = s.receiver->FindComponent<SceneComponent>(ref);
    JET_CHECK(found && found.borrow);
    JET_CHECK(found.borrow.Use(std::forward<Visitor>(visitor)));
}
ComponentOperationToken Attach(ComponentScenario& s, PlayComponentRef child,
                               PlayComponentRef parent) {
    ComponentOperationToken token;
    Use(s, child, [&](SceneComponent& c) {
        auto result = c.AttachTo(parent, SceneAttachmentRule::KeepLocal);
        JET_CHECK(result && result.operation.IsValid() &&
                  result.disposition == PlayRequestDisposition::Accepted);
        token = result.operation;
        return result.result;
    });
    return token;
}
void Status(ComponentScenario& s, ComponentOperationToken token, ComponentOperationState state,
            Code code = Code::Success) {
    ComponentOperationStatus out;
    JET_CHECK(s.receiver->QueryComponentOperation(token, out));
    JET_CHECK(out.operation.component == token.component &&
              out.operation.sequence == token.sequence && out.state == state && out.code == code);
}

JET_TEST(
    "Scene public parent copies preserve immutable owner and reject root foreign self and descendant attachment") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    const auto first = s.a, second = s.b;
    PlayComponentRef foreign;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto made = s.world.Create<ComponentOwner>({}, s);
        JET_CHECK(made);
        auto other = s.world.Find<ComponentOwner>(made.object);
        JET_CHECK(other && other.state == PlayReferenceState::Pending);
        foreign = s.receiver->GetRootComponent(); // constructor receiver now names the other owner
    }
    JET_CHECK(f.Host().Tick(0));
    s.a = first;
    s.b = second;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto owner = s.world.Find<ComponentOwner>(s.owner);
        JET_CHECK(owner.borrow.Use([&](ComponentOwner& o) {
            s.receiver = &o;
            const auto root = o.GetRootComponent();
            Use(s, root, [&](SceneComponent& c) {
                PlayComponentRef p = s.a;
                JET_CHECK(c.GetParent(p) && !p.IsValid());
                JET_CHECK(!c.AttachTo(s.a, SceneAttachmentRule::KeepLocal));
                return Core::RuntimeResult::Success();
            });
            Use(s, s.a, [&](SceneComponent& c) {
                PlayComponentRef p;
                JET_CHECK(c.GetParent(p) && p == root);
                for (auto bad : {foreign, s.a}) {
                    auto r = c.AttachTo(bad, SceneAttachmentRule::KeepLocal);
                    JET_CHECK(!r && r.result.Code() == Code::InvalidArgument &&
                              !r.operation.IsValid());
                }
                JET_CHECK(c.GetOwnerRef() == s.owner);
                return Core::RuntimeResult::Success();
            });
            Attach(s, s.b, s.a);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Use(s, s.a, [&](SceneComponent& c) {
            JET_CHECK(!c.AttachTo(s.b, SceneAttachmentRule::KeepLocal));
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene topology is queued conflicts reject and terminal results evict only on new acceptance") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    ComponentOperationToken first, second;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        first = Attach(s, s.a, s.b);
        Status(s, first, ComponentOperationState::Queued);
        Use(s, s.a, [&](SceneComponent& c) {
            PlayComponentRef parent;
            JET_CHECK(c.GetParent(parent) && parent == s.receiver->GetRootComponent());
            auto conflict =
                c.AttachTo(s.receiver->GetRootComponent(), SceneAttachmentRule::KeepLocal);
            JET_CHECK(!conflict && !conflict.operation.IsValid());
            ComponentOperationStatus out;
            JET_CHECK(c.OperationStatus(first, out) &&
                      out.state == ComponentOperationState::Queued);
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, first, ComponentOperationState::Succeeded);
        Use(s, s.a, [&](SceneComponent& c) {
            JET_CHECK(!c.AttachTo(s.a, SceneAttachmentRule::KeepLocal));
            return Core::RuntimeResult::Success();
        });
        Status(s, first, ComponentOperationState::Succeeded);
        second = Attach(s, s.a, s.receiver->GetRootComponent());
        JET_CHECK(second.sequence > first.sequence);
        ComponentOperationStatus unchanged;
        unchanged.operation = first;
        JET_CHECK(s.receiver->QueryComponentOperation(first, unchanged).Code() == Code::NotFound &&
                  unchanged.operation.sequence == first.sequence);
        Status(s, second, ComponentOperationState::Queued);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, second, ComponentOperationState::Succeeded);
    }
    JET_CHECK(f.Close());
}

JET_TEST("Scene apply-time shear failure retains the original parent and copied Failed outcome") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    ComponentOperationToken token;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Use(s, s.b, [](SceneComponent& c) {
            auto t = Math::Transform::Identity();
            t.rotation = Math::Quaternion::RotationZ(.7f);
            t.scale = Math::Vec3(2, 1, 1);
            return c.SetLocalTransform(t);
        });
        Use(s, s.a, [&](SceneComponent& c) {
            auto r = c.AttachTo(s.b, SceneAttachmentRule::KeepWorld);
            JET_CHECK(r);
            token = r.operation;
            return r.result;
        });
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, token, ComponentOperationState::Failed, Code::InvalidArgument);
        Use(s, s.a, [&](SceneComponent& c) {
            PlayComponentRef parent;
            JET_CHECK(c.GetParent(parent) && parent == s.receiver->GetRootComponent());
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene parent close cancels queued attachment and target removal retains an owner-readable outcome until reap") {
    for (bool removeTarget : {false, true}) {
        ComponentScenario s;
        Pair(s);
        GameFrameworkFixture f;
        JET_CHECK(OpenComponents(f, s));
        auto& w = A::State(*s.receiver);
        ComponentOperationToken token;
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            token = Attach(s, s.a, s.b);
            JET_CHECK(s.receiver->RequestRemoveComponent(removeTarget ? s.a : s.b));
            if (removeTarget) {
                JET_CHECK(!s.receiver->FindComponent<SceneComponent>(s.a).borrow);
                Status(s, token, ComponentOperationState::Cancelled, Code::Cancelled);
            }
        }
        JET_CHECK(f.Host().Tick(0));
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            if (!removeTarget) {
                Status(s, token, ComponentOperationState::Cancelled, Code::Cancelled);
                Use(s, s.a, [&](SceneComponent& c) {
                    PlayComponentRef parent;
                    JET_CHECK(c.GetParent(parent) && parent == s.receiver->GetRootComponent());
                    return Core::RuntimeResult::Success();
                });
            }
        }
        JET_CHECK(f.Host().Tick(0));
        if (removeTarget) {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            ComponentOperationStatus out;
            JET_CHECK(s.receiver->QueryComponentOperation(token, out).Code() == Code::NotFound);
            auto replacement = AddScene(s, "first");
            JET_CHECK(replacement != token.component);
            JET_CHECK(s.receiver->QueryComponentOperation(token, out).Code() == Code::NotFound);
        }
        JET_CHECK(f.Close());
    }
}

JET_TEST(
    "Scene copied transforms are current within the callback and root writes share owner placement") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Use(s, s.receiver->GetRootComponent(), [&](SceneComponent& root) {
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(10, 2, 0);
            JET_CHECK(root.SetLocalTransform(t));
            Math::Transform owner = Math::Transform::Identity();
            JET_CHECK(s.receiver->GetTransform(owner) && float(owner.translation[0]) == 10);
            t.translation = Math::Vec3(20, 3, 0);
            JET_CHECK(s.receiver->SetTransform(t));
            JET_CHECK(root.GetLocalTransform(owner) && float(owner.translation[0]) == 20);
            return Core::RuntimeResult::Success();
        });
        Use(s, s.a, [&](SceneComponent& c) {
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(4, 5, 6);
            JET_CHECK(c.SetLocalTransform(t));
            Math::Mat4 matrix = Math::Mat4::Identity();
            JET_CHECK(c.GetWorldMatrix(matrix));
            JET_CHECK(float(matrix[3][0]) == 24 && float(matrix[3][1]) == 8 &&
                      float(matrix[3][2]) == 6);
            auto bad = t;
            bad.rotation = Math::Quaternion(0, 0, 0, 0);
            JET_CHECK(!c.SetLocalTransform(bad));
            Math::Transform unchanged = Math::Transform::Identity();
            JET_CHECK(c.GetLocalTransform(unchanged) && float(unchanged.translation[0]) == 4);
            Core::RuntimeResult rejected = Core::RuntimeResult::Success();
            std::thread worker([&] { rejected = c.GetWorldMatrix(matrix); });
            worker.join();
            JET_CHECK(rejected.Code() == Code::ThreadViolation && float(matrix[3][0]) == 24);
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Host().Tick(0));
    Math::Mat4 matrix = Math::Mat4::Identity();
    JET_CHECK(A::Native(w).GetWorldMatrix(A::Member(w, s.a).entity, matrix) &&
              float(matrix[3][0]) == 24);
    JET_CHECK(f.Close());
}

JET_TEST("Scene queued KeepWorld uses both poses after request and before apply") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    ComponentOperationToken token;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Use(s, s.a, [&](SceneComponent& c) {
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(5, 0, 0);
            JET_CHECK(c.SetLocalTransform(t));
            auto r = c.AttachTo(s.b, SceneAttachmentRule::KeepWorld);
            JET_CHECK(r);
            token = r.operation;
            t.translation = Math::Vec3(9, 0, 0);
            return c.SetLocalTransform(t);
        });
        Use(s, s.b, [](SceneComponent& c) {
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(30, 0, 0);
            return c.SetLocalTransform(t);
        });
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, token, ComponentOperationState::Succeeded);
        Use(s, s.a, [](SceneComponent& c) {
            Math::Transform local = Math::Transform::Identity();
            Math::Mat4 matrix = Math::Mat4::Identity();
            JET_CHECK(c.GetLocalTransform(local) &&
                      std::fabs(float(local.translation[0]) + 21) < 1e-5f);
            JET_CHECK(c.GetWorldMatrix(matrix) && std::fabs(float(matrix[3][0]) - 9) < 1e-5f);
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene owner close cancels topology before Stop and cleanup reads preserve final placement") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<TestSceneComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "scene";
        auto r = b.AddComponent<TestSceneComponent>(d, s);
        s.a = r.component;
        return r.result;
    };
    ComponentOperationToken token;
    s.context = &token;
    s.componentHook = +[](PlayComponent& base, ComponentScenario& s, unsigned hook, float) {
        if (hook >= 3) {
            auto& c = static_cast<SceneComponent&>(base);
            Math::Transform local = Math::Transform::Identity();
            Math::Mat4 world = Math::Mat4::Identity();
            JET_CHECK(c.GetLocalTransform(local) && float(local.translation[0]) == 7);
            JET_CHECK(c.GetWorldMatrix(world) && float(world[3][0]) == 7);
            ComponentOperationStatus status;
            JET_CHECK(
                c.OperationStatus(*static_cast<ComponentOperationToken*>(s.context), status) &&
                status.state == ComponentOperationState::Cancelled);
            JET_CHECK(!c.SetLocalTransform(local) &&
                      !c.AttachTo({}, SceneAttachmentRule::KeepLocal));
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Use(s, s.a, [&](SceneComponent& c) {
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(7, 0, 0);
            JET_CHECK(c.SetLocalTransform(t));
            auto r = c.AttachTo(s.receiver->GetRootComponent(), SceneAttachmentRule::KeepWorld);
            JET_CHECK(r);
            token = r.operation;
            return r.result;
        });
        JET_CHECK(s.receiver->RequestDestroy());
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().Tick(0));
    JET_CHECK(s.hooks[3] == 1 && s.hooks[4] == 1);
    JET_CHECK(f.Close());
}

JET_TEST(
    "Scene topology shares command capacity and sequence exhaustion preserves the last outcome") {
    ComponentScenario s;
    Pair(s);
    PlayLimits limits;
    limits.maxCommands = 1;
    limits.maxOperationSequence = 3;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, limits));
    auto& w = A::State(*s.receiver);
    ComponentOperationToken first, second;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        first = Attach(s, s.a, s.b);
        Use(s, s.b, [&](SceneComponent& c) {
            auto rejected =
                c.AttachTo(s.receiver->GetRootComponent(), SceneAttachmentRule::KeepLocal);
            JET_CHECK(!rejected && rejected.result.Code() == Code::CapacityExceeded &&
                      !rejected.operation.IsValid());
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, first, ComponentOperationState::Succeeded);
        second = Attach(s, s.a, s.receiver->GetRootComponent());
        JET_CHECK(second.sequence == first.sequence + 1);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, second, ComponentOperationState::Succeeded);
        Use(s, s.a, [&](SceneComponent& c) {
            auto rejected = c.AttachTo(s.b, SceneAttachmentRule::KeepLocal);
            JET_CHECK(!rejected && rejected.result.Code() == Code::CapacityExceeded &&
                      !rejected.operation.IsValid());
            return Core::RuntimeResult::Success();
        });
        Status(s, second, ComponentOperationState::Succeeded);
    }
    JET_CHECK(f.Close());
}

JET_TEST("Scene queued reciprocal attachments revalidate the graph at apply without a cycle") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    ComponentOperationToken first, second;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        first = Attach(s, s.a, s.b);
        second = Attach(s, s.b, s.a);
    }
    JET_CHECK(f.Host().Tick(0));
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Status(s, first, ComponentOperationState::Succeeded);
        Status(s, second, ComponentOperationState::Failed, Code::InvalidArgument);
        Use(s, s.b, [&](SceneComponent& c) {
            PlayComponentRef parent;
            JET_CHECK(c.GetParent(parent) && parent == s.receiver->GetRootComponent());
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}

JET_TEST("Scene removed issuer cannot read transforms or use owner operation inspection") {
    ComponentScenario s;
    Pair(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        auto token = Attach(s, s.a, s.b);
        Use(s, s.a, [&](SceneComponent& c) {
            JET_CHECK(c.RequestRemove());
            auto t = Math::Transform::Identity();
            t.translation = Math::Vec3(123, 0, 0);
            JET_CHECK(c.GetLocalTransform(t).Code() == Code::Cancelled &&
                      float(t.translation[0]) == 123);
            PlayComponentRef p = s.b;
            JET_CHECK(c.GetParent(p).Code() == Code::Cancelled && p == s.b);
            ComponentOperationStatus out;
            out.operation.sequence = 123;
            JET_CHECK(s.receiver->QueryComponentOperation(token, out).Code() == Code::Cancelled &&
                      out.operation.sequence == 123);
            return Core::RuntimeResult::Success();
        });
        Status(s, token, ComponentOperationState::Cancelled, Code::Cancelled);
    }
    JET_CHECK(f.Close());
}
} // namespace
