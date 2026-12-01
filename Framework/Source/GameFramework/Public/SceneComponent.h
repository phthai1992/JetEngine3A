#pragma once
#include "PlayComponent.h"
namespace JetEngine::GameFramework {
class SceneComponent : public PlayComponent {
    JET_OBJECT_BODY(SceneComponent, PlayComponent)
public:
    // Owner-thread checked copies; failures leave outputs unchanged. Current
    // reads include writes earlier in the callback; Stop/Release read snapshots.
    // Attachment never changes ownership. @root borrows the owner's placement.
    SceneComponent() = default;
    Core::RuntimeResult GetLocalTransform(Math::Transform&) const;
    Core::RuntimeResult SetLocalTransform(const Math::Transform&);
    Core::RuntimeResult GetWorldMatrix(Math::Mat4&) const;
    Core::RuntimeResult GetParent(PlayComponentRef&) const;
    // Empty parent means @root. Accepted work applies at the next managed
    // boundary; one pending token, retained until next acceptance or reaping.
    ComponentOperationResult AttachTo(PlayComponentRef, SceneAttachmentRule);
    Core::RuntimeResult OperationStatus(ComponentOperationToken, ComponentOperationStatus&) const;
    bool IsRoot() const noexcept {
        return root_;
    }

private:
    friend class Detail::PlayComponentDispatcher;
    friend class Detail::PlayComponentState;
    friend class Detail::PlayWorldState;
    Math::Transform local_ = Math::Transform::Identity();
    Math::Mat4 finalWorld_ = Math::Mat4::Identity();
    PlayComponentRef parent_{};
    bool root_ = false; // @root borrows the owner's Entity; it never destroys it
};
}
