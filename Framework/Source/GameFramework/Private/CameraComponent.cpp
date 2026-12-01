#include "CameraComponent.h"
#include "PlayWorldState.h"
#include "ViewMatrices.h"
#include <cmath>
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(CameraComponent, SceneComponent)
Core::RuntimeResult CameraComponent::GetPerspective(CameraSettings& out) const {
    if (!world_)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Camera.Unbound");
    Detail::ComponentRecord* c = nullptr;
    auto result = world_->CheckScene(*this, Detail::Operation::OwnRead, c);
    if (result)
        out = settings_;
    return result;
}
Core::RuntimeResult CameraComponent::SetPerspective(const CameraSettings& value) {
    if (!world_)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Camera.Unbound");
    Detail::ComponentRecord* c = nullptr;
    auto result = world_->CheckScene(*this, Detail::Operation::Mutate, c);
    if (!result)
        return result;
    result = world_->CheckPerspective(value);
    if (result)
        settings_ = value;
    return result;
}
}
namespace JetEngine::GameFramework::Detail {
Core::RuntimeResult PlayWorldState::CheckPerspective(const CameraSettings& value) const {
    if (!std::isfinite(value.verticalFovRadians) || !std::isfinite(value.nearPlane) ||
        !std::isfinite(value.farPlane) || value.verticalFovRadians <= 0 ||
        value.verticalFovRadians >= 3.14159265358979323846 || value.nearPlane <= 0 ||
        value.farPlane <= value.nearPlane)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Lens");
    auto projection = Math::Mat4::Identity();
    return RenderCore::TryMakePerspective(value.verticalFovRadians, 1, value.nearPlane,
                                          value.farPlane, projection);
}
}
