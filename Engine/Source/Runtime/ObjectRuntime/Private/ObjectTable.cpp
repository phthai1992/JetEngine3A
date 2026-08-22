#include "ObjectTable.h"

#include "ClassRegistry.h"

#include <algorithm>

namespace JetEngine::ObjectRuntime {

ObjectTable::~ObjectTable() {
    // Reverse creation order, so an object created later -- and therefore able
    // to hold identities issued earlier -- goes away before the objects it may
    // name. Slot index is not creation order once the free list starts
    // recycling, which is what the per-slot sequence is for.
    //
    // **Re-scanned until nothing owned is left, because a destructor may
    // create.** Creation from a destructor is supported -- ReleaseSlot clears
    // the slot before running the destructor precisely so the dying object's
    // own slot may be handed to something that destructor creates -- so an
    // object can appear in a slot no earlier scan had seen. Walking one
    // snapshot would leave it sitting in the slot vector, and the slot vector
    // is a member: its own destruction would then destroy that object *after*
    // this body returned and after every other member of the table was already
    // gone. It is not a lost allocation, which is why the single-level case
    // looks harmless; it is a destructor running against a table that no longer
    // exists, and any table call it makes is undefined. Hence the loop.
    //
    // Each pass releases everything it saw, so the loop ends as soon as a pass
    // finds nothing -- one extra scan over the slots. It does not terminate for
    // a destructor that creates unconditionally, and neither would any other
    // strategy: such a program has no final object to reach.
    //
    // Reverse creation order holds *within* a pass. An object created during
    // teardown is released in a later pass than its creator, which is the only
    // order available: it did not exist when the earlier pass began.
    std::vector<std::uint32_t> ownedIndices;
    ownedIndices.reserve(slots_.size());
    while (true) {
        ownedIndices.clear();
        for (std::size_t index = 0; index < slots_.size(); ++index) {
            const Slot& slot = slots_[index];
            if (slot.alive && slot.owned != nullptr) {
                ownedIndices.push_back(static_cast<std::uint32_t>(index));
            }
        }
        if (ownedIndices.empty()) { break; }
        std::sort(ownedIndices.begin(), ownedIndices.end(),
                  [this](std::uint32_t lhs, std::uint32_t rhs) noexcept {
                      return slots_[lhs].sequence > slots_[rhs].sequence;
                  });
        for (const std::uint32_t index : ownedIndices) {
            // A destructor may have released this one already, or a destructor
            // may have created into this very slot -- in which case the new
            // occupant is released here rather than a pass later, which is
            // still correct: it has to go either way.
            if (!slots_[index].alive || slots_[index].owned == nullptr) { continue; }
            ReleaseSlot(index);
        }
    }
    // Registered entries are deliberately left alone: the table never owned
    // those, and their owners are responsible for them.
}

auto ObjectTable::FindAliveSlot(ObjectId id) noexcept -> Slot* {
    const auto* slot = static_cast<const ObjectTable*>(this)->FindAliveSlot(id);
    return const_cast<Slot*>(slot);
}

auto ObjectTable::FindAliveSlot(ObjectId id) const noexcept -> const Slot* {
    // Order matters, and it is the order the contract states: index range,
    // then aliveness, then generation. Each failure returns without reading
    // anything further, so a rejected identity never observes storage -- and
    // the caller cannot tell which check rejected it.
    if (id.index >= slots_.size()) { return nullptr; }
    const Slot& slot = slots_[id.index];
    if (!slot.alive) { return nullptr; }
    // A live slot's generation is never 0, so the invalid identity is rejected
    // here even when it names a live slot 0.
    if (slot.generation != id.generation) { return nullptr; }
    return &slot;
}

std::uint32_t ObjectTable::AcquireSlot() {
    if (!freeList_.empty()) {
        const std::uint32_t index = freeList_.back();
        freeList_.pop_back();
        return index;
    }
    if (slots_.size() >= static_cast<std::size_t>(kNoSlot)) { return kNoSlot; }
    const auto index = static_cast<std::uint32_t>(slots_.size());
    slots_.emplace_back();
    return index;
}

ObjectId ObjectTable::Adopt(Core::Owned<Object> instance) {
    if (!instance) { return ObjectId{}; }
    // AcquireSlot may grow the slot vector, so the reference is taken after it.
    const std::uint32_t index = AcquireSlot();
    if (index == kNoSlot) { return ObjectId{}; }

    Slot& slot = slots_[index];
    slot.owned = std::move(instance);
    slot.borrowed = nullptr;
    slot.sequence = nextSequence_++;
    slot.alive = true;
    slot.pendingDestroy = false;
    ++aliveCount_;
    // The generation is whatever this slot already carries -- 1 for a freshly
    // appended slot, or the value its last release assigned. Creation never
    // advances it; that is what makes every identity issued for a previous
    // occupancy permanently rejectable, and it mirrors World::CreateEntity.
    const ObjectId id{index, slot.generation};
    // Stamped only now, after construction returned: an object must not use its
    // own identity inside its constructor (research R10).
    slot.owned->id_ = id;
    return id;
}

void ObjectTable::ReleaseSlot(std::uint32_t index) {
    Core::Owned<Object> dying;
    {
        Slot& slot = slots_[index];
        if (slot.pendingDestroy) { --pendingDestroyCount_; }
        slot.alive = false;
        slot.pendingDestroy = false;
        if (slot.borrowed != nullptr) {
            // A registered instance outlives its registration, so its identity
            // is cleared rather than left naming a slot it no longer occupies.
            slot.borrowed->id_ = ObjectId{};
            slot.borrowed = nullptr;
        }
        dying = std::move(slot.owned);
        --aliveCount_;
        if (slot.generation >= kRetirementGeneration) {
            // Retired. The index is not returned to the free list, so it is
            // never issued again and no identity for this slot can ever be
            // revalidated. Wrapping instead would revalidate every identity
            // ever issued for it, in one step (research R5).
        } else {
            // The generation advances here and only here.
            ++slot.generation;
            freeList_.push_back(index);
        }
    }
    // The destructor runs with the slot already fully released, so a
    // destructor that resolves this identity gets null, and one that creates an
    // object may safely be handed this very slot -- with the advanced
    // generation, so the new identity differs from the dying one's.
    dying.reset();
}

Object* ObjectTable::Resolve(ObjectId id) noexcept {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return nullptr; }
    return slot->owned ? slot->owned.get() : slot->borrowed;
}

const Object* ObjectTable::Resolve(ObjectId id) const noexcept {
    const Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return nullptr; }
    return slot->owned ? slot->owned.get() : slot->borrowed;
}

bool ObjectTable::Destroy(ObjectId id) {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    // The table destroys only what it owns. A registered instance is released
    // by Unregister, which its own owner calls before destroying it.
    if (slot->owned == nullptr) { return false; }
    // Already scheduled: the destruction is and remains queued, so this is a
    // safe no-op rather than a rejection, and it must not queue the slot twice.
    if (slot->pendingDestroy) { return true; }
    slot->pendingDestroy = true;
    ++pendingDestroyCount_;
    pendingDestroy_.push_back(id.index);
    return true;
}

ObjectId ObjectTable::CreateByName(const ClassRegistry& registry, std::string_view name) {
    const ClassInfo* info = registry.Find(name);
    if (info == nullptr) { return ObjectId{}; }
    // A null factory is a normal state, not an error: the class is simply not
    // constructible from configuration, and saying so is the same rejection an
    // unknown name gets. The caller cannot tell them apart, and does not need
    // to -- neither produced an object.
    if (info->create == nullptr) { return ObjectId{}; }
    return Adopt(Core::Owned<Object>(info->create()));
}

ObjectId ObjectTable::Register(Object& object) {
    // One instance, one identity. A second identity for the same instance would
    // let two references to it disagree about whether it is alive, so a
    // standing registration is a rejection rather than a second slot. An
    // instance whose registration has already been released carries the invalid
    // identity again and may be registered afresh.
    if (object.id_.IsValid() && Resolve(object.id_) == &object) { return ObjectId{}; }

    const std::uint32_t index = AcquireSlot();
    if (index == kNoSlot) { return ObjectId{}; }

    Slot& slot = slots_[index];
    slot.owned.reset();
    slot.borrowed = &object;
    slot.sequence = nextSequence_++;
    slot.alive = true;
    slot.pendingDestroy = false;
    ++aliveCount_;
    // Registration never advances the generation either: the rule is the same
    // whichever mode produced the identity, so a stale identity is rejected
    // identically.
    const ObjectId id{index, slot.generation};
    object.id_ = id;
    return id;
}

bool ObjectTable::Unregister(ObjectId id) {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    // Owned slots are released through Destroy, which the table applies at a
    // safe point; Unregister is only for what the table does not own.
    if (slot->borrowed == nullptr) { return false; }
    // Immediate, not deferred: the caller is about to destroy the instance, and
    // a table holding a pointer to it for the rest of the frame would be
    // holding a pointer to freed memory (FR-010).
    ReleaseSlot(id.index);
    return true;
}

bool ObjectTable::DestroyImmediate(ObjectId id) {
    // The table cannot check that nothing is traversing object or entity
    // storage -- frame phases live at L4 and this module is at L2. It can check
    // that nobody has claimed the property, and it refuses rather than
    // corrupting state. Reported rather than asserted, so the rule holds in
    // every configuration and stays observable to a test (contract C5).
    if (!SafePointOpen()) { return false; }
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) { return false; }
    if (slot->owned == nullptr) { return false; }
    // The pending queue is left alone: ReleaseSlot clears the slot's
    // pendingDestroy flag, and the flush skips a queue entry whose slot is no
    // longer alive or no longer pending, so a stale entry can never release a
    // later occupancy of the same slot.
    ReleaseSlot(id.index);
    return true;
}

void ObjectTable::FlushPendingDestroy() {
    // Re-entered from a destructor: the outer walk already services whatever
    // that destructor appended, so there is nothing for the inner call to do,
    // and draining the queue from underneath the outer walk would be a defect.
    if (flushing_) { return; }
    flushing_ = true;
    // By index, re-reading the length each iteration: a request appended by a
    // destructor lands in this same flush. This terminates without any
    // iteration cap because a slot is released at most once per occupancy and
    // nothing enters this queue but a request, so the queued set strictly
    // shrinks (research R4). A destructor may also *create*, which teardown
    // has to cope with -- but creation queues nothing, so it does not extend
    // this walk.
    for (std::size_t position = 0; position < pendingDestroy_.size(); ++position) {
        const std::uint32_t index = pendingDestroy_[position];
        if (index >= slots_.size()) { continue; }
        // A stale entry: the slot was released some other way, or has already
        // been re-created into a new occupancy that nobody has asked to destroy.
        if (!slots_[index].alive || !slots_[index].pendingDestroy) { continue; }
        ReleaseSlot(index);
    }
    pendingDestroy_.clear();
    flushing_ = false;
}

void ObjectTable::ForceSlotGenerationForTest(std::uint32_t index,
                                             std::uint32_t generation) noexcept {
    if (index >= slots_.size()) { return; }
    slots_[index].generation = generation;
}

} // namespace JetEngine::ObjectRuntime
