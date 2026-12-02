#include "SkyLightComponent.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"
#include "SkyLightDomain.h"

namespace JetEngine::GameFramework {

JET_OBJECT_IMPL_NO_FACTORY(SkyLightComponent, SceneComponent)

Core::RuntimeResult SkyLightComponent::GetSettings(SkyLightSettings& out) const {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.SkyLight.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result) {
        out = settings_;
    }
    return result;
}

Core::RuntimeResult SkyLightComponent::SetSettings(const SkyLightSettings& value) {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.SkyLight.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::Mutate, c);
    if (!result) {
        return result;
    }
    auto* domain = world->Domain<Detail::SkyLightDomain>(Detail::kSkyLightDomainSlot);
    if (!domain) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.SkyLight.Domain");
    }
    result = domain->CheckSettings(value);
    if (!result) {
        return result;
    }
    const SkyLightSettings previous = settings_;
    settings_ = value;
    result = domain->SyncComponent(*this, *c);
    if (!result) {
        settings_ = previous;
    }
    return result;
}

} // namespace JetEngine::GameFramework
