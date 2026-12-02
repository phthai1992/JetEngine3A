#include "SpotLightComponent.h"
#include "LightDomain.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework {

JET_OBJECT_IMPL_NO_FACTORY(SpotLightComponent, LightComponent)

Core::RuntimeResult SpotLightComponent::GetSettings(SpotLightSettings& out) const {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Light.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result) {
        out.color = base_.color;
        out.intensityLumens = base_.intensity;
        out.falloffRadius = falloffRadius_;
        out.innerConeRadians = innerConeRadians_;
        out.outerConeRadians = outerConeRadians_;
        out.priority = base_.priority;
        out.enabled = base_.enabled;
    }
    return result;
}

Core::RuntimeResult SpotLightComponent::SetSettings(const SpotLightSettings& value) {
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
    const float previousFalloff = falloffRadius_;
    const float previousInner = innerConeRadians_;
    const float previousOuter = outerConeRadians_;
    base_ = LightBaseSettings{value.color, value.intensityLumens, value.priority, value.enabled};
    falloffRadius_ = value.falloffRadius;
    innerConeRadians_ = value.innerConeRadians;
    outerConeRadians_ = value.outerConeRadians;
    result = domain->SyncComponent(*this, *c);
    if (!result) {
        base_ = previousBase;
        falloffRadius_ = previousFalloff;
        innerConeRadians_ = previousInner;
        outerConeRadians_ = previousOuter;
    }
    return result;
}

} // namespace JetEngine::GameFramework
