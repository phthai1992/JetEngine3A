#include "CameraComponent.h"
#include "CameraDomain.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(CameraComponent, SceneComponent)
Core::RuntimeResult CameraComponent::GetPerspective(CameraSettings& out) const {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Camera.Unbound");
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result)
        out = settings_;
    return result;
}
Core::RuntimeResult CameraComponent::SetPerspective(const CameraSettings& value) {
    auto* world = Detail::PlayInternalAccess::World(*this);
    if (!world)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Camera.Unbound");
    Detail::ComponentRecord* c = nullptr;
    auto result = world->CheckScene(*this, Detail::Operation::Mutate, c);
    if (!result)
        return result;
    auto* domain = world->Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot);
    result = domain ? domain->CheckPerspective(value)
                    : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                      "Play.Camera.Lens");
    if (result)
        settings_ = value;
    return result;
}
}
