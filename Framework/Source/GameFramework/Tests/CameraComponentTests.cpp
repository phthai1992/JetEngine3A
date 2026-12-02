#include "PlayComponentTestFixture.h"
#include "../Private/CameraDomain.h"
#include "CameraComponent.h"
#include "TestFramework.h"
#include <cmath>
#include <limits>
#include <thread>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;
namespace {
using A = PlayComponentTestAccess;
void Cameras(ComponentScenario& s) {
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<CameraComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto a = b.AddComponent<CameraComponent>({"first"});
        JET_CHECK(a);
        s.a = a.component;
        auto c = b.AddComponent<CameraComponent>({"second"});
        s.b = c.component;
        return c.result;
    };
}
template <class F> void Camera(ComponentScenario& s, PlayComponentRef ref, F&& f) {
    auto found = s.receiver->FindComponent<CameraComponent>(ref);
    JET_CHECK(found && found.borrow);
    JET_CHECK(found.borrow.Use(std::forward<F>(f)));
}
JET_TEST(
    "Camera lens rejects nonfinite and invalid intervals unchanged and selection validates the current pose") {
    ComponentScenario s;
    Cameras(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(!w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
        Camera(s, s.a, [&](CameraComponent& c) {
            CameraSettings before;
            JET_CHECK(c.GetPerspective(before));
            for (float bad : {0.f, -1.f, 3.14159274f, std::numeric_limits<float>::infinity(),
                              std::numeric_limits<float>::quiet_NaN()}) {
                auto value = before;
                value.verticalFovRadians = bad;
                JET_CHECK(!c.SetPerspective(value));
            }
            for (float bad : {0.f, -1.f, 1000.f, std::numeric_limits<float>::infinity(),
                              std::numeric_limits<float>::quiet_NaN()}) {
                auto value = before;
                value.nearPlane = bad;
                JET_CHECK(!c.SetPerspective(value));
            }
            for (float bad : {0.f, -1.f, .1f, std::numeric_limits<float>::infinity(),
                              std::numeric_limits<float>::quiet_NaN()}) {
                auto value = before;
                value.farPlane = bad;
                JET_CHECK(!c.SetPerspective(value));
            }
            auto value = before;
            value.nearPlane = value.farPlane;
            JET_CHECK(!c.SetPerspective(value));
            CameraSettings after;
            JET_CHECK(c.GetPerspective(after) &&
                      after.verticalFovRadians == before.verticalFovRadians &&
                      after.nearPlane == before.nearPlane && after.farPlane == before.farPlane);
            auto local = Math::Transform::Identity();
            local.scale = Math::Vec3(0, 1, 1);
            JET_CHECK(c.SetLocalTransform(local));
            JET_CHECK(!s.world.SetCamera(s.a));
            JET_CHECK(c.SetLocalTransform(Math::Transform::Identity()));
            return Core::RuntimeResult::Success();
        });
        JET_CHECK(s.world.SetCamera(s.a));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Member(w, s.a).entity);
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Camera never takes over implicitly and explicit legacy component replacement and active removal yield an empty view") {
    ComponentScenario s;
    Cameras(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(!w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
        JET_CHECK(s.world.SetViewpoint({s.owner}));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Owner(w, s.owner).entity);
        Camera(s, s.b, [](CameraComponent& c) { return c.SetPerspective({.8f, .2f, 80.f}); });
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Owner(w, s.owner).entity);
        JET_CHECK(s.world.SetCamera(s.a));
        JET_CHECK(s.world.SetCamera(s.b));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Member(w, s.b).entity &&
                  w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().farPlane == 80.f);
        JET_CHECK(!s.world.SetCamera(s.receiver->GetRootComponent()));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Member(w, s.b).entity);
        JET_CHECK(s.receiver->RequestRemoveComponent(s.b));
        JET_CHECK(!w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
        JET_CHECK(s.world.SetCamera(s.a));
        JET_CHECK(s.world.ClearCamera() && !w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
        JET_CHECK(s.world.SetCamera(s.a) && s.world.SetViewpoint({s.owner}));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Owner(w, s.owner).entity);
        JET_CHECK(s.world.ClearViewpoint() && !w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Camera public selection rejects Pending candidate cleanup and wrong-thread ceilings preserving the selected view") {
    ComponentScenario s;
    Cameras(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(s.a));
        auto pending = s.receiver->AddComponent<CameraComponent>({"pending"});
        JET_CHECK(pending && !s.world.SetCamera(pending.component));
        auto& arena = A::Arena(w);
        const auto key = A::Key(w);
        AccessKey level;
        JET_CHECK(arena.AcquireLevel(key, 0, 1, level));
        {
            LevelCeiling ceiling(arena, key, level, true);
            JET_CHECK(!s.world.SetCamera(s.b) && !s.world.ClearCamera() &&
                      !s.world.SetViewpoint({s.owner}) && !s.world.ClearViewpoint());
        }
        arena.Release(level);
        Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
        std::thread t([&] { code = s.world.SetCamera(s.b).Code(); });
        t.join();
        JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation);
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Member(w, s.a).entity);
    }
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Stop, nullptr, true);
        JET_CHECK(!s.world.SetCamera(s.b) && !s.world.ClearCamera());
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Camera invalidated by a singular ancestor clears permanently and surface reload preserves identity") {
    ComponentScenario s;
    Cameras(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    const auto ref = s.a;
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(ref));
        JET_CHECK(s.receiver->SetVisible(false));
        JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
        auto local = Math::Transform::Identity();
        local.scale = Math::Vec3(0, 1, 1);
        JET_CHECK(s.receiver->SetTransform(local));
    }
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(!w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->SetTransform(Math::Transform::Identity()));
    }
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(!w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity.IsValid());
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(ref));
    }
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(f.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(f.Host().UnloadRenderSurface(Application::ReloadReason::Resize));
    surface.generation = 2;
    JET_CHECK(f.Host().LoadRenderSurface(Application::ReloadReason::Resize, surface));
    JET_CHECK(w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint().entity == A::Member(w, ref).entity && s.ownerStarts == 1);
    JET_CHECK(f.Close());
}
JET_TEST("Camera invalid constructor lens fails before owner Prepare and never publishes a view") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<CameraComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto made = b.AddComponent<CameraComponent>({"invalid"}, CameraSettings{1, 2, 1});
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture f;
    auto result = OpenComponents(f, s);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::InvalidArgument &&
              s.ownerPrepares == 0 && s.ownerStarts == 0);
    JET_CHECK(f.Close());
}
JET_TEST("Camera exposureEv100 validates finiteness and propagates through CameraDomain::NativeViewpoint") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<CameraComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        CameraSettings settings{1.0f, 0.1f, 1000.0f, 11.25f};
        auto made = b.AddComponent<CameraComponent>({"cam"}, settings);
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(s.a));
    }
    const auto vp = w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint();
    JET_CHECK(vp.entity.IsValid() && std::fabs(vp.exposureEv100 - 11.25f) < 1e-4f);

    // Reject non-finite exposureEv100 without mutating stored settings.
    auto* cam = static_cast<CameraComponent*>(A::Member(w, s.a).object);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        CameraSettings bad{1.0f, 0.1f, 1000.0f, std::numeric_limits<float>::quiet_NaN()};
        auto res = cam->SetPerspective(bad);
        JET_CHECK(!res && res.Code() == Core::RuntimeResultCode::InvalidArgument);
        CameraSettings updated{1.0f, 0.1f, 1000.0f, 14.75f};
        JET_CHECK(cam->SetPerspective(updated));
    }
    const auto vp2 = w.Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot)->NativeViewpoint();
    JET_CHECK(std::fabs(vp2.exposureEv100 - 14.75f) < 1e-4f);
    JET_CHECK(f.Close());
}
}
