#include "DirectionalLightComponent.h"
#include "LightDomain.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework {

JET_OBJECT_IMPL_NO_FACTORY(DirectionalLightComponent, LightComponent)

Core::RuntimeResult DirectionalLightComponent::GetSettings(DirectionalLightSettings& out) const {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Light.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result) {
        out.color = base_.color;
        out.intensityLux = base_.intensity;
        out.priority = base_.priority;
        out.castShadows = castShadows_;
        out.shadowDistance = shadowDistance_;
        out.enabled = base_.enabled;
    }
    return result;
}

Core::RuntimeResult DirectionalLightComponent::SetSettings(const DirectionalLightSettings& value) {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Light.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::Mutate, c);
    if (!result) {
        return result;
    }
    auto* domain = world->Domain<Detail::LightDomain>(Detail::kLightDomainSlot);
    if (!domain) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Light.Domain");
    }
    const LightBaseSettings previousBase = base_;
    const bool previousCastShadows = castShadows_;
    const float previousShadowDistance = shadowDistance_;
    base_ = LightBaseSettings{value.color, value.intensityLux, value.priority, value.enabled};
    castShadows_ = value.castShadows;
    shadowDistance_ = value.shadowDistance;
    result = domain->SyncComponent(*this, *c);
    if (!result) {
        base_ = previousBase;
        castShadows_ = previousCastShadows;
        shadowDistance_ = previousShadowDistance;
    }
    return result;
}

} // namespace JetEngine::GameFramework
