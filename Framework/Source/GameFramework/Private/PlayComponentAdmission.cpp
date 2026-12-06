#include "PlayWorldState.h"
#include "PlayInternalAccess.h"
#include "PlayAdmission.h"
#include "SceneComponent.h"
#include "PlayComponentDispatcher.h"
namespace JetEngine::GameFramework::Detail {
namespace {
struct Binding {
    PlayWorldState* world;
    std::uint32_t index;
};
bool BindNativeComponent(ObjectRuntime::Object& o, ObjectRuntime::ObjectId id, void* p) noexcept {
    auto& b = *static_cast<Binding*>(p);
    return b.world->BindComponent(o, id, b.index);
}
}
PlayComponentCreateResult PlayWorldState::CreateComponent(PlayObjectRef owner,
                                                          const ObjectRuntime::ClassInfo& type,
                                                          std::size_t bytes,
                                                          const ComponentSpawnDesc& desc,
                                                          Factory factory, void* data, bool root) {
    using C = Core::RuntimeResultCode;
    auto fail = [](C c) {
        return PlayComponentCreateResult{PlayAccessArena::Result(c, "Play.Component.Add")};
    };
    if (!arena_.OnOwnerThread())
        return fail(C::ThreadViolation);
    auto* actor = SameScope(owner) ? Locate(owner) : nullptr;
    if (!actor || Reference(*actor) != owner || !native_->IsLevelOpen(actor->level) ||
        actor->phase == RecordPhase::Ending || actor->phase == RecordPhase::Retiring)
        return fail(C::Cancelled);
    const auto index = static_cast<std::uint32_t>(actor - records_.get());
    auto* links = components_.Owner(index);
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot || !slot->active)
        return fail(C::InvalidTransition);
    const auto stage = slot->stage == Stage::Visitor ? slot->baseStage : slot->stage;
    if (!root && stage != Stage::Compose) {
        auto code = arena_.CheckCode(OwnerComponentKey(*actor->object), Operation::Create);
        if (code != C::Success)
            return fail(code);
    }
    if (stage == Stage::Compose && arena_.Origin().issuer.owner != actor->id)
        return fail(C::InvalidTransition);
    ComponentKey key;
    if (root)
        key = ComponentKey::Root();
    else if (!ComponentKey::TryCopy(desc.key, key))
        return fail(C::InvalidArgument);
    if (!factory || bytes != type.size ||
        !ObjectRuntime::ClassDescendsFrom(&type, PlayComponent::StaticClass()) ||
        &type == &PlayComponent::StaticClass())
        return fail(C::InvalidArgument);
    bool registered = false;
    for (std::uint32_t i = 0; i < typeCount_; ++i)
        if (types_[i] == &type)
            registered = true;
    for (std::uint32_t i = 0; !registered && i < builtInTypeCount_; ++i)
        if (builtInTypes_[i] == &type)
            registered = true;
    if (!registered)
        return fail(C::NotFound);
    const bool scene = ObjectRuntime::ClassDescendsFrom(&type, SceneComponent::StaticClass());
    if (desc.scene && (!scene || root || !PlayAdmission::ValidPlacement(desc.scene->local)))
        return fail(C::InvalidArgument);
    auto parent = desc.scene ? desc.scene->parent : PlayComponentRef{};
    if (scene && !root && !parent.IsValid())
        parent = RootComponent(owner);
    if (scene && !root) {
        auto* p = LocateComponent(parent);
        if (!p || parent.Owner() != owner ||
            !ObjectRuntime::ClassDescendsFrom(p->type, SceneComponent::StaticClass()) ||
            p->phase == ComponentPhase::Ending || p->phase == ComponentPhase::Retiring)
            return fail(C::InvalidArgument);
    }
    if (components_.KeyReserved(index, actor->id.generation, key))
        return fail(C::InvalidArgument);
    const std::uint32_t ownerReserved = inModelComposition_ ? 0u : actor->reservedModelComponents;
    const std::uint32_t globalReservedComps = reservedModelComponents_;
    if (!links || ownerReserved >= limits_.maxComponentsPerOwner ||
        links->count >= limits_.maxComponentsPerOwner - ownerReserved ||
        globalReservedComps >= limits_.maxComponents ||
        components_.orderCount_ >= limits_.maxComponents - globalReservedComps ||
        bytes > limits_.maxObjectBytes || bytes > limits_.nativeObjectBytes ||
        reservedModelBytes_ > limits_.nativeObjectBytes - bytes ||
        nativeBytes_ > limits_.nativeObjectBytes - bytes - reservedModelBytes_ ||
        nextSequence_ >= limits_.maxCreationSequence || boundary_ >= limits_.maxBoundarySequence)
        return fail(C::CapacityExceeded);
    const bool deferred = !root && stage != Stage::Compose;
    if (deferred && commandCount_ >= limits_.maxCommands)
        return fail(C::CapacityExceeded);
    const std::uint64_t delay = candidate_.IsValid() ? 2 : 1;
    if (deferred && delay > limits_.maxBoundarySequence - boundary_)
        return fail(C::CapacityExceeded);
    std::uint32_t ci = 0;
    while (ci < limits_.maxComponents && (components_.records_[ci].flags & ComponentOccupied))
        ++ci;
    if (ci == limits_.maxComponents)
        return fail(C::CapacityExceeded);
    auto& c = components_.records_[ci];
    c = {};
    c.flags = ComponentOccupied | (root ? ComponentRoot : 0) |
              (desc.updateEnabled ? (ComponentUpdate | ComponentDesiredUpdate) : 0);
    c.owner = index;
    c.ownerGeneration = actor->id.generation;
    c.type = &type;
    c.domainSlot = ResolveDomainSlot(type);
    c.bytes = static_cast<std::uint32_t>(bytes);
    c.key = key;
    c.sequence = nextSequence_++;
    c.due = deferred ? boundary_ + delay : actor->due;
    nativeBytes_ += bytes;
    const auto commandsBefore = commandCount_;
    if (deferred) {
        c.flags |= ComponentPendingPreparation;
        if (!ReserveComponentCommand(ci)) {
            nativeBytes_ -= bytes;
            c = {};
            return fail(C::CapacityExceeded);
        }
    }
    ObjectRuntime::ObjectId id;
    Binding b{this, ci};
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    {
        StageOverride construction(arena_, key_, Stage::NativeConstruction);
        result = objects_->CreateInitialized(factory, data, &BindNativeComponent, &b, id);
    }
    if (!result) {
        commandCount_ = commandsBefore;
        nativeBytes_ -= bytes;
        c = {};
        return {result};
    }
    c.id = id;
    if (scene) {
        auto& s = static_cast<SceneComponent&>(*c.object);
        s.root_ = root;
        s.parent_ = parent;
        s.local_ = desc.scene ? desc.scene->local : Math::Transform::Identity();
    }
    if (links->last != UINT32_MAX)
        components_.records_[links->last].nextOwner = ci;
    else
        links->first = ci;
    links->last = ci;
    ++links->count;
    components_.order_[components_.orderCount_++] = ci;
    return {Core::RuntimeResult::Success(), ComponentReference(ci)};
}
bool PlayWorldState::BindComponent(ObjectRuntime::Object& o, ObjectRuntime::ObjectId id,
                                   std::uint32_t ci) noexcept {
    if (!arena_.OnOwnerThread())
        return false;
    auto* slot = arena_.OwnedSlot(key_);
    auto* c = components_.At(ci);
    if (!slot || slot->stage != Stage::NativeConstruction || id.domain != key_.domain || !c ||
        !(c->flags & ComponentOccupied) || c->object || c->type != &o.GetClass() ||
        c->bytes != o.GetClass().size || o.Id().IsValid() || c->owner >= limits_.maxObjects)
        return false;
    auto& actor = records_[c->owner];
    if (!actor.occupied || actor.id.generation != c->ownerGeneration || !actor.object ||
        objects_->Resolve(actor.id) != actor.object)
        return false;
    StageOverride binding(arena_, key_, Stage::NativeBinding);
    auto& component = static_cast<PlayComponent&>(o);
    c->object = &component;
    c->id = id;
    PlayInternalAccess::World(component) = this;
    PlayInternalAccess::RecordIndex(component) = ci;
    PlayInternalAccess::Owner(component) = Reference(actor);
    PlayInternalAccess::Candidate(component) = id;
    return true;
}
bool PlayWorldState::ComponentAdmissionAllowed(const PlayComponent& o,
                                               ObjectRuntime::ObjectId id) const noexcept {
    if (!arena_.OnOwnerThread())
        return false;
    auto* slot = arena_.OwnedSlot(key_);
    auto* c = components_.At(PlayInternalAccess::RecordIndex(o));
    if (!slot ||
        (slot->stage != Stage::NativeConstruction && slot->stage != Stage::NativeBinding) || !c ||
        !(c->flags & ComponentOccupied) || c->object != &o || c->id != id || PlayInternalAccess::Candidate(o) != id ||
        o.Id().IsValid() || c->type != &o.GetClass() || c->owner >= limits_.maxObjects)
        return false;
    const auto& actor = records_[c->owner];
    return actor.occupied && actor.id.generation == c->ownerGeneration &&
           Reference(actor) == PlayInternalAccess::Owner(o) && objects_->Resolve(actor.id) == actor.object;
}
PlayRequestResult PlayWorldState::RemoveComponent(const AccessKey& key, PlayObjectRef owner,
                                                  PlayComponentRef ref,
                                                  ComponentRemovalPolicy policy) {
    using C = Core::RuntimeResultCode;
    auto fail = [](C code) {
        return PlayRequestResult{PlayAccessArena::Result(code, "Play.Component.Remove")};
    };
    if (!arena_.OnOwnerThread())
        return fail(C::ThreadViolation);
    auto code = arena_.CheckCode(key, Operation::Destroy);
    if (code != C::Success)
        return fail(code);
    if (!ref.IsValid() || ref.Owner() != owner || !SameScope(owner) ||
        (policy != ComponentRemovalPolicy::RejectChildren &&
         policy != ComponentRemovalPolicy::Cascade))
        return fail(C::InvalidArgument);
    auto* target = LocateComponent(ref);
    if (!target)
        return fail(C::NotFound);
    if (target->flags & ComponentRoot)
        return fail(C::InvalidArgument);
    if (target->phase == ComponentPhase::Ending || target->phase == ComponentPhase::Retiring)
        return {Core::RuntimeResult::Success(), PlayRequestDisposition::AlreadyEnding};
    std::array<std::uint32_t, 64> selected{};
    std::size_t count = 0;
    std::uint32_t needed = 0;
    const bool scene =
        ObjectRuntime::ClassDescendsFrom(target->type, SceneComponent::StaticClass());
    const auto* links = components_.Owner(target->owner);
    for (auto i = links->first; i != UINT32_MAX; i = components_.records_[i].nextOwner) {
        auto& c = components_.records_[i];
        bool included = &c == target;
        if (scene && !included && c.object &&
            ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass())) {
            auto* parent = LocateComponent(static_cast<SceneComponent&>(*c.object).parent_);
            for (unsigned depth = 0; parent && depth < 64; ++depth) {
                if (parent == target) {
                    included = true;
                    break;
                }
                if (!parent->object || (parent->flags & ComponentRoot))
                    break;
                parent = LocateComponent(static_cast<SceneComponent&>(*parent->object).parent_);
            }
        }
        if (!included)
            continue;
        if (&c != target && policy == ComponentRemovalPolicy::RejectChildren)
            return fail(C::InvalidTransition);
        if (c.phase == ComponentPhase::Ending || c.phase == ComponentPhase::Retiring)
            continue;
        selected[count++] = i;
        if (!(c.flags & ComponentCommandQueued))
            ++needed;
    }
    // No callbacks or allocations between preflight and commit. A subtree is
    // either wholly reserved in the shared queue or left entirely unchanged.
    if (needed > limits_.maxCommands - commandCount_)
        return fail(C::CapacityExceeded);
    for (std::size_t i = 0; i < count; ++i)
        (void)ReserveComponentCommand(selected[i]);
    for (std::size_t i = 0; i < count; ++i) {
        auto& c = components_.records_[selected[i]];
        PlayComponentDispatcher::End(*this, c, PlayEndReason::Removed);
    }
    return {Core::RuntimeResult::Success(), PlayRequestDisposition::Accepted};
}
}
namespace JetEngine::GameFramework {
PlayRequestResult PlayObject::RequestRemoveComponent(PlayComponentRef ref,
                                                     ComponentRemovalPolicy policy) {
    if (owner_ && !owner_->OnOwnerThread())
        return {Detail::PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    return owner_ ? owner_->RemoveComponent(owner_->OwnerComponentKey(*this),
                                            GetRootComponent().Owner(), ref, policy)
                  : PlayRequestResult{Detail::PlayAccessArena::Result(
                        Core::RuntimeResultCode::InvalidTransition)};
}
}
