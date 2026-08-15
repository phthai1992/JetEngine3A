#include "World.h"

#include "FrameTime.h"
#include "RenderSceneBuilder.h"

#include <cassert>

namespace JetEngine::World {

World::World(WorldId id, WorldGeneration generation) noexcept
    : id_(id), generation_(generation),
      worldTag_(static_cast<std::uint32_t>(id.Value() & 0xFFFFFFFFull)) {
    // A zero tag would stamp world = 0 into every identity this World issues,
    // making them all read as invalid instead of making operations reject --
    // silent and hard to diagnose, so it is a precondition, not a result.
    // WorldContext issues ids from 1 upward; this guards hand-constructed
    // Worlds in tests.
    assert(worldTag_ != 0 && "A World's WorldId must have non-zero low 32 bits.");
}

Core::RuntimeResult World::BeginPlay() {
    phase_ = WorldPhase::Playing;
    timeSeconds_ = 0.0;
    return Core::RuntimeResult::Success();
}

void World::Tick(const Application::FrameTime& time) {
    timeSeconds_ += time.deltaSeconds;
}

auto World::FindAliveSlot(EntityId id) noexcept -> EntitySlot* {
    const auto* slot = static_cast<const World*>(this)->FindAliveSlot(id);
    return const_cast<EntitySlot*>(slot);
}

auto World::FindAliveSlot(EntityId id) const noexcept -> const EntitySlot* {
    // Order matters: the world tag first, so an identity from another World is
    // rejected before its index is ever used to touch this World's storage.
    if (id.world != worldTag_) { return nullptr; }
    if (id.index >= slots_.size()) { return nullptr; }
    const EntitySlot& slot = slots_[id.index];
    if (!slot.alive) { return nullptr; }
    if (slot.generation != id.generation) { return nullptr; }
    return &slot;
}

EntityId World::CreateEntity() {
    // FR-008: no new objects once the World is ending play or destroyed.
    if (phase_ != WorldPhase::Created && phase_ != WorldPhase::Playing) { return EntityId{}; }

    std::uint32_t index = 0;
    if (!freeList_.empty()) {
        index = freeList_.back();
        freeList_.pop_back();
    } else {
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
    }

    EntitySlot& slot = slots_[index];
    slot.alive = true;
    slot.pendingDestroy = false;
    // Explicit identity placement: a recycled slot must not inherit anything
    // from its previous occupant, and the math types do not zero themselves.
    slot.transform = TransformRecord{};
    slot.drawable = false;
    // The generation is whatever this slot already carries -- 1 for a freshly
    // appended slot, or the value its release assigned. Creation never bumps it.
    return EntityId{worldTag_, index, slot.generation};
}

bool World::IsAlive(EntityId id) const noexcept { return FindAliveSlot(id) != nullptr; }

bool World::DestroyEntity(EntityId id) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    // Already scheduled: the destruction is and remains queued, so this is a
    // safe no-op rather than a rejection, and it must not queue the slot twice.
    if (slot->pendingDestroy) { return true; }
    slot->pendingDestroy = true;
    pendingDestroy_.push_back(id.index);
    return true;
}

bool World::SetLocalTransform(EntityId id, const Math::Transform& local) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    slot->transform.local = local;
    slot->transform.dirty = true;
    return true;
}

bool World::GetLocalTransform(EntityId id, Math::Transform& out) const {
    const EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    out = slot->transform.local;
    return true;
}

bool World::SetParent(EntityId child, EntityId parent) {
    const EntitySlot* childSlot = FindAliveSlot(child);
    if (childSlot == nullptr) { return false; }
    if (FindAliveSlot(parent) == nullptr) { return false; }
    if (child == parent) { return false; }

    // Walk the proposed parent's ancestors. Reaching the child means the
    // assignment would close a cycle, directly or transitively. The walk
    // terminates because the existing relationships are already acyclic.
    for (const EntitySlot* ancestor = FindAliveSlot(parent); ancestor != nullptr;) {
        const EntityId ancestorParent = ancestor->transform.parent;
        if (ancestorParent == child) { return false; }
        ancestor = FindAliveSlot(ancestorParent);
    }

    EntitySlot& slot = slots_[child.index];
    slot.transform.parent = parent;
    slot.transform.dirty = true;
    return true;
}

bool World::ClearParent(EntityId child) {
    EntitySlot* slot = FindAliveSlot(child);
    if (slot == nullptr) { return false; }
    slot->transform.parent = EntityId{};
    slot->transform.dirty = true;
    return true;
}

bool World::GetParent(EntityId child, EntityId& out) const {
    const EntitySlot* slot = FindAliveSlot(child);
    if (slot == nullptr) { return false; }
    out = slot->transform.parent;
    return true;
}

bool World::SetDrawable(EntityId id, bool drawable) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    slot->drawable = drawable;
    return true;
}

bool World::IsDrawable(EntityId id) const noexcept {
    const EntitySlot* slot = FindAliveSlot(id);
    return slot != nullptr && slot->drawable;
}

bool World::GetWorldMatrix(EntityId id, Math::Mat4& out) const {
    const EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    out = slot->transform.world;
    return true;
}

bool World::ResolveEffectiveDirty(std::uint32_t index, std::vector<DirtyState>& state) const {
    if (state[index] != DirtyState::Unresolved) { return state[index] == DirtyState::Dirty; }

    const EntitySlot& slot = slots_[index];
    // An entity is effectively dirty if its own placement changed or if any
    // ancestor's did -- a parent moving must move everything beneath it.
    bool dirty = slot.transform.dirty;
    if (!dirty) {
        const EntityId parentId = slot.transform.parent;
        if (FindAliveSlot(parentId) != nullptr) {
            dirty = ResolveEffectiveDirty(parentId.index, state);
        }
    }
    state[index] = dirty ? DirtyState::Dirty : DirtyState::Clean;
    return dirty;
}

void World::RecomputeWorldMatrix(std::uint32_t index, const std::vector<DirtyState>& state,
                                 std::vector<bool>& visited) {
    if (visited[index]) { return; }
    visited[index] = true;

    // Parents first: a child composes against its parent's *current* world
    // matrix, so the parent must already have been brought up to date.
    const EntityId parentId = slots_[index].transform.parent;
    const bool hasParent = FindAliveSlot(parentId) != nullptr;
    if (hasParent) { RecomputeWorldMatrix(parentId.index, state, visited); }

    // Clean entities keep their cached matrix untouched -- not recomputed to
    // the same value, but genuinely left alone.
    if (state[index] != DirtyState::Dirty) { return; }

    const Math::Mat4 local = ToWorldMatrix(slots_[index].transform.local);
    // A root -- including one detached by a parent's release -- takes its
    // world placement from its local placement alone.
    slots_[index].transform.world =
        hasParent ? slots_[parentId.index].transform.world * local : local;
}

void World::UpdateTransforms() {
    const std::size_t count = slots_.size();
    if (count == 0) { return; }

    std::vector<DirtyState> state(count, DirtyState::Unresolved);
    for (std::uint32_t index = 0; index < count; ++index) {
        if (!slots_[index].alive) { continue; }
        (void)ResolveEffectiveDirty(index, state);
    }

    std::vector<bool> visited(count, false);
    for (std::uint32_t index = 0; index < count; ++index) {
        if (!slots_[index].alive) { continue; }
        RecomputeWorldMatrix(index, state, visited);
    }

    for (EntitySlot& slot : slots_) { slot.transform.dirty = false; }
}

void World::ExtractRenderScene(RenderCore::RenderSceneBuilder& builder) const {
    for (std::uint32_t index = 0; index < slots_.size(); ++index) {
        const EntitySlot& slot = slots_[index];
        if (!slot.alive || !slot.drawable) { continue; }
        // Index in the low 32 bits, generation in the high 32 (research R5).
        // The world tag is dropped: a snapshot never spans two Worlds. The
        // value is opaque and one-way -- no inverse exists, and none may be
        // added, because resolving an item back to an entity is exactly what
        // the value-snapshot rule forbids.
        const std::uint64_t objectId =
            (static_cast<std::uint64_t>(slot.generation) << 32U) | index;
        // Past the cap AddItem appends nothing and counts the drop; the loop
        // keeps offering the remainder so the count is the true excess.
        (void)builder.AddItem(objectId, slot.transform.world);
    }
}

std::size_t World::AliveEntityCount() const noexcept {
    std::size_t count = 0;
    for (const EntitySlot& slot : slots_) {
        if (slot.alive) { ++count; }
    }
    return count;
}

std::size_t World::PendingDestroyCount() const noexcept { return pendingDestroy_.size(); }

void World::FlushPendingRelease() {
    for (const std::uint32_t index : pendingDestroy_) {
        EntitySlot& slot = slots_[index];
        if (!slot.alive) { continue; }

        // Detach the surviving children before the slot is recycled: each
        // becomes a root, keeps its local placement, and is marked dirty so
        // the next update computes its world placement from that alone
        // (FR-017). Children are found by scanning -- slots store only a
        // parent, never child links.
        const EntityId releasedId{worldTag_, index, slot.generation};
        for (EntitySlot& candidate : slots_) {
            if (!candidate.alive) { continue; }
            if (candidate.transform.parent != releasedId) { continue; }
            candidate.transform.parent = EntityId{};
            candidate.transform.dirty = true;
        }

        slot.alive = false;
        slot.pendingDestroy = false;
        slot.transform = TransformRecord{};
        slot.drawable = false;
        // The generation advances here and only here: every identity issued for
        // this occupancy is now permanently rejectable (FR-006).
        ++slot.generation;
        freeList_.push_back(index);
    }
    pendingDestroy_.clear();
}

void World::EndPlay() noexcept { phase_ = WorldPhase::EndingPlay; }

} // namespace JetEngine::World
