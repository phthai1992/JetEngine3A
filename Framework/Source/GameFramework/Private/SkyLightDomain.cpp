#include "SkyLightDomain.h"

#include "PlayWorldState.h"
#include "SkyLightStorage.h"
#include "World.h"

#include <cmath>

namespace JetEngine::GameFramework::Detail {

namespace {

[[nodiscard]] World::WorldSkyLightDesc ToWorldDesc(const SkyLightSettings& settings,
                                                   bool ownerVisible) noexcept {
    World::WorldSkyLightDesc desc{};
    desc.environmentAsset = settings.environmentAsset;
    desc.intensityLux = settings.intensityLux;
    desc.yawRadians = settings.yawRadians;
    desc.solidColor = RenderBackend::Color{settings.solidColor.x, settings.solidColor.y,
                                           settings.solidColor.z, 1.0F};
    desc.showSkybox = settings.showSkybox;
    desc.priority = settings.priority;
    desc.enabled = settings.enabled && ownerVisible;
    return desc;
}

} // namespace

const ObjectRuntime::ClassInfo* SkyLightDomain::HandledClass() const noexcept {
    return &SkyLightComponent::StaticClass();
}

void SkyLightDomain::BindWorld(const DomainBindContext& context) noexcept {
    worldState_ = context.worldState;
    nativeWorld_ = context.nativeWorld;
}

void SkyLightDomain::UnbindWorld() noexcept {
    worldState_ = nullptr;
    nativeWorld_ = nullptr;
}

World::SkyLightStorage* SkyLightDomain::SkyLights() const noexcept {
    return nativeWorld_ ? nativeWorld_->Storage<World::SkyLightStorage>(World::kSkyLightStorageSlot)
                        : nullptr;
}

Core::RuntimeResult SkyLightDomain::CheckSettings(const SkyLightSettings& value) const {
    if (!std::isfinite(value.intensityLux) || value.intensityLux < 0.0F ||
        !std::isfinite(value.yawRadians) || !std::isfinite(value.solidColor.x) ||
        !std::isfinite(value.solidColor.y) || !std::isfinite(value.solidColor.z) ||
        value.solidColor.x < 0.0F || value.solidColor.y < 0.0F || value.solidColor.z < 0.0F) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.SkyLight.Settings");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SkyLightDomain::OnComponentPrepare(ComponentRecord& record) {
    if (!record.object ||
        !ObjectRuntime::ClassDescendsFrom(record.type, SkyLightComponent::StaticClass())) {
        return Core::RuntimeResult::Success();
    }
    const auto& skyLight = static_cast<const SkyLightComponent&>(*record.object);
    auto result = CheckSettings(skyLight.settings_);
    if (!result) {
        return result;
    }
    World::SkyLightStorage* storage = SkyLights();
    if (!storage || !record.entity.IsValid()) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.SkyLight.Storage");
    }
    const bool ownerVisible =
        (worldState_ && record.owner < worldState_->limits_.maxObjects)
            ? worldState_->records_[record.owner].visible
            : true;
    if (!storage->SetSkyLight(record.entity, ToWorldDesc(skyLight.settings_, ownerVisible))) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.SkyLight.Sync");
    }
    return Core::RuntimeResult::Success();
}

void SkyLightDomain::OnComponentEnd(ComponentRecord& record) noexcept {
    if (record.entity.IsValid()) {
        if (World::SkyLightStorage* storage = SkyLights()) {
            (void)storage->ClearSkyLight(record.entity);
        }
    }
}

Core::RuntimeResult SkyLightDomain::OnOwnerVisibilityChanged(std::uint32_t ownerIndex,
                                                             bool visible) {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects) {
        return Core::RuntimeResult::Success();
    }
    World::SkyLightStorage* storage = SkyLights();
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
            !ObjectRuntime::ClassDescendsFrom(c->type, SkyLightComponent::StaticClass())) {
            continue;
        }
        const auto& skyLight = static_cast<const SkyLightComponent&>(*c->object);
        if (CheckSettings(skyLight.settings_)) {
            (void)storage->SetSkyLight(c->entity, ToWorldDesc(skyLight.settings_, visible));
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SkyLightDomain::SyncComponent(const SkyLightComponent& component,
                                                  ComponentRecord& record) {
    auto result = CheckSettings(component.settings_);
    if (!result) {
        return result;
    }
    if (record.entity.IsValid() &&
        (record.phase == ComponentPhase::Prepared || record.phase == ComponentPhase::Ready)) {
        World::SkyLightStorage* storage = SkyLights();
        const bool ownerVisible =
            (worldState_ && record.owner < worldState_->limits_.maxObjects)
                ? worldState_->records_[record.owner].visible
                : true;
        if (!storage ||
            !storage->SetSkyLight(record.entity, ToWorldDesc(component.settings_, ownerVisible))) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.SkyLight.Sync");
        }
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::GameFramework::Detail
