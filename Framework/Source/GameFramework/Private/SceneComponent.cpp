#include "SceneComponent.h"
#include "PlayWorldState.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(SceneComponent, PlayComponent)
namespace {
Core::RuntimeResult Unbound() {
    return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Scene.Unbound");
}
}
Core::RuntimeResult SceneComponent::GetLocalTransform(Math::Transform& out) const {
    return world_ ? world_->ReadSceneLocal(*this, out) : Unbound();
}
Core::RuntimeResult SceneComponent::SetLocalTransform(const Math::Transform& local) {
    return world_ ? world_->WriteSceneLocal(*this, local) : Unbound();
}
Core::RuntimeResult SceneComponent::GetWorldMatrix(Math::Mat4& out) const {
    return world_ ? world_->ReadSceneWorld(*this, out) : Unbound();
}
Core::RuntimeResult SceneComponent::GetParent(PlayComponentRef& out) const {
    return world_ ? world_->ReadSceneParent(*this, out) : Unbound();
}
ComponentOperationResult SceneComponent::AttachTo(PlayComponentRef parent,
                                                  SceneAttachmentRule rule) {
    return world_ ? world_->AttachScene(*this, parent, rule) : ComponentOperationResult{Unbound()};
}
Core::RuntimeResult SceneComponent::OperationStatus(ComponentOperationToken token,
                                                    ComponentOperationStatus& out) const {
    if (!world_)
        return Unbound();
    if (!world_->OnOwnerThread())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (token.component != Reference())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    return world_->QueryComponentOperation(world_->ComponentKeyFor(*this), owner_, token, out);
}
}
