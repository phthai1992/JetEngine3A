#include "LightDomain.h"

#include "DirectionalLightComponent.h"
#include "LightStorage.h"
#include "PlayWorldState.h"
#include "PointLightComponent.h"
#include "SpotLightComponent.h"
#include "World.h"

#include <cmath>

namespace JetEngine::GameFramework::Detail {

namespace {

constexpr float kHalfPi = 1.5707963267948966F;

[[nodiscard]] bool IsFiniteColor(const Math::Vec3& color) noexcept {
    return std::isfinite(color.x) && std::isfinite(color.y) && std::isfinite(color.z) &&
           color.x >= 0.0F && color.y >= 0.0F && color.z >= 0.0F;
}

} // namespace

const ObjectRuntime::ClassInfo* LightDomain::HandledClass() const noexcept {
    return &LightComponent::StaticClass();
}

void LightDomain::BindWorld(const DomainBindContext& context) noexcept {
    worldState_ = context.worldState;
    nativeWorld_ = context.nativeWorld;
}

void LightDomain::UnbindWorld() noexcept {
    worldState_ = nullptr;
    nativeWorld_ = nullptr;
}

World::LightStorage* LightDomain::Lights() const noexcept {
    return nativeWorld_ ? nativeWorld_->Storage<World::LightStorage>(World::kLightStorageSlot)
                        : nullptr;
}

Core::RuntimeResult LightDomain::BuildAndValidate(const LightComponent& component,
                                                  bool ownerVisible,
                                                  World::WorldLightDesc& outDesc) const {
    if (!IsFiniteColor(component.base_.color) || !std::isfinite(component.base_.intensity) ||
        component.base_.intensity < 0.0F) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Light.Settings");
    }

    World::WorldLightDesc desc{};
    desc.color = component.base_.color;
    desc.intensity = component.base_.intensity;
    desc.priority = component.base_.priority;
    desc.enabled = component.base_.enabled && ownerVisible;

    switch (component.kind_) {
    case LightKind::Directional: {
        desc.type = RenderBackend::RenderLightType::Directional;
        if (ObjectRuntime::ClassDescendsFrom(&component.GetClass(),
                                             DirectionalLightComponent::StaticClass())) {
            const auto& directional = static_cast<const DirectionalLightComponent&>(component);
            desc.castShadows = directional.castShadows_;
            desc.shadowDistance = directional.shadowDistance_;
        }
        if (!std::isfinite(desc.shadowDistance) || desc.shadowDistance <= 0.0F) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Light.Directional");
        }
        break;
    }
    case LightKind::Point: {
        desc.type = RenderBackend::RenderLightType::Point;
        if (ObjectRuntime::ClassDescendsFrom(&component.GetClass(),
                                             PointLightComponent::StaticClass())) {
            desc.falloffRadius =
                static_cast<const PointLightComponent&>(component).falloffRadius_;
        }
        if (!std::isfinite(desc.falloffRadius) || desc.falloffRadius <= 0.0F) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Light.Point");
        }
        desc.castShadows = false;
        break;
    }
    case LightKind::Spot: {
        desc.type = RenderBackend::RenderLightType::Spot;
        if (ObjectRuntime::ClassDescendsFrom(&component.GetClass(),
                                             SpotLightComponent::StaticClass())) {
            const auto& spot = static_cast<const SpotLightComponent&>(component);
            desc.falloffRadius = spot.falloffRadius_;
            desc.innerConeRadians = spot.innerConeRadians_;
            desc.outerConeRadians = spot.outerConeRadians_;
        }
        if (!std::isfinite(desc.falloffRadius) || desc.falloffRadius <= 0.0F ||
            !std::isfinite(desc.innerConeRadians) || !std::isfinite(desc.outerConeRadians) ||
            desc.innerConeRadians <= 0.0F || desc.outerConeRadians < desc.innerConeRadians ||
            desc.outerConeRadians >= kHalfPi) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Light.Spot");
        }
        desc.castShadows = false;
        break;
    }
    default:
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Light.Kind");
    }

    outDesc = desc;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult LightDomain::OnComponentPrepare(ComponentRecord& record) {
    if (!record.object || !ObjectRuntime::ClassDescendsFrom(record.type,
                                                            LightComponent::StaticClass())) {
        return Core::RuntimeResult::Success();
    }
    const bool ownerVisible =
        (worldState_ && record.owner < worldState_->limits_.maxObjects)
            ? worldState_->records_[record.owner].visible
            : true;
    const auto& light = static_cast<const LightComponent&>(*record.object);
    World::WorldLightDesc desc{};
    auto result = BuildAndValidate(light, ownerVisible, desc);
    if (!result) {
        return result;
    }
    World::LightStorage* storage = Lights();
    if (!storage || !record.entity.IsValid()) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Light.Storage");
    }
    if (!storage->SetLight(record.entity, desc)) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Light.Sync");
    }
    return Core::RuntimeResult::Success();
}

void LightDomain::OnComponentEnd(ComponentRecord& record) noexcept {
    if (record.entity.IsValid()) {
        if (World::LightStorage* storage = Lights()) {
            (void)storage->ClearLight(record.entity);
        }
    }
}

Core::RuntimeResult LightDomain::OnOwnerVisibilityChanged(std::uint32_t ownerIndex, bool visible) {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects) {
        return Core::RuntimeResult::Success();
    }
    World::LightStorage* storage = Lights();
    if (!storage) {
        return Core::RuntimeResult::Success();
    }
    const auto* links = worldState_->components_.Owner(ownerIndex);
    if (!links) {
        return Core::RuntimeResult::Success();
    }
    for (auto i = links->first; i != UINT32_MAX;) {
        auto* c = worldState_->components_.At(i);
        if (!c) {
            break;
        }
        i = c->nextOwner;
        if (!c->object || !c->entity.IsValid() || c->phase == ComponentPhase::Ending ||
            c->phase == ComponentPhase::Retiring ||
            !ObjectRuntime::ClassDescendsFrom(c->type, LightComponent::StaticClass())) {
            continue;
        }
        const auto& light = static_cast<const LightComponent&>(*c->object);
        World::WorldLightDesc desc{};
        auto result = BuildAndValidate(light, visible, desc);
        if (result) {
            (void)storage->SetLight(c->entity, desc);
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult LightDomain::SyncComponent(const LightComponent& component,
                                               ComponentRecord& record) {
    const bool ownerVisible =
        (worldState_ && record.owner < worldState_->limits_.maxObjects)
            ? worldState_->records_[record.owner].visible
            : true;
    World::WorldLightDesc desc{};
    auto result = BuildAndValidate(component, ownerVisible, desc);
    if (!result) {
        return result;
    }
    if (record.entity.IsValid() &&
        (record.phase == ComponentPhase::Prepared || record.phase == ComponentPhase::Ready)) {
        World::LightStorage* storage = Lights();
        if (!storage || !storage->SetLight(record.entity, desc)) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Light.Sync");
        }
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::GameFramework::Detail
