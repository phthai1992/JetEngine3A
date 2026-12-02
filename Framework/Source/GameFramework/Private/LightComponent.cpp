#include "LightComponent.h"
#include "LightDomain.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework {

JET_OBJECT_IMPL_NO_FACTORY(LightComponent, SceneComponent)

Core::RuntimeResult LightComponent::GetBaseSettings(LightBaseSettings& out) const {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Light.Unbound");
    }
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result) {
        out = base_;
    }
    return result;
}

Core::RuntimeResult LightComponent::SetBaseSettings(const LightBaseSettings& value) {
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
    const LightBaseSettings previous = base_;
    base_ = value;
    result = domain->SyncComponent(*this, *c);
    if (!result) {
        base_ = previous;
    }
    return result;
}

} // namespace JetEngine::GameFramework
