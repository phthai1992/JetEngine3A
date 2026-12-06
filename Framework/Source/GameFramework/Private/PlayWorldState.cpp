#include "PlayGame.h"
#include "PlayInput.h"
#include "PlayWorldState.h"
#include "PlaySessionAdapter.h"
#include "PlayAdmission.h"
#include "PlayComponent.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "EngineRuntime.h"
#include "PlayInternalAccess.h"
#include "SceneComponent.h"
#include <algorithm>
#include <cstring>

namespace JetEngine::GameFramework {
Detail::PlayWorldState::PlayWorldState(PlayAccessArena& arena,const PlayLimits& limits)
    :arena_(arena),limits_(limits),components_(limits),
     records_(limits.maxObjects?new Record[limits.maxObjects]:nullptr),
     order_(limits.maxObjects?new std::uint32_t[limits.maxObjects]:nullptr),
     commands_(limits.maxCommands?new Command[limits.maxCommands]:nullptr),
     types_(limits.maxTypes?new const ObjectRuntime::ClassInfo*[limits.maxTypes]{}:nullptr) {
    metadataBytes_ = sizeof(*this) + ArrayBytes(limits);
}
Detail::PlayWorldState::~PlayWorldState() noexcept {
    // Unbind (if still bound) and destroy component domains in strict reverse slot order (ADR-0035).
    UnbindDomains();
    for (std::size_t i = kMaxComponentDomains; i-- > 0;) {
        domains_[i].reset();
    }
}
Detail::PlayWorldState* Detail::PlayWorldState::ResolveKey(const AccessKey& key, Operation op,
                                                           Core::RuntimeResult& result) {
    if (!key.arena) {
        result = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
        return nullptr;
    }
    ScopeSlot* slot = nullptr;
    auto code = key.arena->CheckCode(key, op, &slot);
    if (code != Core::RuntimeResultCode::Success) {
        result = PlayAccessArena::Result(code);
        return nullptr;
    }
    if (!slot->provider) {
        result = PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
        return nullptr;
    }
    return slot->provider;
}
bool Detail::PlayWorldState::RegisterDomain(ComponentDomainSlot slot,
                                            std::unique_ptr<IComponentDomain> domain) noexcept {
    if (slot >= kMaxComponentDomains || !domain || domains_[slot] != nullptr) {
        return false;
    }
    domains_[slot] = std::move(domain);
    if (domainsBound_ && native_) {
        const DomainBindContext ctx{this, native_, visualStatus_, meshSelections_};
        domains_[slot]->BindWorld(ctx);
    }
    return true;
}
Detail::IComponentDomain* Detail::PlayWorldState::FindDomain(ComponentDomainSlot slot) noexcept {
    if (slot >= kMaxComponentDomains) {
        return nullptr;
    }
    return domains_[slot].get();
}
const Detail::IComponentDomain*
Detail::PlayWorldState::FindDomain(ComponentDomainSlot slot) const noexcept {
    if (slot >= kMaxComponentDomains) {
        return nullptr;
    }
    return domains_[slot].get();
}
Detail::ComponentDomainSlot
Detail::PlayWorldState::ResolveDomainSlot(const ObjectRuntime::ClassInfo& type) const noexcept {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (!domains_[i]) {
            continue;
        }
        const auto* handled = domains_[i]->HandledClass();
        if (handled && ObjectRuntime::ClassDescendsFrom(&type, *handled)) {
            return static_cast<ComponentDomainSlot>(i);
        }
    }
    return kInvalidComponentDomainSlot;
}
void Detail::PlayWorldState::BindDomains() noexcept {
    if (domainsBound_) {
        return;
    }
    domainsBound_ = true;
    const DomainBindContext ctx{this, native_, visualStatus_, meshSelections_};
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            domains_[i]->BindWorld(ctx);
        }
    }
}
void Detail::PlayWorldState::UnbindDomains() noexcept {
    if (!domainsBound_) {
        return;
    }
    domainsBound_ = false;
    for (std::size_t i = kMaxComponentDomains; i-- > 0;) {
        if (domains_[i]) {
            domains_[i]->UnbindWorld();
        }
    }
}
Core::RuntimeResult Detail::PlayWorldState::NotifyDomainPrepare(ComponentRecord& record) {
    if (record.domainSlot < kMaxComponentDomains && domains_[record.domainSlot]) {
        return domains_[record.domainSlot]->OnComponentPrepare(record);
    }
    return Core::RuntimeResult::Success();
}
void Detail::PlayWorldState::NotifyDomainEnd(ComponentRecord& record) noexcept {
    if (record.domainSlot < kMaxComponentDomains && domains_[record.domainSlot]) {
        domains_[record.domainSlot]->OnComponentEnd(record);
    }
}
Core::RuntimeResult Detail::PlayWorldState::NotifyDomainOwnerPrepare(std::uint32_t ownerIndex) {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            auto result = domains_[i]->OnOwnerPrepare(ownerIndex);
            if (!result) {
                return result;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::NotifyDomainOwnerVisibility(std::uint32_t ownerIndex,
                                                                        bool visible) {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            auto result = domains_[i]->OnOwnerVisibilityChanged(ownerIndex, visible);
            if (!result) {
                return result;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult
Detail::PlayWorldState::NotifyDomainOwnerTransformChanging(std::uint32_t ownerIndex,
                                                           const Math::Transform& local) const {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            auto result = domains_[i]->OnOwnerTransformChanging(ownerIndex, local);
            if (!result) {
                return result;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult
Detail::PlayWorldState::NotifyDomainOwnerValidateVisual(PlayVisual visual) const {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            auto result = domains_[i]->OnOwnerValidateVisual(visual);
            if (!result) {
                return result;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::NotifyDomainOwnerReserveVisual(PlayVisual visual,
                                                                           bool apply) {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            auto result = domains_[i]->OnOwnerReserveVisual(visual, apply);
            if (!result) {
                return result;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
void Detail::PlayWorldState::NotifyDomainOwnerDetaching(std::uint32_t ownerIndex) noexcept {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            domains_[i]->OnOwnerDetaching(ownerIndex);
        }
    }
}
void Detail::PlayWorldState::NotifyDomainLevelClosing(World::LevelId level) noexcept {
    for (std::size_t i = 0; i < kMaxComponentDomains; ++i) {
        if (domains_[i]) {
            domains_[i]->OnLevelClosing(level);
        }
    }
}
std::size_t Detail::PlayWorldState::ArrayBytes(const PlayLimits& limits) noexcept {
    MetadataLayout layout;
    PlayComponentState::Account(layout, limits);
    layout.Array<Record>(limits.maxObjects);
    layout.Array<std::uint32_t>(limits.maxObjects);
    layout.Array<Command>(limits.maxCommands);
    layout.Array<const ObjectRuntime::ClassInfo*>(limits.maxTypes);
    return layout.Bytes();
}
bool Detail::PlayWorldState::ValidateIssuer(const IssuerIdentity& issuer,
                                            bool allowEnding) const noexcept {
    if (!arena_.OnOwnerThread() || !native_ || !issuer.owner.IsValid() ||
        issuer.owner.domain != key_.domain)
        return false;
    const Record* owner = nullptr;
    if (issuer.ownerHint < limits_.maxObjects && records_[issuer.ownerHint].occupied &&
        records_[issuer.ownerHint].id == issuer.owner)
        owner = &records_[issuer.ownerHint];
    if (!owner)
        for (std::uint32_t i = 0; i < orderCount_; ++i) {
            const auto& r = records_[order_[i]];
            if (r.occupied && r.id == issuer.owner) {
                owner = &r;
                break;
            }
        }
    if (!owner || !owner->object || !objects_ ||
        (!allowEnding && objects_->Resolve(owner->id) != owner->object) ||
        (!allowEnding &&
         (owner->phase == RecordPhase::Ending || owner->phase == RecordPhase::Retiring)) ||
        !(allowEnding ? native_->IsLevelAlive(owner->level) : native_->IsLevelOpen(owner->level)))
        return false;
    if (issuer.kind == IssuerKind::Owner)
        return true;
    if (issuer.kind != IssuerKind::Component || !issuer.component.IsValid() ||
        issuer.component.domain != key_.domain)
        return false;
    auto matches = [&](const ComponentRecord* r) {
        return r && (r->flags & ComponentOccupied) && r->id == issuer.component &&
               r->owner < limits_.maxObjects && &records_[r->owner] == owner &&
               r->ownerGeneration == owner->id.generation && r->object &&
               (allowEnding ||
                (objects_->Resolve(r->id) == r->object && r->phase != ComponentPhase::Ending &&
                 r->phase != ComponentPhase::Retiring));
    };
    if (matches(components_.At(issuer.componentHint)))
        return true;
    for (std::uint32_t i = 0; i < limits_.maxComponents; ++i)
        if (matches(components_.At(i)))
            return true;
    return false;
}
namespace {
Detail::PlayWorldState* Resolve(const Detail::AccessKey& key, Detail::Operation op,
                                Core::RuntimeResult& result) {
    if (!key.arena) {
        result = Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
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
JET_OBJECT_IMPL_NO_FACTORY(PlayObject, ObjectRuntime::Object)
PlayWorld PlayObject::GetWorld() const noexcept {
    return owner_ ? owner_->ActorView(*this) : PlayWorld{};
}
PlayLevel PlayObject::GetLevel() const noexcept {
    return owner_ ? owner_->ActorLevel(*this) : PlayLevel{};
}
PlayRequestResult PlayObject::RequestDestroy() {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    if (ending_ != PlayEndReason::None)
        return {Core::RuntimeResult::Success(), PlayRequestDisposition::AlreadyEnding};
    return owner_ ? owner_->RequestSelf(*this)
                  : PlayRequestResult{Detail::PlayAccessArena::Result(
                        Core::RuntimeResultCode::InvalidTransition)};
}
Core::RuntimeResult PlayObject::SetUpdateEnabled(bool value) {
    return owner_ ? owner_->SetUpdate(*this, value)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayObject::SetVisible(bool value) {
    return owner_ ? owner_->SetVisibility(*this, value)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayObject::GetTransform(Math::Transform& out) const {
    if (owner_)
        return owner_->ReadTransform(*this, out);
    out = finalTransform_;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayObject::SetTransform(const Math::Transform& value) {
    return owner_ ? owner_->WriteTransform(*this, value)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
PlayInputView PlayObject::Input() const noexcept {
    return owner_ ? owner_->InputView(*this) : PlayInputView{};
}
bool PlayWorld::IsOpen() const noexcept {
    return key_.arena && key_.arena->IsOpen(key_);
}
PlayContentResult PlayWorld::LoadLevel(std::string_view key) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::RequestLevel, r);
    return w ? w->RequestContent(key, EngineRuntime::LevelTarget::Active) : PlayContentResult{r};
}
PlayContentResult PlayWorld::PreloadLevel(std::string_view key) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::RequestLevel, r);
    return w ? w->RequestContent(key, EngineRuntime::LevelTarget::Loaded) : PlayContentResult{r};
}
PlayContentResult PlayWorld::UnloadLevel(std::string_view key) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::RequestLevel, r);
    return w ? w->RequestContent(key, EngineRuntime::LevelTarget::Unloaded) : PlayContentResult{r};
}
Core::RuntimeResult PlayWorld::LevelStatus(std::string_view key, PlayLevelStatus& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::Inspect, r);
    return w ? w->ContentStatus(key, out) : r;
}
Core::RuntimeResult PlayWorld::RequestStatus(PlayContentRequestId id, PlayLevelStatus& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::Inspect, r);
    return w ? w->ContentStatus(id, out) : r;
}
Core::RuntimeResult PlayWorld::GetLevel(std::string_view key, PlayLevel& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = Resolve(key_, Detail::Operation::Inspect, r);
    if (!w)
        return r;
    r = w->DeclaredLevel(key, out);
    if (r && key_.issuer.kind == Detail::IssuerKind::Component) {
        out.key_.issuer = key_.issuer;
        out.key_.epoch = key_.epoch;
    }
    return r;
}
PlayCreateResult PlayWorld::CreateErased(const ObjectRuntime::ClassInfo& info, std::size_t size,
                                         const PlaySpawnDesc& desc, Factory factory,
                                         void* state) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Create, result);
    return world ? world->Create(info, size, desc, factory, state) : PlayCreateResult{result};
}
PlayCreateResult PlayWorld::CreateByName(std::string_view name, const PlaySpawnDesc& desc) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Create, result);
    return world ? world->CreateNamed(name, desc) : PlayCreateResult{result};
}
PlayInspectResult PlayWorld::Inspect(PlayObjectRef ref) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Inspect, result);
    return world ? world->Inspect(ref) : PlayInspectResult{result};
}
PlayInspectResult PlayWorld::FindErased(PlayObjectRef ref,
                                        const ObjectRuntime::ClassInfo& requested,
                                        Detail::PlayBorrowAccess& access) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Find, result);
    if (!world)
        return {result};
    auto found = world->Find(ref, requested, access);
    if (found && found.state == PlayReferenceState::Ready) {
        Detail::PlayInternalAccess::Key(access) = key_.arena->Capture(key_);
        Detail::PlayInternalAccess::Key(access).epoch = key_.arena->CurrentEpoch(key_);
    }
    return found;
}
PlayRequestResult PlayWorld::RequestDestroy(PlayObjectRef ref) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Destroy, result);
    return world ? world->RequestDestroy(ref) : PlayRequestResult{result};
}
Core::RuntimeResult PlayInputView::ReadSnapshot(Application::InputSnapshot& out) const {
    if (!key_.arena)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot = nullptr;
    auto code = key_.arena->CheckCode(key_, Detail::Operation::Input, &slot);
    if (code != Core::RuntimeResultCode::Success)
        return Detail::PlayAccessArena::Result(code);
    if (!slot->input)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    out = *slot->input;
    return Core::RuntimeResult::Success();
}
bool PlayInputView::IsDown(Application::InputButton button, bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!ReadSnapshot(snapshot))
        return false;
    if (requireFocus && !snapshot.focused)
        return false;
    return snapshot.IsDown(button);
}
bool PlayInputView::WasPressed(Application::InputButton button, bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!ReadSnapshot(snapshot))
        return false;
    if (requireFocus && !snapshot.focused)
        return false;
    return snapshot.WasPressed(button);
}
bool PlayInputView::WasReleased(Application::InputButton button, bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!ReadSnapshot(snapshot))
        return false;
    if (requireFocus && !snapshot.focused)
        return false;
    return snapshot.WasReleased(button);
}
Math::Vec2 PlayInputView::PointerDelta(bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!ReadSnapshot(snapshot))
        return Math::Vec2{0.0f, 0.0f};
    if (requireFocus && !snapshot.focused)
        return Math::Vec2{0.0f, 0.0f};
    return Math::Vec2{snapshot.pointerDeltaX, snapshot.pointerDeltaY};
}
Detail::PlayBorrowAccess::PlayBorrowAccess(PlayBorrowAccess&& other) noexcept {
    *this = std::move(other);
}
Detail::PlayBorrowAccess& Detail::PlayBorrowAccess::operator=(PlayBorrowAccess&& other) noexcept {
    if (this != &other) {
        key_ = other.key_;
        object_ = other.object_;
        requested_ = other.requested_;
        other.key_ = {};
        other.object_ = {};
        other.requested_ = nullptr;
    }
    return *this;
}
Core::RuntimeResult Detail::PlayBorrowAccess::UseErased(Visitor visitor, void* state) const {
    if (!key_.arena || !visitor || !requested_ || !object_.IsValid())
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Borrow");
    ScopeSlot* slot = nullptr;
    auto code = key_.arena->CheckCode(key_, Operation::Borrow, &slot);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code, "Play.Borrow");
    if (!slot->provider)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Borrow");
    BorrowedIssuer issuer(*key_.arena, key_);
    return slot->provider->Visit(object_, *requested_, visitor, state);
}
Core::RuntimeResult PlayTypeRegistry::RegisterErased(const ObjectRuntime::ClassInfo& info) {
    if (!key_.arena)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot = nullptr;
    auto code = key_.arena->CheckCode(key_, Detail::Operation::Register, &slot);
    if (code != Core::RuntimeResultCode::Success)
        return Detail::PlayAccessArena::Result(code);
    return slot->session->RegisterType(info);
}
Core::RuntimeResult
PlayTypeRegistry::RegisterComponentErased(const ObjectRuntime::ClassInfo& info) {
    if (!key_.arena)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    Detail::ScopeSlot* slot = nullptr;
    auto code = key_.arena->CheckCode(key_, Detail::Operation::Register, &slot);
    if (code != Core::RuntimeResultCode::Success)
        return Detail::PlayAccessArena::Result(code);
    return slot->session->RegisterType(info, true);
}
PlayWorld PlayGame::GetWorld() const noexcept {
    return owner_ ? owner_->IssuedWorld() : PlayWorld{};
}
Core::RuntimeResult PlayGame::RequestLevel(PlayLevelDesc level) {
    return owner_ ? owner_->RequestLevel(std::move(level))
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
PlayContentResult PlayGame::OpenWorld(Asset::AssetId id) {
    return owner_ ? owner_->OpenWorld(id)
                  : PlayContentResult{Detail::PlayAccessArena::Result(
                        Core::RuntimeResultCode::InvalidTransition)};
}
Core::RuntimeResult PlayGame::StartupStatus(PlayStartupStatus& out) const {
    return owner_ ? owner_->StartupStatus(out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayGame::RequestStatus(PlayContentRequestId id, PlayLevelStatus& out) const {
    return owner_ ? owner_->RequestStatus(id, out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayGame::ContentStatistics(PlayContentStatistics& out) const {
    return owner_ ? owner_->ContentStatistics(out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayGame::TrimContentCache() {
    return owner_ ? owner_->TrimContentCache()
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}
Core::RuntimeResult PlayGame::RecordDiagnostic(const char* stage, const char* message,
                                               bool critical) {
    return owner_ ? owner_->Diagnostic(stage, message, critical)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

PlayWorld Detail::PlayWorldState::ActorView(const PlayObject& object) const noexcept {
    if (!arena_.OnOwnerThread() || PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return {};
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return {};
    return IssuedView();
}

PlayLevel Detail::PlayWorldState::RootLevel(const AccessKey& key) const noexcept {
    if (!arena_.OnOwnerThread() || !native_)
        return {};
    return LevelView(native_->PersistentLevel(), key);
}
PlayLevel Detail::PlayWorldState::ActorLevel(const PlayObject& object) const noexcept {
    auto world = ActorView(object);
    if (!PlayInternalAccess::Key(world).arena)
        return {};
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    return LevelView(record.level);
}
Core::RuntimeResult Detail::PlayWorldState::DeclaredSlot(std::string_view name,
                                                         std::uint32_t& out) const {
    if (!streaming_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported);
    if (adapter_->boot_.rootKind == EngineRuntime::ContentRootKind::LevelDocument)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.LegacySlot");
    if (name.empty() || name.size() > 64)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto set = adapter_->activeDeclarations_;
    for (std::uint32_t i = 0; i < set.count; ++i)
        if (name == set.levels[i].key.data()) {
            out = i;
            return Core::RuntimeResult::Success();
        }
    return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
}
PlayContentResult Detail::PlayWorldState::RequestContent(std::string_view name,
                                                         EngineRuntime::LevelTarget target) {
    std::uint32_t slot = 0;
    auto r = DeclaredSlot(name, slot);
    if (!r)
        return {r};
    EngineRuntime::LevelRequestReceipt receipt;
    r = engine_->RequestLevel(slot, target, receipt);
    if (!r)
        return {r};
    const auto id = receipt.operation;
    return {r,
            {id.domain, id.world, id.attempt, id.slot, id.generation},
            static_cast<PlayContentDisposition>(receipt.disposition)};
}
namespace {
PlayLevelStatus CopyStatus(const EngineRuntime::LevelOperationStatus& status) {
    auto id = status.operation;
    PlayLevelStatus out;
    out.operation = {id.domain, id.world, id.attempt, id.slot, id.generation};
    out.actual = static_cast<PlayLevelState>(status.actual);
    out.target = status.target == EngineRuntime::LevelTarget::Active   ? PlayLevelState::Active
                 : status.target == EngineRuntime::LevelTarget::Loaded ? PlayLevelState::Loaded
                                                                       : PlayLevelState::Unloaded;
    out.state = static_cast<PlayContentState>(status.state);
    out.code = status.code;
    out.kind = static_cast<PlayContentOperationKind>(status.kind);
    out.asset = status.asset;
    return out;
}
}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(std::string_view name,
                                                          PlayLevelStatus& out) const {
    std::uint32_t slot = 0;
    auto r = DeclaredSlot(name, slot);
    if (!r)
        return r;
    EngineRuntime::LevelOperationStatus native;
    r = engine_->LevelStatus(slot, native);
    if (r)
        out = CopyStatus(native);
    return r;
}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(std::uint32_t slot,
                                                          PlayLevelStatus& out) const {
    EngineRuntime::LevelOperationStatus native;
    auto r = engine_->LevelStatus(slot, native);
    if (r)
        out = CopyStatus(native);
    return r;
}
Core::RuntimeResult Detail::PlayWorldState::ContentStatus(PlayContentRequestId id,
                                                          PlayLevelStatus& out) const {
    EngineRuntime::LevelOperationStatus native;
    auto r =
        engine_->LevelStatus({id.domain, id.world, id.attempt, id.slot, id.generation}, native);
    if (r)
        out = CopyStatus(native);
    return r;
}
Core::RuntimeResult Detail::PlayWorldState::AssetContentStatus(Asset::AssetId asset,
                                                               PlayLevelStatus& out) const {
    EngineRuntime::LevelOperationStatus native;
    auto r = engine_->StreamLevelStatus(asset, native);
    if (r)
        out = CopyStatus(native);
    return r;
}
Core::RuntimeResult Detail::PlayWorldState::DeclaredLevel(std::string_view name,
                                                          PlayLevel& out) const {
    std::uint32_t slot = 0;
    auto r = DeclaredSlot(name, slot);
    if (!r)
        return r;
    const auto id = NativeLevel(adapter_->levelInfo_[slot].instance);
    if (!id.IsValid() || !native_->IsLevelOpen(id))
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
    out = LevelView(id);
    return Core::RuntimeResult::Success();
}
World::LevelId Detail::PlayWorldState::NativeLevel(PlayLevelRef ref) const noexcept {
    if (!native_ || ref.world != key_.world || ref.worldGeneration != key_.worldGeneration)
        return {};
    return {native_->Id(), native_->Generation(), ref.index, ref.generation};
}
Core::RuntimeResult Detail::PlayWorldState::AddLevelScope(World::LevelId id) {
    AccessKey key;
    auto result = arena_.AcquireLevel(key_, id.index, id.generation, key);
    if (result)
        levelKeys_[id.index] = key;
    return result;
}
PlayLevel Detail::PlayWorldState::LevelView(World::LevelId id, AccessKey issued) const noexcept {
    if (!arena_.OnOwnerThread())
        return {};
    PlayLevel out;
    if (!native_ || !id.IsValid())
        return out;
    out.key_ = arena_.Capture(streaming_ ? levelKeys_[id.index] : key_);
    out.ref_ = {key_.world, key_.worldGeneration, id.index, id.generation};
    if (issued.issuer.kind == IssuerKind::Component) {
        out.key_.issuer = issued.issuer;
        out.key_.epoch = issued.epoch;
    }
    if (auto* slot = arena_.OwnedSlot(key_);
        slot && (slot->stage == Stage::GameClosing || slot->stage == Stage::Stop)) {
        out.key_.cleanup = true;
        out.key_.epoch = slot->epoch;
    }
    return out;
}
Detail::AccessKey Detail::PlayWorldState::ObjectKey(const PlayObject& object) const noexcept {
    if (!streaming_ || PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return arena_.Capture(key_);
    auto key = arena_.Capture(levelKeys_[records_[PlayInternalAccess::RecordIndex(object)].level.index]);
    if (auto* slot = arena_.OwnedSlot(key_);
        slot && (slot->stage == Stage::GameClosing || slot->stage == Stage::Stop ||
                 slot->stage == Stage::Release)) {
        key.cleanup = true;
        key.epoch = slot->epoch;
    }
    return key;
}
bool Detail::PlayWorldState::Belongs(PlayObjectRef object, PlayLevelRef level) const noexcept {
    return SameScope(object) && level.world == key_.world &&
           level.worldGeneration == key_.worldGeneration && object.levelIndex_ == level.index &&
           object.levelGeneration_ == level.generation;
}
PlayLevel PlayWorld::PersistentLevel() const noexcept {
    if (!key_.arena || !key_.arena->OnOwnerThread())
        return {};
    auto result = Core::RuntimeResult::Success();
    auto* world = Resolve(key_, Detail::Operation::Inspect, result);
    return world ? world->RootLevel(key_) : PlayLevel{};
}
namespace {
Detail::PlayWorldState* ResolveLevel(const Detail::AccessKey& key, PlayLevelRef ref,
                                     Detail::Operation op, Core::RuntimeResult& result) {
    auto* world = Resolve(key, op, result);
    if (!world)
        return nullptr;
    auto id = world->NativeLevel(ref);
    auto* slot = key.arena->OwnedSlot(key);
    auto* native = slot ? static_cast<World::World*>(slot->nativeWorld) : nullptr;
    if (!ref.IsValid() || !native || !native->IsLevelAlive(id) ||
        (!key.cleanup && !native->IsLevelOpen(id))) {
        result = Detail::PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
        return nullptr;
    }
    return world;
}
}
Core::RuntimeResult PlayLevel::SetVisible(bool visible) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Mutate, result);
    if (!world)
        return result;
    auto* scope = key_.arena->OwnedSlot(key_);
    auto* native = static_cast<World::World*>(scope->nativeWorld);
    return native->QueueLevelVisible(world->NativeLevel(ref_), visible);
}
Core::RuntimeResult PlayLevel::AvailableVisuals(PlayVisualChoices& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* w = ResolveLevel(key_, ref_, Detail::Operation::Inspect, r);
    if (!w)
        return r;
    PlayWorld worldView = Detail::PlayInternalAccess::MakeWorld(key_);
    return worldView.AvailableVisuals(out);
}
bool PlayLevel::IsOpen() const noexcept {
    if (!key_.arena || !key_.arena->IsOpen(key_))
        return false;
    auto* slot = key_.arena->OwnedSlot(key_);
    auto* native = slot ? static_cast<World::World*>(slot->nativeWorld) : nullptr;
    return native &&
           native->IsLevelOpen({native->Id(), native->Generation(), ref_.index, ref_.generation});
}
PlayCreateResult PlayLevel::CreateErased(const ObjectRuntime::ClassInfo& type, std::size_t size,
                                         const PlaySpawnDesc& desc, Factory factory,
                                         void* data) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Create, result);
    return world ? world->Create(type, size, desc, factory, data, world->NativeLevel(ref_))
                 : PlayCreateResult{result};
}
PlayCreateResult PlayLevel::CreateByName(std::string_view name, const PlaySpawnDesc& desc) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Create, result);
    return world ? world->CreateNamed(name, desc, world->NativeLevel(ref_))
                 : PlayCreateResult{result};
}
PlayInspectResult PlayLevel::Inspect(PlayObjectRef ref) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Inspect, result);
    if (!world)
        return {result};
    if (!world->Belongs(ref, ref_))
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};
    return world->Inspect(ref);
}
PlayInspectResult PlayLevel::FindErased(PlayObjectRef ref, const ObjectRuntime::ClassInfo& type,
                                        Detail::PlayBorrowAccess& access) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Find, result);
    if (!world)
        return {result};
    if (!world->Belongs(ref, ref_))
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};
    auto found = world->Find(ref, type, access);
    if (found.result && found.state == PlayReferenceState::Ready) {
        Detail::PlayInternalAccess::Key(access) = key_.arena->Capture(key_);
        Detail::PlayInternalAccess::Key(access).epoch = key_.arena->CurrentEpoch(key_);
    }
    return found;
}
PlayRequestResult PlayLevel::RequestDestroy(PlayObjectRef ref) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Destroy, result);
    if (!world)
        return {result};
    if (!world->Belongs(ref, ref_))
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument)};
    return world->RequestDestroy(ref);
}
Core::RuntimeResult PlayLevel::FindPreparedModel(Asset::AssetId id, PreparedModelRef& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Inspect, result);
    return world ? world->FindPreparedModel(ref_, id, out) : result;
}
Core::RuntimeResult PlayLevel::GetPreparedModelInfo(PreparedModelRef ref,
                                                    PreparedModelInfo& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Inspect, result);
    return world ? world->GetPreparedModelInfo(ref_, ref, out) : result;
}
PlayModelCreateResult PlayLevel::CreateModel(PreparedModelRef ref,
                                             const PlayModelDesc& desc) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = ResolveLevel(key_, ref_, Detail::Operation::Create, result);
    if (!world)
        return {result};
    return world->CreateModel(ref_, ref, desc);
}
namespace Detail {
namespace {
std::uint64_t ExpectedLevelDomain(PlayLevelRef levelRef) noexcept {
    return (static_cast<std::uint64_t>(levelRef.index + 1) << 32) |
           static_cast<std::uint64_t>(levelRef.generation);
}
void StampModelRef(std::uint64_t session, PlayLevelRef levelRef, std::uint32_t slot,
                   PreparedModelRef& ref) noexcept {
    ref.sessionDomain = session;
    ref.levelDomain = ExpectedLevelDomain(levelRef);
    if (ref.levelSlot == UINT32_MAX)
        ref.levelSlot = slot;
    if (ref.levelGeneration == 0)
        ref.levelGeneration = levelRef.generation;
}
struct CreateModelGuard final {
    bool& flag;
    explicit CreateModelGuard(bool& f) noexcept : flag(f) {
        flag = true;
    }
    ~CreateModelGuard() noexcept {
        flag = false;
    }
};
} // namespace
void PlayWorldState::ReleaseRecordModelReservation(Record& record) noexcept {
    reservedModelComponents_ -= std::min(reservedModelComponents_, record.reservedModelComponents);
    reservedModelBytes_ -= std::min(reservedModelBytes_, record.reservedModelBytes);
    record.reservedModelComponents = 0;
    record.reservedModelBytes = 0;
}
void PlayWorldState::CancelRecordModelBatch(Record& record) noexcept {
    if (record.modelBatchId != 0) {
        if (adapter_ && adapter_->content_)
            (void)adapter_->content_->CancelPreparedModelBatch(record.modelBatchId);
        record.modelBatchId = 0;
    }
    record.modelNodeCount = 0;
}
Core::RuntimeResult PlayWorldState::ResolveModelLevelSlot(PlayLevelRef levelRef,
                                                          std::uint32_t& outSlot,
                                                          bool requireReady) const {
    outSlot = UINT32_MAX;
    if (!adapter_ || !adapter_->content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Model");
    const auto id = NativeLevel(levelRef);
    if (!levelRef.IsValid() || !native_ || !native_->IsLevelAlive(id) || !native_->IsLevelOpen(id))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model");
    for (std::uint32_t i = 0; i < 16; ++i) {
        const auto& info = adapter_->levelInfo_[i].instance;
        if (info.world == levelRef.world && info.worldGeneration == levelRef.worldGeneration &&
            info.index == levelRef.index && info.generation == levelRef.generation) {
            outSlot = i;
            break;
        }
    }
    if (outSlot == UINT32_MAX)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model");
    if (closing_ || adapter_->levelCloseAttempted_[outSlot] || !native_->CanAdmitToLevel(id))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model");
    if (requireReady && !adapter_->levelReadyAttempted_[outSlot])
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Model.State");
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::FindPreparedModel(PlayLevelRef levelRef, Asset::AssetId modelId,
                                                      PreparedModelRef& out) {
    std::uint32_t slot = UINT32_MAX;
    auto r = ResolveModelLevelSlot(levelRef, slot, true);
    if (!r)
        return r;
    if (!modelId.IsValid())
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Model.Find");
    PreparedModelInfo info{};
    r = adapter_->content_->FindPreparedModel(slot, modelId, info);
    if (!r)
        return r;
    StampModelRef(session_, levelRef, slot, info.ref);
    if (!info.ref.IsValid())
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Model.Find");
    out = info.ref;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::GetPreparedModelInfo(PlayLevelRef levelRef,
                                                         PreparedModelRef ref,
                                                         PreparedModelInfo& out) {
    std::uint32_t slot = UINT32_MAX;
    auto r = ResolveModelLevelSlot(levelRef, slot, true);
    if (!r)
        return r;
    if (!ref.IsValid() || ref.sessionDomain != session_ ||
        ref.levelDomain != ExpectedLevelDomain(levelRef) || ref.levelSlot != slot) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model.Info");
    }
    PreparedModelInfo live{};
    r = adapter_->content_->FindPreparedModel(slot, ref.modelId, live);
    if (!r)
        return r.Code() == Core::RuntimeResultCode::NotFound
                   ? PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model.Info")
                   : r;
    StampModelRef(session_, levelRef, slot, live.ref);
    if (live.ref != ref)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Model.Info");
    out = live;
    return Core::RuntimeResult::Success();
}
PlayModelCreateResult PlayWorldState::CreateModel(PlayLevelRef levelRef, PreparedModelRef ref,
                                                  const PlayModelDesc& desc) {
    if (inCreateModel_ || inModelComposition_)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                        "Play.Model.Create")};
    CreateModelGuard guard(inCreateModel_);
    std::uint32_t slot = UINT32_MAX;
    auto r = ResolveModelLevelSlot(levelRef, slot, true);
    if (!r)
        return {r};
    if (!PlayAdmission::ValidPlacement(desc.transform))
        return {
            PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Model.Create")};
    if (desc.overrideCount > kMaxPreparedModelOverrides)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                        "Play.Model.Create")};
    if (desc.overrideCount > 0 && !desc.overrides)
        return {
            PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Model.Create")};
    PreparedModelInfo live{};
    r = GetPreparedModelInfo(levelRef, ref, live);
    if (!r)
        return {r};

    CompositionRequirements req{};
    std::uint64_t batchId = 0;
    r = adapter_->content_->ReservePreparedModelBatch(slot, ref.modelIndex, desc, req, batchId);
    if (!r)
        return {r};
    auto cancelFail = [&](Core::RuntimeResultCode code, const char* stage) {
        (void)adapter_->content_->CancelPreparedModelBatch(batchId);
        return PlayModelCreateResult{PlayAccessArena::Result(code, stage)};
    };
    const auto factoryDesc = adapter_->content_->DefaultModelObject();
    if (!factoryDesc.type || !factoryDesc.factory ||
        !ObjectRuntime::ClassDescendsFrom(factoryDesc.type, PlayObject::StaticClass()) ||
        factoryDesc.type->size < sizeof(PlayObject) || req.owners != 1 || req.components == 0 ||
        req.components >= 64 || req.ownerBytes != factoryDesc.type->size) {
        return cancelFail(Core::RuntimeResultCode::InvalidArgument, "Play.Model.Create");
    }
    if (orderCount_ >= limits_.maxObjects || pendingCount_ >= limits_.maxPendingPreparations ||
        !limits_.maxComponentsPerOwner || req.components > limits_.maxComponentsPerOwner - 1 ||
        reservedModelComponents_ >= limits_.maxComponents ||
        req.components > limits_.maxComponents - reservedModelComponents_ - 1 ||
        components_.orderCount_ >
            limits_.maxComponents - reservedModelComponents_ - 1 - req.components ||
        req.ownerBytes > limits_.maxObjectBytes ||
        sizeof(SceneComponent) > limits_.maxObjectBytes ||
        req.ownerBytes > limits_.nativeObjectBytes ||
        sizeof(SceneComponent) > limits_.nativeObjectBytes - req.ownerBytes ||
        req.componentBytes > limits_.nativeObjectBytes - req.ownerBytes - sizeof(SceneComponent) ||
        reservedModelBytes_ > limits_.nativeObjectBytes - req.ownerBytes - sizeof(SceneComponent) -
                                  req.componentBytes ||
        nativeBytes_ > limits_.nativeObjectBytes - req.ownerBytes - sizeof(SceneComponent) -
                           req.componentBytes - reservedModelBytes_ ||
        nextSequence_ >= limits_.maxCreationSequence ||
        limits_.maxCreationSequence - nextSequence_ < 2u + req.components ||
        boundary_ >= limits_.maxBoundarySequence) {
        return cancelFail(Core::RuntimeResultCode::CapacityExceeded, "Play.Model.Create");
    }
    PlaySpawnDesc spawn{};
    spawn.transform = desc.transform;
    spawn.updateEnabled = false;
    spawn.visible = desc.visible;
    spawn.visual = {};
    auto created = Create(*factoryDesc.type, factoryDesc.type->size, spawn, factoryDesc.factory,
                          nullptr, NativeLevel(levelRef), nullptr, true);
    if (!created) {
        (void)adapter_->content_->CancelPreparedModelBatch(batchId);
        return {created.result};
    }
    auto* record = Locate(created.object);
    if (!record) {
        (void)adapter_->content_->CancelPreparedModelBatch(batchId);
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                        "Play.Model.Create")};
    }
    record->modelBatchId = batchId;
    record->modelNodeCount = req.components;
    record->reservedModelComponents = req.components;
    record->reservedModelBytes = req.componentBytes;
    reservedModelComponents_ += req.components;
    reservedModelBytes_ += req.componentBytes;
    return {Core::RuntimeResult::Success(), created.object, 1u, 1u + req.components};
}
}
bool Detail::PlayWorldState::SameScope(PlayObjectRef ref) const noexcept {
    return ref.IsValid() && ref.Object().domain == key_.domain && ref.WorldId() == key_.world &&
           ref.WorldGeneration() == key_.worldGeneration;
}
Detail::Record* Detail::PlayWorldState::Locate(PlayObjectRef ref) const noexcept {
    // Exact full identity before any live-type inspection. A reused native slot
    // is never substituted for a stale reference.
    for (std::uint32_t i = 0; i < orderCount_; ++i) {
        auto& record = records_[order_[i]];
        if (record.occupied && record.id == ref.Object())
            return objects_->Resolve(record.id) ? &record : nullptr;
    }
    return nullptr;
}
PlayInspectResult Detail::PlayWorldState::Inspect(PlayObjectRef ref,
                                                  const ObjectRuntime::ClassInfo* requested) const {
    if (!SameScope(ref))
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Inspect")};
    auto* record = Locate(ref);
    if (!record)
        return {Core::RuntimeResult::Success(), ref, PlayReferenceState::Expired};
    if (requested && !ObjectRuntime::ClassDescendsFrom(record->type, *requested))
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Find")};
    const auto state =
        record->phase == RecordPhase::Ready &&
                (!streaming_ || (ready_ && native_->IsLevelPublished(record->level)))
            ? PlayReferenceState::Ready
        : (record->phase == RecordPhase::Ending || record->phase == RecordPhase::Retiring)
            ? PlayReferenceState::Ending
            : PlayReferenceState::Pending;
    return {Core::RuntimeResult::Success(), ref, state};
}
PlayInspectResult Detail::PlayWorldState::Find(PlayObjectRef ref,
                                               const ObjectRuntime::ClassInfo& requested,
                                               PlayBorrowAccess& access) {
    auto result = Inspect(ref, &requested);
    if (!result || result.state != PlayReferenceState::Ready)
        return result;
    auto* slot = arena_.OwnedSlot(key_);
    PlayInternalAccess::Key(access) = arena_.Capture(key_);
    PlayInternalAccess::Key(access).epoch = slot->epoch;
    PlayInternalAccess::Object(access) = ref;
    PlayInternalAccess::Requested(access) = &requested;
    return result;
}
Core::RuntimeResult
Detail::PlayWorldState::Visit(PlayObjectRef ref, const ObjectRuntime::ClassInfo& requested,
                              Core::RuntimeResult (*visitor)(ObjectRuntime::Object&, void*),
                              void* state) {
    auto inspected = Inspect(ref, &requested);
    if (!inspected)
        return inspected.result;
    if (inspected.state != PlayReferenceState::Ready)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Borrow");
    auto* record = Locate(ref);
    if (!record || !record->object ||
        objects_->Resolve(record->id) != static_cast<ObjectRuntime::Object*>(record->object))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Borrow");
    StageOverride scope(arena_, key_, Stage::Visitor);
    return visitor(*record->object,
                   state); // call-only reference; outer hook owns the cleanup boundary
}
Core::RuntimeResult Detail::PlayWorldState::ReadTransform(const PlayObject& object,
                                                          Math::Transform& out) const {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code = arena_.CheckCode(ObjectKey(object), Operation::OwnRead);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    if (PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    out = record.transform;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::WriteTransform(PlayObject& object,
                                                           const Math::Transform& local) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code = arena_.CheckCode(ObjectKey(object), Operation::Mutate);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    if (PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    if (record.phase == RecordPhase::Ending || record.phase == RecordPhase::Retiring)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    if (!PlayAdmission::ValidPlacement(local))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Transform");
    auto transformCheck = NotifyDomainOwnerTransformChanging(PlayInternalAccess::RecordIndex(object), local);
    if (!transformCheck)
        return transformCheck;
    if (record.entity.IsValid() && !native_->SetLocalTransform(record.entity, local))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Transform");
    record.transform = local;
    PlayInternalAccess::FinalTransform(object) = local;
    return Core::RuntimeResult::Success();
}
PlayInputView Detail::PlayWorldState::InputView(const PlayObject& object) const noexcept {
    PlayInputView view;
    if (!arena_.OnOwnerThread() || PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return view;
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return view;
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot)
        return view;
    auto key = ObjectKey(object);
    key.epoch = slot->epoch;
    if (arena_.CheckCode(key, Operation::Input) == Core::RuntimeResultCode::Success)
        view.key_ = key;
    return view;
}
Core::RuntimeResult Detail::PlayWorldState::MutableActor(PlayObject& object, Record*& out) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code = arena_.CheckCode(ObjectKey(object), Operation::Mutate);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    if (PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    if (record.phase == RecordPhase::Ending || record.phase == RecordPhase::Retiring)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    out = &record;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::SetUpdate(PlayObject& object, bool value) {
    Record* record = nullptr;
    auto result = MutableActor(object, record);
    if (!result)
        return result;
    if (record->desiredUpdate == value)
        return Core::RuntimeResult::Success();
    if (!ReserveCommand(PlayInternalAccess::RecordIndex(object)))
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.SetUpdateEnabled");
    record->desiredUpdate = value;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::PlayWorldState::SetVisibility(PlayObject& object, bool value) {
    Record* record = nullptr;
    auto result = MutableActor(object, record);
    if (!result)
        return result;
    if (record->visible == value)
        return Core::RuntimeResult::Success();
    result = NotifyDomainOwnerVisibility(PlayInternalAccess::RecordIndex(object), value);
    if (!result)
        return result;
    record->visible = value;
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::GameFramework
