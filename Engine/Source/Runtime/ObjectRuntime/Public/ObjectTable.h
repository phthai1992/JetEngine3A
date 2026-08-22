#pragma once

#include "ClassInfo.h"
#include "Object.h"
#include "ObjectId.h"
#include "RuntimeResult.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace JetEngine::ObjectRuntime {

class ClassRegistry;

// The owner and the resolver. It holds every live object, hands out
// identities, answers resolution, records destruction requests, and applies
// them at a safe point.
//
// **There is no ambient table.** Whoever needs one is handed one: the engine
// session owns exactly one and passes it explicitly, and a test constructs its
// own. Two tables may exist at once and identities do not cross between them.
// A global table would be more convenient and would defeat the requirement
// that every capability be unit-testable headless, because two tests could not
// then hold independent object graphs.
//
// **Not thread-safe, and with no thread affinity of its own.** The engine
// drives it from the frame thread. Any use from another thread is a new
// decision, not an allowed use of this contract.
class ObjectTable final {
public:
    // Declares that nothing is traversing object or entity storage right now,
    // which is what makes DestroyImmediate legal. The table cannot identify
    // such a moment itself -- frame phases live at L4 and this module is at L2
    // -- so the caller declares it by opening one of these. The table therefore
    // knows only *that* a safe point is open, never which phase it is, and the
    // rule stays testable with no engine session (research R3, contract C5).
    //
    // Opening a scope is not permission to destroy carelessly. It is the
    // caller asserting a property the table cannot check.
    class SafePointScope final {
    public:
        explicit SafePointScope(ObjectTable& table) noexcept : table_(&table) {
            ++table_->safePointDepth_;
        }
        ~SafePointScope() { --table_->safePointDepth_; }

        SafePointScope(const SafePointScope&) = delete;
        SafePointScope& operator=(const SafePointScope&) = delete;
        SafePointScope(SafePointScope&&) = delete;
        SafePointScope& operator=(SafePointScope&&) = delete;

    private:
        ObjectTable* table_;
    };

    ObjectTable() = default;
    // Destroys the owned objects it still holds, in reverse creation order, and
    // leaves registered entries alone -- it never owned those. A non-zero
    // AliveCount() immediately before teardown is a leak, and is the guard that
    // cutting the collector makes necessary -- which it can only be because a
    // clean run reaches here at zero.
    //
    // It re-scans until no owned slot remains, because a destructor may
    // **create**, and an object that appears during teardown has no later
    // moment in which anything could release it. Reverse creation order holds
    // within a pass; an object created during teardown is released in a later
    // pass than its creator, which is the only order available to it.
    ~ObjectTable();

    ObjectTable(const ObjectTable&) = delete;
    ObjectTable& operator=(const ObjectTable&) = delete;
    ObjectTable(ObjectTable&&) = delete;
    ObjectTable& operator=(ObjectTable&&) = delete;

    // Owned mode. Allocates a slot, constructs a T, stamps its identity, and
    // returns it. The generation is never advanced by creation -- only release
    // advances it, which is what makes every identity issued for a previous
    // occupancy permanently rejectable.
    //
    // The instance is constructed before the slot is claimed, so a constructor
    // that itself creates an object cannot observe a half-prepared slot. The
    // observable rule is unchanged either way: an object must not use its own
    // identity inside its constructor, because Id() is stamped after
    // construction returns (research R10).
    template <typename T, typename... Args>
    ObjectId Create(Args&&... args) {
        static_assert(std::is_base_of<Object, T>::value,
                      "ObjectTable::Create<T> requires T to derive from Object.");
        return Adopt(Core::Owned<Object>(new T(std::forward<Args>(args)...)));
    }

    // Owned mode, from a name as configuration supplies it. The registry is
    // taken explicitly rather than reached through some ambient one, so a test
    // builds a registry holding exactly the classes it wants (research R6).
    //
    // Returns the invalid identity and constructs nothing for a name that is
    // not registered, and for a class whose factory is null -- a class that is
    // deliberately not constructible from configuration fails exactly the way
    // an unknown name does, with no partially constructed object either way.
    [[nodiscard]] ObjectId CreateByName(const ClassRegistry& registry, std::string_view name);

    // Registered mode. Records identity and type for an instance whose lifetime
    // is owned by the caller; the table stores a non-owning pointer.
    //
    // The caller's obligation is to Unregister **before** destroying the
    // instance. A registered instance destroyed without unregistering leaves
    // the table holding a pointer to freed memory, and the table cannot detect
    // it. Registering the same instance twice is rejected and returns the
    // invalid identity: one instance, one identity.
    [[nodiscard]] ObjectId Register(Object& object);

    // Releases a registered slot **immediately**, not at the flush, precisely
    // because the caller is about to destroy the instance. The identity is
    // rejected from the moment this returns. Rejects an identity that names an
    // owned slot: the table releases what it owns through Destroy.
    bool Unregister(ObjectId id);

    // A **borrow**, valid only until the next operation that could release the
    // object -- a flush, an immediate destruction, an unregister, or table
    // teardown. It must never be stored past the expression that obtained it;
    // the supported way to hold a reference between objects is an ObjectId,
    // resolved each time it is used.
    //
    // Checks index range, then aliveness, then generation, in that order, and
    // returns null reading nothing further at the first failure. A caller
    // cannot distinguish "never existed" from "released" from "belongs to
    // another table": all three are the same answer.
    [[nodiscard]] Object* Resolve(ObjectId id) noexcept;
    [[nodiscard]] const Object* Resolve(ObjectId id) const noexcept;

    // Records a destruction request and returns. The object stays alive and
    // resolvable until the flush. A repeated request for an object already
    // pending is a safe no-op that reports success and does not queue the slot
    // twice. An invalid, released, or foreign identity reports failure and
    // mutates nothing, as does an identity naming a registered slot -- the
    // table destroys only what it owns.
    bool Destroy(ObjectId id);

    // Destroys at once. **Valid only while a SafePointScope is open.** It
    // exists for one situation: an owner must destroy what it owns before
    // something those objects borrow disappears in the same phase.
    //
    // Calling it with no scope open is a defect. The table reports the
    // rejection rather than corrupting state, so the rule is observable in
    // every configuration instead of only where assertions are compiled in.
    bool DestroyImmediate(ObjectId id);

    // Applies every recorded request. Called by the engine session as step 1 of
    // its release phase, ahead of the World release flush, so an object
    // destroyed here that releases entity storage from its destructor has that
    // release applied in the same frame.
    //
    // Also called by the session on the path that closes a World from outside
    // the frame loop -- shutdown, and the startup-failure rollback -- because
    // no frame follows those, and a request the game records in its
    // world-closing callback there would otherwise never be applied.
    //
    // The walk is by index and re-reads the queue length each iteration, so a
    // request appended by a destructor is serviced in the **same** flush. It
    // terminates because a slot is released at most once per occupancy and
    // nothing enters the queue but a request, so the queued set strictly
    // shrinks (research R4). An object a destructor *creates* is not queued by
    // its creation, and so does not extend the walk.
    void FlushPendingDestroy();

    // An object whose destruction has been requested but not yet applied is
    // still alive, matching the rule World uses for entity slots.
    [[nodiscard]] std::size_t AliveCount() const noexcept { return aliveCount_; }
    [[nodiscard]] std::size_t PendingDestroyCount() const noexcept { return pendingDestroyCount_; }

    // True while at least one SafePointScope is open.
    [[nodiscard]] bool SafePointOpen() const noexcept { return safePointDepth_ > 0; }

private:
    friend struct ObjectTableTestAccess;

    struct Slot final {
        // Exactly one of these is set while the slot is alive: `owned` in owned
        // mode, `borrowed` in registered mode.
        Core::Owned<Object> owned;
        Object* borrowed = nullptr;
        // Creation order, for reverse-order teardown. Slot index is not
        // creation order once the free list starts recycling.
        std::uint64_t sequence = 0;
        // 1 on a freshly appended slot; advanced only on release.
        std::uint32_t generation = 1;
        bool alive = false;
        bool pendingDestroy = false;
    };

    // A slot that reaches this generation is retired instead of wrapping:
    // wrapping would revalidate every identity ever issued for that slot in one
    // step, which is the precise failure this design exists to prevent. The
    // cost is one slot after roughly four billion release cycles of that single
    // slot (research R5).
    static constexpr std::uint32_t kRetirementGeneration = 0xFFFFFFFFU;
    static constexpr std::uint32_t kNoSlot = 0xFFFFFFFFU;

    ObjectId Adopt(Core::Owned<Object> instance);
    std::uint32_t AcquireSlot();
    void ReleaseSlot(std::uint32_t index);
    [[nodiscard]] Slot* FindAliveSlot(ObjectId id) noexcept;
    [[nodiscard]] const Slot* FindAliveSlot(ObjectId id) const noexcept;

    // Test-only, reached through ObjectTableTestAccess. See that header.
    void ForceSlotGenerationForTest(std::uint32_t index, std::uint32_t generation) noexcept;
    [[nodiscard]] std::size_t FreeSlotCountForTest() const noexcept { return freeList_.size(); }
    [[nodiscard]] std::size_t SlotCountForTest() const noexcept { return slots_.size(); }

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeList_;
    std::vector<std::uint32_t> pendingDestroy_;
    std::uint64_t nextSequence_ = 0;
    std::size_t aliveCount_ = 0;
    std::size_t pendingDestroyCount_ = 0;
    std::uint32_t safePointDepth_ = 0;
    // Re-entering the flush from a destructor would walk a queue that the outer
    // walk is already draining. The outer walk already services what a
    // destructor appends, so the inner call has nothing to do.
    bool flushing_ = false;
};

} // namespace JetEngine::ObjectRuntime
