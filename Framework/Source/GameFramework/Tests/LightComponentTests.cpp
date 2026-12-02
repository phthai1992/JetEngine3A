#include "PlayComponentTestFixture.h"
#include "DirectionalLightComponent.h"
#include "LightComponent.h"
#include "LightStorage.h"
#include "PointLightComponent.h"
#include "SkyLightComponent.h"
#include "SkyLightStorage.h"
#include "SpotLightComponent.h"
#include "TestFramework.h"

#include <cmath>
#include <limits>

using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;

namespace {
using A = PlayComponentTestAccess;
} // namespace

JET_TEST("LightComponent hierarchy routes to LightDomain and syncs World::LightStorage") {
    PlayComponentRef spotRef{};
    ComponentScenario s;
    s.context = &spotRef;
    s.configure = +[](PlayTypeRegistry& t) {
        auto r = t.RegisterComponent<DirectionalLightComponent>();
        if (r)
            r = t.RegisterComponent<PointLightComponent>();
        if (r)
            r = t.RegisterComponent<SpotLightComponent>();
        return r;
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        DirectionalLightSettings dirSettings{};
        dirSettings.intensityLux = 85000.0F;
        dirSettings.priority = 3;
        dirSettings.castShadows = true;
        dirSettings.shadowDistance = 35.0F;
        auto d = b.AddComponent<DirectionalLightComponent>({"sun"}, dirSettings);
        if (!d)
            return d.result;
        s.a = d.component;

        PointLightSettings ptSettings{};
        ptSettings.intensityLumens = 2400.0F;
        ptSettings.falloffRadius = 15.0F;
        auto p = b.AddComponent<PointLightComponent>({"lamp"}, ptSettings);
        if (!p)
            return p.result;
        s.b = p.component;

        SpotLightSettings spSettings{};
        spSettings.intensityLumens = 3200.0F;
        spSettings.falloffRadius = 20.0F;
        spSettings.innerConeRadians = 0.25F;
        spSettings.outerConeRadians = 0.55F;
        auto sp = b.AddComponent<SpotLightComponent>({"spot"}, spSettings);
        if (!sp)
            return sp.result;
        *static_cast<PlayComponentRef*>(s.context) = sp.component;
        return Core::RuntimeResult::Success();
    };

    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto& nativeWorld = A::Native(w);
    auto* lightStorage = nativeWorld.Storage<World::LightStorage>(World::kLightStorageSlot);
    JET_CHECK(lightStorage != nullptr);

    // All three derived classes routed to kLightDomainSlot = 2 via LightComponent base class.
    JET_CHECK(A::Member(w, s.a).domainSlot == Detail::kLightDomainSlot);
    JET_CHECK(A::Member(w, s.b).domainSlot == Detail::kLightDomainSlot);
    JET_CHECK(A::Member(w, spotRef).domainSlot == Detail::kLightDomainSlot);

    World::WorldLightDesc desc{};
    JET_CHECK(lightStorage->TryGetLight(A::Member(w, s.a).entity, desc));
    JET_CHECK(desc.type == RenderBackend::RenderLightType::Directional &&
              std::fabs(desc.intensity - 85000.0F) < 1e-3F && desc.castShadows &&
              std::fabs(desc.shadowDistance - 35.0F) < 1e-3F && desc.enabled);

    JET_CHECK(lightStorage->TryGetLight(A::Member(w, s.b).entity, desc));
    JET_CHECK(desc.type == RenderBackend::RenderLightType::Point &&
              std::fabs(desc.falloffRadius - 15.0F) < 1e-3F && !desc.castShadows);

    JET_CHECK(lightStorage->TryGetLight(A::Member(w, spotRef).entity, desc));
    JET_CHECK(desc.type == RenderBackend::RenderLightType::Spot &&
              std::fabs(desc.outerConeRadians - 0.55F) < 1e-3F && !desc.castShadows);

    // Runtime mutation + invalid settings rollback.
    auto* spotComp = static_cast<SpotLightComponent*>(A::Member(w, spotRef).object);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        SpotLightSettings bad{};
        bad.innerConeRadians = 0.8F;
        bad.outerConeRadians = 0.5F; // outer < inner -> rejected
        auto res = spotComp->SetSettings(bad);
        JET_CHECK(!res && res.Code() == Core::RuntimeResultCode::InvalidArgument);

        SpotLightSettings updated{};
        updated.intensityLumens = 4500.0F;
        updated.falloffRadius = 25.0F;
        updated.innerConeRadians = 0.3F;
        updated.outerConeRadians = 0.6F;
        JET_CHECK(spotComp->SetSettings(updated));
    }
    JET_CHECK(lightStorage->TryGetLight(A::Member(w, spotRef).entity, desc));
    JET_CHECK(std::fabs(desc.intensity - 4500.0F) < 1e-3F);

    // Owner visibility toggle disables lights in World::LightStorage without removing them.
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->SetVisible(false));
    }
    JET_CHECK(lightStorage->TryGetLight(A::Member(w, s.a).entity, desc));
    JET_CHECK(!desc.enabled);

    JET_CHECK(f.Close());
}

JET_TEST("SkyLightComponent routes to SkyLightDomain, validates settings, and syncs SkyLightStorage") {
    ComponentScenario s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<SkyLightComponent>();
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        SkyLightSettings settings{};
        settings.intensityLux = 28000.0F;
        settings.yawRadians = 0.75F;
        settings.solidColor = Math::Vec3{0.1F, 0.2F, 0.3F};
        settings.priority = 2;
        auto made = b.AddComponent<SkyLightComponent>({"sky"}, settings);
        s.a = made.component;
        return made.result;
    };

    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    auto& nativeWorld = A::Native(w);
    auto* skyStorage = nativeWorld.Storage<World::SkyLightStorage>(World::kSkyLightStorageSlot);
    JET_CHECK(skyStorage != nullptr);
    JET_CHECK(A::Member(w, s.a).domainSlot == Detail::kSkyLightDomainSlot);

    World::WorldSkyLightDesc desc{};
    JET_CHECK(skyStorage->TryGetSkyLight(A::Member(w, s.a).entity, desc));
    JET_CHECK(desc.enabled && std::fabs(desc.intensityLux - 28000.0F) < 1e-3F &&
              std::fabs(desc.yawRadians - 0.75F) < 1e-4F);

    auto* skyComp = static_cast<SkyLightComponent*>(A::Member(w, s.a).object);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        SkyLightSettings bad{};
        bad.intensityLux = -10.0F;
        auto res = skyComp->SetSettings(bad);
        JET_CHECK(!res && res.Code() == Core::RuntimeResultCode::InvalidArgument);

        SkyLightSettings good{};
        good.intensityLux = 42000.0F;
        good.yawRadians = 1.25F;
        JET_CHECK(skyComp->SetSettings(good));
    }
    JET_CHECK(skyStorage->TryGetSkyLight(A::Member(w, s.a).entity, desc));
    JET_CHECK(std::fabs(desc.intensityLux - 42000.0F) < 1e-3F &&
              std::fabs(desc.yawRadians - 1.25F) < 1e-4F);

    JET_CHECK(f.Close());
}
