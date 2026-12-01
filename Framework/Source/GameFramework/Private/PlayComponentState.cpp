#include "PlayComponentState.h"
#include "PlayWorldState.h"
#include "PlayAdmission.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "PlayComponentDispatcher.h"
#include "EntityTransform.h"
#include "PlaySessionAdapter.h"
#include <algorithm>
namespace JetEngine::GameFramework::Detail {
void PlayWorldState::ComponentStatistics(PlayContentStatistics& out) const noexcept {
    out.components = out.pendingComponents = out.endingComponents = out.retiringComponents =
        out.componentCommands = 0;
    for (std::uint32_t i = 0; i < components_.orderCount_; ++i) {
        const auto& c = components_.records_[components_.order_[i]];
        if (!(c.flags & ComponentOccupied))
            continue;
        ++out.components;
        switch (c.phase) {
        case ComponentPhase::Pending:
        case ComponentPhase::Prepared:
            ++out.pendingComponents;
            break;
        case ComponentPhase::Ending:
            ++out.endingComponents;
            break;
        case ComponentPhase::Retiring:
            ++out.retiringComponents;
            break;
        default:
            break;
        }
    }
    for (std::uint32_t i = 0; i < commandCount_; ++i)
        if (commands_[i].kind == WorkKind::Component)
            ++out.componentCommands;
}
Core::RuntimeResult PlayWorldState::ApplyOwnerVisibility(Record& owner, bool visible) {
    auto result = ApplyVisual(owner, owner.visual, visible);
    if (!result)
        return result;
    const auto* links = components_.Owner(static_cast<std::uint32_t>(&owner - records_.get()));
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner) {
        auto& c = components_.records_[i];
        if (!c.object ||
            !ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()) ||
            c.phase == ComponentPhase::Ending || c.phase == ComponentPhase::Retiring)
            continue;
        auto& mesh = static_cast<StaticMeshComponent&>(*c.object);
        result = ApplyMesh(c, mesh, mesh.visual_, visible, mesh.visible_);
        if (!result) {
            // Commit the logical owner flag only after all technical lanes
            // succeed. Roll back earlier lanes using their retained selections.
            (void)ApplyVisual(owner, owner.visual, owner.visible);
            for (auto j = links->first; j != i; j = components_.records_[j].nextOwner) {
                auto& previous = components_.records_[j];
                if (!previous.object || previous.phase == ComponentPhase::Ending ||
                    previous.phase == ComponentPhase::Retiring ||
                    !ObjectRuntime::ClassDescendsFrom(previous.type,
                                                      StaticMeshComponent::StaticClass()))
                    continue;
                auto& old = static_cast<StaticMeshComponent&>(*previous.object);
                (void)ApplyMesh(previous, old, old.visual_, owner.visible, old.visible_);
            }
            return result;
        }
    }
    return Core::RuntimeResult::Success();
}
namespace {
// Same-owner scene ancestry is bounded by the existing 64-member ceiling.
// Read current technical local values without mutating World's settlement cache
// or allocating another capture. Multiply parent-first, as World settlement does.
bool CurrentSceneWorld(const World::World& world, World::EntityId entity,
                       Math::Mat4& out) noexcept {
    if (!entity.IsValid())
        return false;
    std::array<Math::Transform, 64> path;
    std::size_t count = 0;
    while (entity.IsValid()) {
        if (count == path.size() || !world.GetLocalTransform(entity, path[count]))
            return false;
        ++count;
        World::EntityId parent;
        if (!world.GetParent(entity, parent))
            return false;
        entity = parent;
    }
    auto value = Math::Mat4::Identity();
    while (count)
        value = value * World::ToWorldMatrix(path[--count]);
    out = value;
    return true;
}
}
Core::RuntimeResult PlayWorldState::CheckScene(const SceneComponent& scene, Operation op,
                                               ComponentRecord*& out) const {
    using C = Core::RuntimeResultCode;
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(C::ThreadViolation);
    const auto code = arena_.CheckCode(ComponentKeyFor(scene), op);
    if (code != C::Success)
        return PlayAccessArena::Result(code);
    auto* c = LocateComponent(scene.Reference());
    if (!c || c->object != &scene)
        return PlayAccessArena::Result(C::Cancelled);
    out = c;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadSceneLocal(const SceneComponent& scene,
                                                   Math::Transform& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(scene, Operation::OwnRead, c);
    if (!result)
        return result;
    // Logical Ending freezes final values for Stop/Release; ordinary issuers
    // cannot pass CheckScene after removal.
    if (c->phase == ComponentPhase::Ending || c->phase == ComponentPhase::Retiring)
        out = scene.local_;
    else if (c->flags & ComponentRoot)
        out = records_[c->owner].transform;
    else
        out = scene.local_;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::WriteSceneLocal(SceneComponent& scene,
                                                    const Math::Transform& local) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(scene, Operation::Mutate, c);
    if (!result)
        return result;
    if (!PlayAdmission::ValidPlacement(local))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Scene.Transform");
    if (c->flags & ComponentRoot) {
        result = WriteTransform(*records_[c->owner].object, local);
        if (!result)
            return result;
    } else if (!c->entity.IsValid() || !native_->SetLocalTransform(c->entity, local))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    scene.local_ = local;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadSceneWorld(const SceneComponent& scene,
                                                   Math::Mat4& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(scene, Operation::OwnRead, c);
    if (!result)
        return result;
    auto value = scene.finalWorld_;
    if (c->phase != ComponentPhase::Ending && c->phase != ComponentPhase::Retiring &&
        (!native_ || !CurrentSceneWorld(*native_, c->entity, value)))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    out = value;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadSceneParent(const SceneComponent& scene,
                                                    PlayComponentRef& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(scene, Operation::OwnRead, c);
    if (!result)
        return result;
    out = scene.parent_;
    return Core::RuntimeResult::Success();
}
void PlayWorldState::SnapshotScene(ComponentRecord& c) noexcept {
    if (!c.object || !ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass()))
        return;
    auto& scene = static_cast<SceneComponent&>(*c.object);
    if (c.flags & ComponentRoot)
        scene.local_ = records_[c.owner].transform;
    if (native_ && c.entity.IsValid())
        (void)CurrentSceneWorld(*native_, c.entity, scene.finalWorld_);
}
ComponentOperationResult PlayWorldState::AttachScene(SceneComponent& scene, PlayComponentRef parent,
                                                     SceneAttachmentRule rule) {
    using C = Core::RuntimeResultCode;
    auto fail = [](C c) {
        return ComponentOperationResult{PlayAccessArena::Result(c, "Play.Scene.Attach")};
    };
    ComponentRecord* c = nullptr;
    auto checked = CheckScene(scene, Operation::Mutate, c);
    if (!checked)
        return {checked};
    if ((c->flags & ComponentRoot) ||
        (rule != SceneAttachmentRule::KeepLocal && rule != SceneAttachmentRule::KeepWorld))
        return fail(C::InvalidArgument);
    const auto ref = scene.Reference();
    if (!parent.IsValid())
        parent = RootComponent(ref.Owner());
    auto* p = LocateComponent(parent);
    if (!p || parent.Owner() != ref.Owner() || !p->object ||
        !ObjectRuntime::ClassDescendsFrom(p->type, SceneComponent::StaticClass()) ||
        p->phase == ComponentPhase::Ending || p->phase == ComponentPhase::Retiring)
        return fail(C::InvalidArgument);
    auto ancestor = parent;
    for (unsigned depth = 0; ancestor.IsValid(); ++depth) {
        if (ancestor == ref || depth >= 64)
            return fail(C::InvalidArgument);
        auto* a = LocateComponent(ancestor);
        if (!a || !a->object)
            return fail(C::InvalidArgument);
        ancestor = static_cast<SceneComponent&>(*a->object).parent_;
    }
    auto& mutation =
        components_.mutations_[static_cast<std::uint32_t>(c - components_.records_.get())];
    if (mutation.retained && mutation.state == ComponentOperationState::Queued)
        return fail(C::InvalidTransition);
    if (!nextOperation_ || nextOperation_ >= limits_.maxOperationSequence ||
        boundary_ >= limits_.maxBoundarySequence)
        return fail(C::CapacityExceeded);
    if (!ReserveComponentCommand(static_cast<std::uint32_t>(c - components_.records_.get())))
        return fail(C::CapacityExceeded);
    // No mutation to the previous terminal witness until all admission succeeds.
    mutation = {};
    mutation.parent = parent.Object();
    mutation.sequence = nextOperation_++;
    mutation.rule = rule;
    mutation.retained = true;
    mutation.state = ComponentOperationState::Queued;
    return {
        Core::RuntimeResult::Success(), {ref, mutation.sequence}, PlayRequestDisposition::Accepted};
}
Core::RuntimeResult PlayWorldState::QueryComponentOperation(const AccessKey& key,
                                                            PlayObjectRef owner,
                                                            ComponentOperationToken token,
                                                            ComponentOperationStatus& out) const {
    using C = Core::RuntimeResultCode;
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(C::ThreadViolation);
    auto code = arena_.CheckCode(key, Operation::Diagnostic);
    if (code != C::Success)
        return PlayAccessArena::Result(code);
    if (!token.IsValid() || token.component.Owner() != owner)
        return PlayAccessArena::Result(C::InvalidArgument);
    auto* c = LocateComponent(token.component);
    if (!c)
        return PlayAccessArena::Result(C::NotFound);
    const auto& mutation =
        components_.mutations_[static_cast<std::uint32_t>(c - components_.records_.get())];
    if (!mutation.retained || mutation.sequence != token.sequence)
        return PlayAccessArena::Result(C::NotFound);
    out = {token, mutation.state, mutation.code};
    return Core::RuntimeResult::Success();
}
void PlayWorldState::ApplySceneMutation(std::uint32_t index) {
    auto& c = components_.records_[index];
    auto& m = components_.mutations_[index];
    if (!m.retained || m.state != ComponentOperationState::Queued)
        return;
    auto result = PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Scene.Apply");
    const auto ref = ComponentReference(index);
    auto parent = ref;
    parent.object_ = m.parent;
    parent.hint_ = UINT32_MAX;
    auto* p = LocateComponent(parent);
    const auto& owner = records_[c.owner];
    if (c.object && p && p->object && c.entity.IsValid() && p->entity.IsValid() &&
        c.phase != ComponentPhase::Ending && c.phase != ComponentPhase::Retiring &&
        p->phase != ComponentPhase::Ending && p->phase != ComponentPhase::Retiring &&
        owner.phase != RecordPhase::Ending && owner.phase != RecordPhase::Retiring &&
        native_->IsLevelOpen(owner.level) && objects_->Resolve(c.id) == c.object &&
        objects_->Resolve(p->id) == p->object && !(c.flags & ComponentRoot) &&
        ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass()) &&
        ObjectRuntime::ClassDescendsFrom(p->type, SceneComponent::StaticClass())) {
        result = native_->TryReparent(c.entity, p->entity,
                                      m.rule == SceneAttachmentRule::KeepLocal
                                          ? World::ReparentRule::KeepLocal
                                          : World::ReparentRule::KeepWorld);
        if (result) {
            auto& scene = static_cast<SceneComponent&>(*c.object);
            scene.parent_ = parent;
            (void)native_->GetLocalTransform(c.entity, scene.local_);
        }
    }
    m.code = result.Code();
    m.state = result ? ComponentOperationState::Succeeded
              : result.Code() == Core::RuntimeResultCode::Cancelled
                  ? ComponentOperationState::Cancelled
                  : ComponentOperationState::Failed;
    if (!result && m.state == ComponentOperationState::Failed)
        RememberComponent(ref, ComponentFailureStage::Attachment, result);
}
PlayComponentState::PlayComponentState(const PlayLimits& limits)
    : records_(limits.maxComponents ? new ComponentRecord[limits.maxComponents] : nullptr),
      mutations_(limits.maxComponents ? new SceneMutationRecord[limits.maxComponents] : nullptr),
      order_(limits.maxComponents ? new std::uint32_t[limits.maxComponents] : nullptr),
      owners_(limits.maxObjects ? new ComponentOwnerLinks[limits.maxObjects] : nullptr),
      capacity_(limits.maxComponents), ownerCapacity_(limits.maxObjects) {
}
void PlayComponentState::Account(MetadataLayout& layout, const PlayLimits& limits) noexcept {
    layout.Array<ComponentRecord>(limits.maxComponents);
    layout.Array<SceneMutationRecord>(limits.maxComponents);
    layout.Array<std::uint32_t>(limits.maxComponents);
    layout.Array<ComponentOwnerLinks>(limits.maxObjects);
}

PlayComponentRef PlayWorldState::ComponentReference(std::uint32_t i) const noexcept {
    PlayComponentRef ref;
    auto* c = components_.At(i);
    if (!c || !(c->flags & ComponentOccupied) || c->owner >= limits_.maxObjects)
        return ref;
    const auto& o = records_[c->owner];
    if (!o.occupied || o.id.generation != c->ownerGeneration)
        return ref;
    ref.object_ = c->id;
    ref.owner_ = Reference(o);
    ref.hint_ = i;
    return ref;
}
ComponentRecord* PlayWorldState::LocateComponent(PlayComponentRef ref) const noexcept {
    if (!ref.IsValid() || !SameScope(ref.Owner()) || ref.Object().domain != key_.domain)
        return nullptr;
    auto matches = [&](const ComponentRecord* c) {
        if (!c || !(c->flags & ComponentOccupied) || c->id != ref.Object() ||
            c->owner >= limits_.maxObjects)
            return false;
        const auto& o = records_[c->owner];
        const auto owner = ref.Owner();
        return o.occupied && o.id == owner.Object() && o.id.generation == c->ownerGeneration &&
               Reference(o) == owner && o.level.index == owner.levelIndex_ &&
               o.level.generation == owner.levelGeneration_;
    };
    if (matches(components_.At(ref.hint_)))
        return const_cast<ComponentRecord*>(components_.At(ref.hint_));
    for (std::uint32_t i = 0; i < components_.orderCount_; ++i) {
        auto* c = components_.At(components_.order_[i]);
        if (matches(c))
            return const_cast<ComponentRecord*>(c);
    }
    return nullptr;
}
PlayComponentRef PlayWorldState::RootComponent(PlayObjectRef owner) const noexcept {
    if (!arena_.OnOwnerThread())
        return {};
    auto* o = SameScope(owner) ? Locate(owner) : nullptr;
    if (!o || Reference(*o) != owner)
        return {};
    const auto* links = components_.Owner(static_cast<std::uint32_t>(o - records_.get()));
    if (!links)
        return {};
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner)
        if (components_.records_[i].flags & ComponentRoot)
            return ComponentReference(i);
    return {};
}
PlayComponentRef PlayWorldState::RootComponentFor(const PlayObject& o) const noexcept {
    if (!arena_.OnOwnerThread() || o.record_ >= limits_.maxObjects)
        return {};
    const auto& r = records_[o.record_];
    if (!r.occupied || r.object != &o || r.id != o.Id())
        return {};
    return RootComponent(Reference(r));
}
AccessKey PlayWorldState::OwnerComponentKey(const PlayObject& o) const noexcept {
    if (!arena_.OnOwnerThread() || o.record_ >= limits_.maxObjects)
        return {};
    const auto& r = records_[o.record_];
    if (!r.occupied || r.object != &o || r.id != o.Id())
        return {};
    return ObjectKey(o);
}
AccessKey PlayWorldState::ComponentKeyFor(const PlayComponent& c) const noexcept {
    if (!arena_.OnOwnerThread())
        return {};
    auto* r = components_.At(c.record_);
    if (!r || !(r->flags & ComponentOccupied) || r->object != &c || r->id != c.Id() ||
        r->owner >= limits_.maxObjects)
        return {};
    const auto& owner = records_[r->owner];
    if (!owner.occupied || !owner.object || owner.id.generation != r->ownerGeneration ||
        Reference(owner) != c.owner_)
        return {};
    auto key = ObjectKey(*owner.object);
    key.epoch = arena_.CurrentEpoch(key);
    // The receiver and current outer issuer are separate validation inputs.
    // A nested B facade must retain B even when the outer callback belongs to A.
    key.issuer.kind = IssuerKind::Component;
    key.issuer.owner = c.owner_.Object();
    key.issuer.component = c.Id();
    key.issuer.ownerHint = r->owner;
    key.issuer.componentHint = c.record_;
    return key;
}
PlayComponentInspectResult
PlayWorldState::InspectComponent(PlayObjectRef owner, PlayComponentRef ref,
                                 const ObjectRuntime::ClassInfo* type) const {
    using C = Core::RuntimeResultCode;
    auto fail = [](C c) {
        return PlayComponentInspectResult{PlayAccessArena::Result(c, "Play.Component.Find")};
    };
    if (!arena_.OnOwnerThread())
        return fail(C::ThreadViolation);
    auto* o = SameScope(owner) ? Locate(owner) : nullptr;
    if (!o || !native_ || !native_->IsLevelAlive(o->level))
        return fail(C::Cancelled);
    if (!ref.IsValid() || ref.Owner() != owner || !SameScope(ref.Owner()) ||
        ref.Owner().levelIndex_ != o->level.index ||
        ref.Owner().levelGeneration_ != o->level.generation)
        return fail(C::InvalidArgument);
    auto* c = LocateComponent(ref);
    if (!c) {
        // A live native identity belonging to another owner is malformed for
        // this facade. Only an absent exact identity has Expired semantics.
        for (std::uint32_t i = 0; i < components_.orderCount_; ++i)
            if (components_.records_[components_.order_[i]].id == ref.Object())
                return fail(C::InvalidArgument);
        return {Core::RuntimeResult::Success(), ref, PlayReferenceState::Expired};
    }
    if (type && !ObjectRuntime::ClassDescendsFrom(c->type, *type))
        return fail(C::InvalidArgument);
    auto state = PublicComponentPhase(c->phase);
    if (state == PlayReferenceState::Ready) {
        const auto* slot = const_cast<PlayAccessArena&>(arena_).OwnedSlot(key_);
        const auto origin = arena_.Origin();
        const auto stage =
            slot ? (slot->stage == Stage::Visitor ? slot->baseStage : slot->stage) : Stage::Idle;
        const bool started = (c->flags & ComponentStarted) != 0;
        const bool published = ready_ && o->phase == RecordPhase::Ready &&
                               (!streaming_ || native_->IsLevelPublished(o->level));
        const bool localStart = slot && slot->active && stage == Stage::Start && started &&
                                origin.issuer.owner == owner.Object() &&
                                (origin.issuer.kind == IssuerKind::Owner ||
                                 origin.issuer.kind == IssuerKind::Component) &&
                                origin.key.domain == key_.domain &&
                                origin.key.world == key_.world &&
                                origin.key.worldGeneration == key_.worldGeneration;
        if (!published && !localStart)
            state = PlayReferenceState::Pending;
    }
    return {Core::RuntimeResult::Success(),
            ComponentReference(static_cast<std::uint32_t>(c - components_.records_.get())), state};
}
Core::RuntimeResult PlayWorldState::ReferenceByKey(PlayObjectRef owner, std::string_view key,
                                                   PlayComponentRef& out) const {
    auto* o = SameScope(owner) ? Locate(owner) : nullptr;
    if (!o)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto* links = components_.Owner(static_cast<std::uint32_t>(o - records_.get()));
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner) {
        const auto& c = components_.records_[i];
        if (c.key.View() == key) {
            out = ComponentReference(i);
            return Core::RuntimeResult::Success();
        }
    }
    return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Component.Key");
}
PlayComponentInspectResult PlayWorldState::FindComponent(PlayObjectRef owner, PlayComponentRef ref,
                                                         std::string_view key, bool byKey,
                                                         const ObjectRuntime::ClassInfo& type,
                                                         PlayComponentBorrowAccess& access) {
    if (byKey) {
        auto r = ReferenceByKey(owner, key, ref);
        if (!r)
            return {r};
    }
    auto result = InspectComponent(owner, ref, &type);
    if (!result || result.state != PlayReferenceState::Ready)
        return result;
    auto* o = Locate(owner);
    access.key_ = arena_.Capture(ObjectKey(*o->object));
    access.key_.epoch = arena_.CurrentEpoch(access.key_);
    access.component_ = result.component;
    access.requested_ = &type;
    return result;
}
PlayComponentListResult PlayWorldState::ListComponents(PlayObjectRef owner,
                                                       const ObjectRuntime::ClassInfo& type,
                                                       PlayComponentRef* out,
                                                       std::size_t capacity) const {
    using C = Core::RuntimeResultCode;
    if (!out && capacity)
        return {PlayAccessArena::Result(C::InvalidArgument)};
    auto* o = SameScope(owner) ? Locate(owner) : nullptr;
    if (!o)
        return {PlayAccessArena::Result(C::Cancelled)};
    auto* links = components_.Owner(static_cast<std::uint32_t>(o - records_.get()));
    std::size_t count = 0;
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner)
        if (ObjectRuntime::ClassDescendsFrom(components_.records_[i].type, type))
            ++count;
    if (capacity < count)
        return {PlayAccessArena::Result(C::CapacityExceeded, "Play.Component.List"), count, 0};
    std::size_t written = 0;
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner)
        if (ObjectRuntime::ClassDescendsFrom(components_.records_[i].type, type))
            out[written++] = ComponentReference(i);
    return {Core::RuntimeResult::Success(), count, written};
}
Core::RuntimeResult
PlayWorldState::VisitComponent(PlayComponentRef ref, const ObjectRuntime::ClassInfo& type,
                               Core::RuntimeResult (*visitor)(ObjectRuntime::Object&, void*),
                               void* data) {
    auto inspected = InspectComponent(ref.Owner(), ref, &type);
    if (!inspected)
        return inspected.result;
    if (inspected.state != PlayReferenceState::Ready)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Component.Borrow");
    auto* c = LocateComponent(ref);
    if (!c || !c->object || objects_->Resolve(c->id) != c->object)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    IssuerIdentity identity;
    identity.kind = IssuerKind::Component;
    identity.owner = ref.Owner().Object();
    identity.component = ref.Object();
    identity.ownerHint = c->owner;
    CallbackIssuer issuer(arena_, identity);
    StageOverride visit(arena_, key_, Stage::Visitor);
    return visitor(*c->object, data);
}
Core::RuntimeResult PlayWorldState::InitialPlacement(PlayObjectRef owner, PlayComponentRef ref,
                                                     const ScenePlacementDesc& p) {
    using C = Core::RuntimeResultCode;
    auto* c = LocateComponent(ref);
    if (!c || ref.Owner() != owner || c->phase != ComponentPhase::Pending ||
        (c->flags & ComponentRoot) ||
        !ObjectRuntime::ClassDescendsFrom(c->type, SceneComponent::StaticClass()) ||
        !PlayAdmission::ValidPlacement(p.local))
        return PlayAccessArena::Result(C::InvalidArgument, "Play.Compose.Placement");
    const auto parent = p.parent.IsValid() ? p.parent : RootComponent(owner);
    auto* target = LocateComponent(parent);
    if (!target || parent.Owner() != owner ||
        !ObjectRuntime::ClassDescendsFrom(target->type, SceneComponent::StaticClass()) ||
        target->phase != ComponentPhase::Pending)
        return PlayAccessArena::Result(C::InvalidArgument, "Play.Compose.Parent");
    auto& scene = static_cast<SceneComponent&>(*c->object);
    scene.parent_ = parent;
    scene.local_ = p.local;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::Compose(Record& owner) {
    if (owner.composed)
        return Core::RuntimeResult::Success();
    Invocation call(arena_, key_, Stage::Compose);
    if (!call.Result())
        return call.Result();
    CallbackIssuer issuer(arena_, owner.id);
    ComponentBuilder builder;
    builder.key_ = arena_.Capture(streaming_ ? levelKeys_[owner.level.index] : key_);
    builder.key_.epoch = arena_.CurrentEpoch(key_);
    builder.owner_ = Reference(owner);
    owner.composed = true;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    if (owner.modelBatchId != 0) {
        if (!adapter_ || !adapter_->content_) {
            ReleaseRecordModelReservation(owner);
            return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,
                                           "Play.Compose.Model");
        }
        if (owner.modelNodeCount >= 64) {
            ReleaseRecordModelReservation(owner);
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Compose.Model");
        }
        std::array<PlayComponentRef, 64> nodeRefs{};
        inModelComposition_ = true;
        for (std::uint32_t m = 0; m < owner.modelNodeCount; ++m) {
            ModelNodeKey nodeKey{};
            std::int32_t parentIdx = -1;
            Math::Transform localTx = Math::Transform::Identity();
            bool isMesh = false, visible = true;
            PlayMeshSectionsSettings meshSettings{};
            result = adapter_->content_->ComposePreparedModelNode(
                owner.modelBatchId, m, nodeKey, parentIdx, localTx, isMesh, visible, meshSettings);
            if (!result)
                break;
            if (parentIdx >= static_cast<std::int32_t>(m)) {
                result = PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                                 "Play.Compose.Model");
                break;
            }
            const std::size_t nodeBytes =
                isMesh ? sizeof(StaticMeshComponent) : sizeof(SceneComponent);
            const std::size_t creditBytes = std::min(owner.reservedModelBytes, nodeBytes);
            if (owner.reservedModelComponents == 0 || reservedModelComponents_ == 0) {
                result = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                 "Play.Compose.Model");
                break;
            }
            --owner.reservedModelComponents;
            --reservedModelComponents_;
            owner.reservedModelBytes -= creditBytes;
            reservedModelBytes_ -= std::min(reservedModelBytes_, creditBytes);

            ComponentSpawnDesc desc{};
            desc.key = nodeKey.View();
            desc.updateEnabled = false;
            PlayComponentCreateResult made{};
            if (isMesh) {
                struct MeshArgs {
                    const PlayMeshSectionsSettings* settings;
                    bool visible;
                } args{&meshSettings, visible};
                made = ConstructComponent(
                    builder, Reference(owner), StaticMeshComponent::StaticClass(), desc,
                    +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void* cfg) {
                        const auto* a = static_cast<const MeshArgs*>(cfg);
                        return b.AddComponent<StaticMeshComponent>(d, *a->settings, a->visible);
                    },
                    &args);
            } else {
                made = ConstructComponent(
                    builder, Reference(owner), SceneComponent::StaticClass(), desc,
                    +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void*) {
                        return b.AddComponent<SceneComponent>(d);
                    },
                    nullptr);
            }
            if (!made) {
                result = made.result;
                break;
            }
            nodeRefs[m] = made.component;
            ScenePlacementDesc placement{};
            placement.local = localTx;
            placement.parent =
                parentIdx < 0 ? builder.Root() : nodeRefs[static_cast<std::uint32_t>(parentIdx)];
            result = builder.SetScenePlacement(made.component, placement);
            if (!result)
                break;
        }
        inModelComposition_ = false;
        ReleaseRecordModelReservation(owner);
        if (result) {
            auto fr = adapter_->content_->FinishPreparedModelBatch(owner.modelBatchId);
            owner.modelBatchId = 0;
            if (!fr)
                result = fr;
        }
        if (!result)
            return result;
    }
    try {
        if (adapter_ && adapter_->content_)
            result = adapter_->content_->ComposeObject(LevelView(owner.level), Reference(owner),
                                                       builder);
        if (result)
            result = owner.object->OnCompose(builder);
    } catch (...) {
        result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Play.Compose",
                                              "Compose callback threw.");
    }
    if (!result)
        return result;
    auto* links = components_.Owner(static_cast<std::uint32_t>(&owner - records_.get()));
    auto root = RootComponent(Reference(owner));
    auto* r = LocateComponent(root);
    if (!r)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Compose.Root");
    r->entity = owner.entity;
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner) {
        auto& c = components_.records_[i];
        if (!ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass()))
            continue;
        auto current = ComponentReference(i);
        std::uint32_t depth = 0;
        while (current != root) {
            auto* n = LocateComponent(current);
            if (!n || !ObjectRuntime::ClassDescendsFrom(n->type, SceneComponent::StaticClass()) ||
                ++depth >= links->count)
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                               "Play.Compose.Graph");
            current = static_cast<SceneComponent&>(*n->object).parent_;
        }
    }
    return Core::RuntimeResult::Success();
}
PlayComponentCreateResult PlayWorldState::ConstructComponent(
    ComponentBuilder& builder, PlayObjectRef owner, const ObjectRuntime::ClassInfo& type,
    const ComponentSpawnDesc& desc,
    PlayComponentCreateResult (*construct)(ComponentBuilder&, const ComponentSpawnDesc&,
                                           const void*),
    const void* config) {
    auto fail = []() {
        return PlayComponentCreateResult{
            PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Compose.Codec")};
    };
    PlayComponentRef existing;
    if (!construct || ReferenceByKey(owner, desc.key, existing))
        return fail();
    const auto count = components_.orderCount_;
    const auto sequence = nextSequence_;
    auto created = construct(builder, desc, config);
    if (!created)
        return created;
    auto* c = LocateComponent(created.component);
    if (components_.orderCount_ != count + 1 || !c || created.component.Owner() != owner ||
        c->type != &type || c->key.View() != desc.key || c->phase != ComponentPhase::Pending ||
        (c->flags & ComponentRoot) || c->sequence != sequence)
        return fail();
    return created;
}
// Native detach follows managed Release. Unprepared members need no Release;
// an entered lifecycle must never be certified without its Release attempt.
Core::RuntimeResult PlayWorldState::DetachComponents(Record& owner) {
    std::array<std::uint32_t, 64> order{};
    const auto count = PlayComponentDispatcher::Ordered(*this, owner, order);
    for (auto j = count; j > 0; --j) {
        auto& c = components_.records_[order[j - 1]];
        if (c.phase != ComponentPhase::Ending)
            continue;
        if ((c.flags & ComponentStarted) && !(c.flags & ComponentStopAttempted))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Component.Unstopped");
        if ((c.flags & ComponentPrepareEntered) && !(c.flags & ComponentReleaseAttempted))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Component.Unreleased");
        try {
            if (!(c.flags & ComponentRoot) && c.entity.IsValid() && native_->IsAlive(c.entity)) {
                if (!native_->DestroyEntity(c.entity))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Component.Detach.Entity");
            }
        } catch (...) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Component.Detach.Entity");
        }
        ReleaseMeshSelection(c);
        c.entity = {};
        if (c.object) {
            c.object->nativeReleaseReady_ = true;
            c.object->ending_ = c.reason;
        }
        if (!objects_->Destroy(c.id))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Component.Detach");
        c.flags |= ComponentNativeReleaseReady;
        c.phase = ComponentPhase::Retiring;
        c.object->world_ = nullptr;
        c.object = nullptr;
    }
    return Core::RuntimeResult::Success();
}
void PlayWorldState::ReapComponents() noexcept {
    std::uint32_t kept = 0;
    for (std::uint32_t i = 0; i < components_.orderCount_; ++i) {
        const auto index = components_.order_[i];
        auto& c = components_.records_[index];
        if (c.phase == ComponentPhase::Retiring && (c.flags & ComponentNativeReleaseReady) &&
            !objects_->Resolve(c.id) && c.owner < limits_.maxObjects &&
            records_[c.owner].occupied && records_[c.owner].id.generation == c.ownerGeneration) {
            auto* links = components_.Owner(c.owner);
            std::uint32_t previous = UINT32_MAX;
            auto member = links->first;
            for (; member != UINT32_MAX && member != index;
                 member = components_.records_[member].nextOwner)
                previous = member;
            if (member != index) {
                components_.order_[kept++] = index;
                continue;
            }
            if (previous == UINT32_MAX)
                links->first = c.nextOwner;
            else
                components_.records_[previous].nextOwner = c.nextOwner;
            if (links->last == index)
                links->last = previous;
            --links->count;
            // A queued record index must not reach a replacement occupancy.
            std::uint32_t commands = 0;
            for (std::uint32_t k = 0; k < commandCount_; ++k)
                if (commands_[k].kind != WorkKind::Component || commands_[k].record != index)
                    commands_[commands++] = commands_[k];
            commandCount_ = commands;
            nativeBytes_ -= c.bytes;
            components_.mutations_[index] = {};
            c = {};
        } else
            components_.order_[kept++] = index;
    }
    components_.orderCount_ = kept;
}
Core::RuntimeResult PlayWorldState::CloseComponents(ObjectRuntime::ObjectCloseAccess access) {
    for (std::uint32_t i = components_.orderCount_; i > 0; --i) {
        const auto& c = components_.records_[components_.order_[i - 1]];
        if (c.phase != ComponentPhase::Retiring)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Component.Close");
        if (objects_->Resolve(c.id) && !access.DestroyImmediate(c.id))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Component.Close");
    }
    ReapComponents();
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SetComponentUpdate(PlayComponent& component, bool enabled) {
    auto key = ComponentKeyFor(component);
    auto code = arena_.CheckCode(key, Operation::Mutate);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    auto* c = components_.At(component.record_);
    if (!c || c->object != &component || c->phase == ComponentPhase::Ending ||
        c->phase == ComponentPhase::Retiring)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    if (!ReserveComponentCommand(component.record_))
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded);
    if (enabled)
        c->flags |= ComponentDesiredUpdate;
    else
        c->flags &= static_cast<std::uint16_t>(~ComponentDesiredUpdate);
    return Core::RuntimeResult::Success();
}
bool PlayComponentState::KeyReserved(std::uint32_t owner, std::uint32_t generation,
                                     const ComponentKey& key) const noexcept {
    // Ending and Retiring deliberately retain their reservation. Only certified
    // reaping may clear ComponentOccupied; never infer reaping from phase alone.
    for (std::uint32_t i = 0; i < capacity_; ++i) {
        const auto& r = records_[i];
        if ((r.flags & ComponentOccupied) && r.owner == owner && r.ownerGeneration == generation &&
            r.key == key)
            return true;
    }
    return false;
}
bool TakeSequence(std::uint64_t& next, std::uint64_t ceiling, std::uint64_t& out) noexcept {
    if (!next || next >= ceiling)
        return false;
    out = next++;
    return true;
}
bool AdvanceBoundary(std::uint64_t& boundary, std::uint64_t ceiling) noexcept {
    if (boundary >= ceiling)
        return false;
    ++boundary;
    return true;
}
bool TerminalInvocationReserve(std::uint64_t objects, std::uint64_t components,
                               std::uint64_t levels, std::uint64_t& out) noexcept {
    constexpr auto max = UINT64_MAX;
    if (components > max - objects)
        return false;
    const auto total = objects + components;
    if (total > (max - 8) / 2)
        return false;
    const auto base = 2 * total + 8;
    if (levels > (max - base) / 3)
        return false;
    out = base + 3 * levels;
    return true;
}
}
