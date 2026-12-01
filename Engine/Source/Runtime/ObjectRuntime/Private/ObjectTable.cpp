#include "ObjectTable.h"

#include "ClassRegistry.h"

#include <algorithm>
#include <cstdio>
#include <new>

namespace JetEngine::ObjectRuntime {
namespace {
// Spans construction, private binding, native validation, commit and unwind.
// No ambient state: a different table may still admit its own objects.
struct AdmissionGuard final {
    bool& active;
    explicit AdmissionGuard(bool& flag) noexcept : active(flag) {
        active = true;
    }
    ~AdmissionGuard() {
        active = false;
    }
};
}

std::uint64_t ObjectTable::IssueDomain(std::atomic<std::uint64_t>& counter) noexcept {
    auto next = counter.load(std::memory_order_relaxed);
    while (next != 0) {
        const auto following = next == UINT64_MAX ? 0 : next + 1;
        if (counter.compare_exchange_weak(next, following, std::memory_order_relaxed)) {
            return next;
        }
    }
    return 0;
}

ObjectTable::ObjectTable()
    : domain_([] {
          // Identifier issuance only: no object graph/global resolver. Never reset.
          static std::atomic<std::uint64_t> next{1};
          return IssueDomain(next);
      }()) {
}

ObjectTable::~ObjectTable() {
    shuttingDown_ = true;
    // Admission is closed before the first destructor: a finite set of objects.
    std::vector<std::uint32_t> owned;
    for (std::size_t index = 0; index < slots_.size(); ++index) {
        if (slots_[index].alive && slots_[index].owned) {
            owned.push_back(static_cast<std::uint32_t>(index));
        }
    }
    std::sort(owned.begin(), owned.end(),
              [this](auto a, auto b) { return slots_[a].sequence > slots_[b].sequence; });
    for (auto index : owned) {
        if (slots_[index].alive) {
            std::fprintf(
                stderr,
                "ObjectRuntime.OutstandingOwned type=%s domain=%llu index=%u generation=%u\n",
                slots_[index].owned->GetClass().name, static_cast<unsigned long long>(domain_),
                index, slots_[index].generation);
            ReleaseSlot(index);
        }
    }
    for (std::size_t index = 0; index < slots_.size(); ++index) {
        if (slots_[index].alive && slots_[index].borrowed) {
            const auto* instance = slots_[index].borrowed;
            std::fprintf(
                stderr,
                "ObjectRuntime.OutstandingRegistration type=%s domain=%llu index=%u generation=%u\n",
                instance->GetClass().name, static_cast<unsigned long long>(domain_),
                static_cast<unsigned>(index), slots_[index].generation);
            ReleaseSlot(static_cast<std::uint32_t>(index));
        }
    }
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
    if (!OnOwnerThread() || id.domain == 0 || id.domain != domain_ || id.index >= slots_.size()) {
        return nullptr;
    }
    const Slot& slot = slots_[id.index];
    if (!slot.alive) {
        return nullptr;
    }
    // A live slot's generation is never 0, so the invalid identity is rejected
    // here even when it names a live slot 0.
    if (slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

std::uint32_t ObjectTable::AcquireSlot() {
    // Reserve every release/free-list entry before calling an admission hook.
    // Include stale pending entries left by immediate release, plus all slots
    // that could be queued before the next admission/flush. Geometric growth
    // avoids reallocating these buffers for each new object.
    const auto required = slots_.size() + (freeList_.empty() ? 1 : 0);
    if (freeList_.capacity() < required)
        freeList_.reserve(std::max(required, std::max<std::size_t>(16, freeList_.capacity() * 2)));
    const auto pendingRequired = pendingDestroy_.size() + required;
    if (pendingDestroy_.capacity() < pendingRequired)
        pendingDestroy_.reserve(
            std::max(pendingRequired, std::max<std::size_t>(16, pendingDestroy_.capacity() * 2)));
    if (!freeList_.empty()) {
        const std::uint32_t index = freeList_.back();
        freeList_.pop_back();
        return index;
    }
    if (slots_.size() >= static_cast<std::size_t>(kNoSlot)) {
        return kNoSlot;
    }
    const auto index = static_cast<std::uint32_t>(slots_.size());
    slots_.emplace_back();
    return index;
}

void ObjectTable::AbandonCandidate(std::uint32_t index) noexcept {
    auto& slot = slots_[index];
    if (slot.generation < kRetirementGeneration) {
        ++slot.generation;
        freeList_.push_back(index); // reserved by AcquireSlot
    }
}

ObjectId ObjectTable::Adopt(Core::Owned<Object> instance) {
    if (!instance || !CanCreate()) {
        return ObjectId{};
    }
    AdmissionGuard guard(admitting_);
    // AcquireSlot may grow the slot vector, so the reference is taken after it.
    const std::uint32_t index = AcquireSlot();
    if (index == kNoSlot) {
        return ObjectId{};
    }

    const ObjectId candidate{domain_, index, slots_[index].generation};
    if (!instance->AcceptAdmission(ObjectAdmissionMode::Owned, candidate)) {
        AbandonCandidate(index);
        instance.reset();
        return {};
    }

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
    const ObjectId id{domain_, index, slot.generation};
    // Stamped only now, after construction returned: an object must not use its
    // own identity inside its constructor (research R10).
    slot.owned->id_ = id;
    slot.owned->owner_ = this;
    return id;
}

Core::RuntimeResult ObjectTable::CreateInitialized(ObjectFactory factory, void* factoryState,
                                                   ObjectBinder binder, void* bindState,
                                                   ObjectId& out) {
    constexpr auto stage = "Object.CreateInitialized";
    if (!OnOwnerThread())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation, stage,
                                            "Owner thread required.");
    if (!factory || !binder)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, stage,
                                            "Factory and binder are required.");
    if (!CanCreate())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition, stage,
                                            "Admission is closed.");
    AdmissionGuard guard(admitting_);
    std::uint32_t index = kNoSlot;
    Core::Owned<Object> instance;
    try {
        index = AcquireSlot();
        if (index == kNoSlot)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded, stage,
                                                "Native slots exhausted.");
        const ObjectId candidate{domain_, index, slots_[index].generation};
        instance = factory(factoryState);
        if (!instance || instance->owner_ || instance->id_.IsValid() ||
            !binder(*instance, candidate, bindState) ||
            !instance->AcceptAdmission(ObjectAdmissionMode::Owned, candidate)) {
            AbandonCandidate(index);
            index = kNoSlot;
            instance.reset(); // still guarded; no author lifecycle
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, stage,
                                                "Unpublished admission rejected.");
        }
        auto& slot = slots_[index];
        slot.owned = std::move(instance);
        slot.borrowed = nullptr;
        slot.sequence = nextSequence_++;
        slot.pendingDestroy = false;
        slot.owned->id_ = candidate;
        slot.owned->owner_ = this;
        slot.alive = true;
        ++aliveCount_;
        out = candidate;
        return Core::RuntimeResult::Success();
    } catch (const std::bad_alloc&) {
        if (index != kNoSlot)
            AbandonCandidate(index);
        instance.reset();
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded, stage,
                                            "Admission allocation failed.");
    } catch (...) {
        if (index != kNoSlot)
            AbandonCandidate(index);
        instance.reset();
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, stage,
                                            "Factory or constructor threw.");
    }
}

void ObjectTable::ReleaseSlot(std::uint32_t index) {
    Core::Owned<Object> dying;
    {
        Slot& slot = slots_[index];
        if (slot.pendingDestroy) {
            --pendingDestroyCount_;
        }
        slot.alive = false;
        slot.pendingDestroy = false;
        if (slot.borrowed != nullptr) {
            // A registered instance outlives its registration, so its identity
            // is cleared rather than left naming a slot it no longer occupies.
            slot.borrowed->id_ = ObjectId{};
            slot.borrowed->owner_ = nullptr;
            slot.borrowed = nullptr;
        }
        if (slot.owned) {
            slot.owned->owner_ = nullptr;
            slot.owned->id_ = {};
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
    // Invalidate the identity before user destruction. Apply/shutdown admission
    // rejects constructor/factory work; destructors may request existing objects.
    dying.reset();
}

Object* ObjectTable::Resolve(ObjectId id) noexcept {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return nullptr;
    }
    return slot->owned ? slot->owned.get() : slot->borrowed;
}

const Object* ObjectTable::Resolve(ObjectId id) const noexcept {
    const Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return nullptr;
    }
    return slot->owned ? slot->owned.get() : slot->borrowed;
}

bool ObjectTable::Destroy(ObjectId id) {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    // The table destroys only what it owns. A registered instance is released
    // by Unregister, which its own owner calls before destroying it.
    if (slot->owned == nullptr) {
        return false;
    }
    // Already scheduled: the destruction is and remains queued, so this is a
    // safe no-op rather than a rejection, and it must not queue the slot twice.
    if (slot->pendingDestroy) {
        return true;
    }
    // Reserve before logical admission: a false hook leaves both stores
    // unchanged, while a true hook must be followed by a non-allocating commit.
    // Normal admissions already reserve the whole bounded release population.
    if (pendingDestroy_.size() == pendingDestroy_.capacity()) {
        try {
            pendingDestroy_.reserve(std::max<std::size_t>(16, pendingDestroy_.size() * 2));
        } catch (const std::bad_alloc&) {
            return false;
        }
    }
    if (!slot->owned->AcceptDestroyRequest()) {
        return false;
    }
    slot->pendingDestroy = true;
    ++pendingDestroyCount_;
    pendingDestroy_.push_back(id.index);
    return true;
}

ObjectId ObjectTable::CreateByName(const ClassRegistry& registry, std::string_view name) {
    if (!CanCreate()) {
        return {};
    }
    const ClassInfo* info = registry.Find(name);
    if (info == nullptr) {
        return ObjectId{};
    }
    // A null factory is a normal state, not an error: the class is simply not
    // constructible from configuration, and saying so is the same rejection an
    // unknown name gets. The caller cannot tell them apart, and does not need
    // to -- neither produced an object.
    if (info->create == nullptr) {
        return ObjectId{};
    }
    return Adopt(Core::Owned<Object>(info->create()));
}

ObjectId ObjectTable::Register(Object& object) {
    // One instance, one identity. A second identity for the same instance would
    // let two references to it disagree about whether it is alive, so a
    // standing registration is a rejection rather than a second slot. An
    // instance whose registration has already been released carries the invalid
    // identity again and may be registered afresh.
    if (!CanCreate() || object.owner_ != nullptr || object.id_.IsValid()) {
        return ObjectId{};
    }
    AdmissionGuard guard(admitting_);

    const std::uint32_t index = AcquireSlot();
    if (index == kNoSlot) {
        return ObjectId{};
    }

    const ObjectId candidate{domain_, index, slots_[index].generation};
    if (!object.AcceptAdmission(ObjectAdmissionMode::External, candidate)) {
        AbandonCandidate(index);
        return {};
    }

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
    const ObjectId id{domain_, index, slot.generation};
    object.id_ = id;
    object.owner_ = this;
    return id;
}

bool ObjectTable::Unregister(ObjectId id) {
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    // Owned slots are released through Destroy, which the table applies at a
    // safe point; Unregister is only for what the table does not own.
    if (slot->borrowed == nullptr) {
        return false;
    }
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
    if (!SafePointOpen()) {
        return false;
    }
    Slot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    if (slot->owned == nullptr) {
        return false;
    }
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
    if (!SafePointOpen() || flushing_) {
        return;
    }
    flushing_ = true;
    // By index, re-reading the length each iteration: a request appended by a
    // destructor lands in this same flush. This terminates without any
    // iteration cap because a slot is released at most once per occupancy and
    // nothing enters this queue but a request, so the queued set strictly
    // shrinks. Creation/registration is rejected before side effects while
    // this owner apply scope is active, so no new occupancy can extend it.
    for (std::size_t position = 0; position < pendingDestroy_.size(); ++position) {
        const std::uint32_t index = pendingDestroy_[position];
        if (index >= slots_.size()) {
            continue;
        }
        // A stale entry: the slot was released some other way, or has already
        // been re-created into a new occupancy that nobody has asked to destroy.
        if (!slots_[index].alive || !slots_[index].pendingDestroy) {
            continue;
        }
        ReleaseSlot(index);
    }
    pendingDestroy_.clear();
    flushing_ = false;
}

void ObjectTable::ForceSlotGenerationForTest(std::uint32_t index,
                                             std::uint32_t generation) noexcept {
    if (index >= slots_.size()) {
        return;
    }
    slots_[index].generation = generation;
}

} // namespace JetEngine::ObjectRuntime
