#include "PlayWorldState.h"
#include "ComponentBuilder.h"
namespace JetEngine::GameFramework {
namespace {
Detail::PlayWorldState* ResolveComponent(const Detail::AccessKey& key, Detail::Operation op,
                                         Core::RuntimeResult& result) {
    if (!key.arena) {
        result = Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
        return nullptr;
    }
    Detail::ScopeSlot* slot = nullptr;
    auto code = key.arena->CheckCode(key, op, &slot);
    if (code != Core::RuntimeResultCode::Success) {
        result = Detail::PlayAccessArena::Result(code);
        return nullptr;
    }
    if (!slot->provider) {
        result = Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
        return nullptr;
    }
    return slot->provider;
}
}
Core::RuntimeResult Detail::PlayComponentBorrowAccess::UseErased(Visitor visitor,
                                                                 void* data) const {
    if (!visitor || !requested_ || !component_.IsValid())
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Component.Borrow");
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(key_, Operation::Borrow, r);
    if (!w)
        return r;
    BorrowedIssuer issuer(*key_.arena, key_);
    return w->VisitComponent(component_, *requested_, visitor, data);
}
PlayComponentCreateResult PlayObject::AddComponentErased(const ObjectRuntime::ClassInfo& type,
                                                         std::size_t bytes,
                                                         const ComponentSpawnDesc& d,
                                                         ComponentFactory f, void* p) {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(owner_ ? owner_->OwnerComponentKey(*this) : Detail::AccessKey{},
                               Detail::Operation::Create, r);
    return w ? w->CreateComponent(GetRootComponent().Owner(), type, bytes, d, f, p)
             : PlayComponentCreateResult{r};
}
PlayComponentInspectResult PlayObject::InspectComponent(PlayComponentRef ref) const {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(owner_ ? owner_->OwnerComponentKey(*this) : Detail::AccessKey{},
                               Detail::Operation::Inspect, r);
    return w ? w->InspectComponent(GetRootComponent().Owner(), ref) : PlayComponentInspectResult{r};
}
PlayComponentInspectResult
PlayObject::FindComponentErased(PlayComponentRef ref, std::string_view key, bool byKey,
                                const ObjectRuntime::ClassInfo& type,
                                Detail::PlayComponentBorrowAccess& access) const {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(owner_ ? owner_->OwnerComponentKey(*this) : Detail::AccessKey{},
                               Detail::Operation::Find, r);
    return w ? w->FindComponent(GetRootComponent().Owner(), ref, key, byKey, type, access)
             : PlayComponentInspectResult{r};
}
PlayComponentListResult PlayObject::ListComponentsErased(const ObjectRuntime::ClassInfo& type,
                                                         PlayComponentRef* out,
                                                         std::size_t cap) const {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(owner_ ? owner_->OwnerComponentKey(*this) : Detail::AccessKey{},
                               Detail::Operation::Inspect, r);
    return w ? w->ListComponents(GetRootComponent().Owner(), type, out, cap)
             : PlayComponentListResult{r};
}
Core::RuntimeResult PlayObject::GetComponentDiagnostic(PlayComponentRef ref,
                                                       ComponentDiagnosticStatus& out) const {
    if (owner_ && !owner_->OnOwnerThread())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(owner_ ? owner_->OwnerComponentKey(*this) : Detail::AccessKey{},
                               Detail::Operation::Diagnostic, r);
    return w ? w->ComponentDiagnostic(GetRootComponent().Owner(), ref, out) : r;
}
PlayComponentRef PlayObject::GetRootComponent() const noexcept {
    return owner_ && owner_->OnOwnerThread() ? owner_->RootComponentFor(*this) : PlayComponentRef{};
}
Core::RuntimeResult PlayObject::QueryComponentOperation(ComponentOperationToken token,
                                                        ComponentOperationStatus& out) const {
    if (owner_ && !owner_->OnOwnerThread())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    return owner_ ? owner_->QueryComponentOperation(owner_->OwnerComponentKey(*this),
                                                    GetRootComponent().Owner(), token, out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
PlayComponentInspectResult PlayComponent::InspectComponent(PlayComponentRef ref) const {
    if (world_ && !world_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(world_ ? world_->ComponentKeyFor(*this) : Detail::AccessKey{},
                               Detail::Operation::Inspect, r);
    return w ? w->InspectComponent(owner_, ref) : PlayComponentInspectResult{r};
}
PlayComponentInspectResult
PlayComponent::FindComponentErased(PlayComponentRef ref, std::string_view key, bool byKey,
                                   const ObjectRuntime::ClassInfo& type,
                                   Detail::PlayComponentBorrowAccess& access) const {
    if (world_ && !world_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    const auto issued = world_ ? world_->ComponentKeyFor(*this) : Detail::AccessKey{};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(issued, Detail::Operation::Find, r);
    if (!w)
        return {r};
    auto found = w->FindComponent(owner_, ref, key, byKey, type, access);
    if (found && found.state == PlayReferenceState::Ready)
        access.key_ = issued;
    return found;
}
PlayComponentListResult PlayComponent::ListComponentsErased(const ObjectRuntime::ClassInfo& type,
                                                            PlayComponentRef* out,
                                                            std::size_t cap) const {
    if (world_ && !world_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(world_ ? world_->ComponentKeyFor(*this) : Detail::AccessKey{},
                               Detail::Operation::Inspect, r);
    return w ? w->ListComponents(owner_, type, out, cap) : PlayComponentListResult{r};
}
PlayComponentCreateResult ComponentBuilder::AddErased(const ObjectRuntime::ClassInfo& type,
                                                      std::size_t bytes,
                                                      const ComponentSpawnDesc& d, Factory f,
                                                      void* p) {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(key_, Detail::Operation::Compose, r);
    return w ? w->CreateComponent(owner_, type, bytes, d, f, p) : PlayComponentCreateResult{r};
}
PlayComponentRef ComponentBuilder::Root() const noexcept {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(key_, Detail::Operation::Compose, r);
    return w ? w->RootComponent(owner_) : PlayComponentRef{};
}
Core::RuntimeResult ComponentBuilder::ReferenceByKey(std::string_view key,
                                                     PlayComponentRef& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(key_, Detail::Operation::Compose, r);
    return w ? w->ReferenceByKey(owner_, key, out) : r;
}
Core::RuntimeResult ComponentBuilder::SetScenePlacement(PlayComponentRef ref,
                                                        const ScenePlacementDesc& p) {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(key_, Detail::Operation::Compose, r);
    return w ? w->InitialPlacement(owner_, ref, p) : r;
}
PlayComponentCreateResult IPlayLevelContentSession::ConstructComponent(
    ComponentBuilder& b, const ObjectRuntime::ClassInfo& t, const ComponentSpawnDesc& d,
    PlayComponentCreateResult (*f)(ComponentBuilder&, const ComponentSpawnDesc&, const void*),
    const void* config) {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveComponent(b.key_, Detail::Operation::Compose, r);
    return w ? w->ConstructComponent(b, b.owner_, t, d, f, config) : PlayComponentCreateResult{r};
}
}
