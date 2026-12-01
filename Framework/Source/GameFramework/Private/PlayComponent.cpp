#include "PlayComponent.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"
#include "PlaySessionAdapter.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(PlayComponent, ObjectRuntime::Object)
PlayComponentRef PlayComponent::Reference() const noexcept {
    return world_ && world_->ComponentKeyFor(*this).arena ? world_->ComponentReference(record_)
                                                          : PlayComponentRef{};
}
PlayObjectRef PlayComponent::GetOwnerRef() const noexcept {
    return Reference().Owner();
}
ComponentKey PlayComponent::GetKey() const {
    return world_ ? world_->CopiedComponentKey(*this) : ComponentKey{};
}
PlayWorld PlayComponent::GetWorld() const noexcept {
    return world_ ? world_->ComponentView(*this) : PlayWorld{};
}
PlayLevel PlayComponent::GetLevel() const noexcept {
    return world_ ? world_->ComponentLevel(*this) : PlayLevel{};
}
PlayInputView PlayComponent::Input() const noexcept {
    return world_ ? world_->ComponentInput(*this) : PlayInputView{};
}
PlayLevelManager PlayComponent::GetLevelManager() const noexcept {
    return world_ ? world_->ComponentManager(*this) : PlayLevelManager{};
}
PlayInspectResult PlayComponent::FindOwnerErased(const ObjectRuntime::ClassInfo& type,
                                                 Detail::PlayBorrowAccess& access) const {
    using C = Core::RuntimeResultCode;
    if (world_ && !world_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(C::ThreadViolation)};
    if (!world_)
        return {Detail::PlayAccessArena::Result(C::InvalidTransition)};
    const auto key = world_->ComponentKeyFor(*this);
    auto code = key.arena ? key.arena->CheckCode(key, Detail::Operation::Find) : C::Cancelled;
    if (code != C::Success)
        return {Detail::PlayAccessArena::Result(code)};
    auto found = world_->Find(owner_, type, access);
    if (found && found.state == PlayReferenceState::Ready)
        Detail::PlayInternalAccess::Key(access) = key;
    return found;
}
Core::RuntimeResult PlayComponent::OnPrepare() {
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponent::OnStart() {
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponent::OnUpdate(float) {
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponent::OnStop(PlayEndReason) {
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponent::OnRelease() {
    return Core::RuntimeResult::Success();
}
// Only initialized native admission can bind the exact qualified owner.
bool PlayComponent::AcceptAdmission(ObjectRuntime::ObjectAdmissionMode mode,
                                    ObjectRuntime::ObjectId id) const noexcept {
    return mode == ObjectRuntime::ObjectAdmissionMode::Owned && world_ &&
           world_->ComponentAdmissionAllowed(*this, id);
}

}
namespace JetEngine::GameFramework::Detail {
ComponentKey PlayWorldState::CopiedComponentKey(const PlayComponent& component) const noexcept {
    return ComponentKeyFor(component).arena ? components_.At(PlayInternalAccess::RecordIndex(component))->key
                                            : ComponentKey{};
}
PlayWorld PlayWorldState::ComponentView(const PlayComponent& component) const noexcept {
    const auto issued = ComponentKeyFor(component);
    if (!issued.arena)
        return {};
    auto view = IssuedView();
    if (PlayInternalAccess::Key(view).arena) {
        PlayInternalAccess::Key(view).issuer = issued.issuer;
        PlayInternalAccess::Key(view).epoch = issued.epoch;
    }
    return view;
}
PlayLevel PlayWorldState::ComponentLevel(const PlayComponent& component) const noexcept {
    const auto issued = ComponentKeyFor(component);
    if (!issued.arena)
        return {};
    return LevelView(records_[components_.At(PlayInternalAccess::RecordIndex(component))->owner].level, issued);
}
PlayInputView PlayWorldState::ComponentInput(const PlayComponent& component) const noexcept {
    PlayInputView view;
    view.key_ = ComponentKeyFor(component);
    return view;
}
PlayLevelManager PlayWorldState::ComponentManager(const PlayComponent& component) const noexcept {
    const auto issued = ComponentKeyFor(component);
    if (!issued.arena || !adapter_)
        return {};
    auto manager = adapter_->IssuedManager(issued.issuer.owner);
    if (manager.key_.arena) {
        manager.key_.issuer = issued.issuer;
        manager.key_.epoch = issued.epoch;
    }
    return manager;
}
}
namespace JetEngine::GameFramework {
bool PlayComponent::AcceptDestroyRequest() noexcept {
    return nativeReleaseReady_;
}
Core::RuntimeResult PlayComponent::SetUpdateEnabled(bool enabled) {
    using C = Core::RuntimeResultCode;
    if (!world_)
        return Detail::PlayAccessArena::Result(C::InvalidTransition);
    if (!world_->OnOwnerThread())
        return Detail::PlayAccessArena::Result(C::ThreadViolation);
    return world_->SetComponentUpdate(*this, enabled);
}
PlayRequestResult PlayComponent::RequestRemove(ComponentRemovalPolicy policy) {
    if (world_ && !world_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    // An inert repeat on this member grants no renewed command authority.
    if (ending_ != PlayEndReason::None)
        return {Core::RuntimeResult::Success(), PlayRequestDisposition::AlreadyEnding};
    return world_ ? world_->RemoveComponent(world_->ComponentKeyFor(*this), owner_, Reference(),
                                            policy)
                  : PlayRequestResult{Detail::PlayAccessArena::Result(
                        Core::RuntimeResultCode::InvalidTransition)};
}

}
