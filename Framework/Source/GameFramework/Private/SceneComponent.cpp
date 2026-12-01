#include "SceneComponent.h"
#include "PlayInternalAccess.h"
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
    auto* w = Detail::PlayInternalAccess::World(*this); return w ? w->ReadSceneLocal(*this, out) : Unbound();
}
Core::RuntimeResult SceneComponent::SetLocalTransform(const Math::Transform& local) {
    auto* w = Detail::PlayInternalAccess::World(*this); return w ? w->WriteSceneLocal(*this, local) : Unbound();
}
Core::RuntimeResult SceneComponent::GetWorldMatrix(Math::Mat4& out) const {
    auto* w = Detail::PlayInternalAccess::World(*this); return w ? w->ReadSceneWorld(*this, out) : Unbound();
}
Core::RuntimeResult SceneComponent::GetParent(PlayComponentRef& out) const {
    auto* w = Detail::PlayInternalAccess::World(*this); return w ? w->ReadSceneParent(*this, out) : Unbound();
}
ComponentOperationResult SceneComponent::AttachTo(PlayComponentRef parent,
                                                  SceneAttachmentRule rule) {
    auto* w = Detail::PlayInternalAccess::World(*this); return w ? w->AttachScene(*this, parent, rule) : ComponentOperationResult{Unbound()};
}
Core::RuntimeResult SceneComponent::OperationStatus(ComponentOperationToken token,
                                                    ComponentOperationStatus& out) const {
    auto* w = Detail::PlayInternalAccess::World(*this); if (!w)
        return Unbound();
    if (!w->OnOwnerThread())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (token.component != Reference())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    return w->QueryComponentOperation(w->ComponentKeyFor(*this), Detail::PlayInternalAccess::Owner(*this), token, out);
}
}
