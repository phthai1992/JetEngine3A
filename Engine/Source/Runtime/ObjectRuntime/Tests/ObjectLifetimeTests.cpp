#include "ObjectTable.h"

#include "ObjectTableTestAccess.h"
#include "ObjectTestTypes.h"
#include "TestFramework.h"

#include <cstdint>
#include <vector>

namespace {

using JetEngine::ObjectRuntime::ObjectId;
using JetEngine::ObjectRuntime::ObjectTable;
using JetEngine::ObjectRuntime::ObjectTableTestAccess;
using JetEngine::ObjectRuntime::Tests::CountedObject;
using JetEngine::ObjectRuntime::Tests::DestroyerObject;

// Creates a counted object and attaches it to the tally in one step, which is
// the shape every lifetime test below wants: the identity plus a live count
// that moves when the object is really constructed and really destroyed.
ObjectId CreateCounted(ObjectTable& table, CountedObject::Tally& tally, int label) {
    const ObjectId id = table.Create<CountedObject>();
    if (auto* object = JetEngine::ObjectRuntime::Cast<CountedObject>(table.Resolve(id))) {
        object->Attach(tally, label);
    }
    return id;
}

} // namespace

// ---------------------------------------------------------------------------
// US1 -- a reference to a destroyed object never lies.
// ---------------------------------------------------------------------------

JET_TEST("A live identity resolves to the object it names") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = CreateCounted(table, tally, 1);
    JET_CHECK(id.IsValid());
    JET_CHECK(id.generation == 1);
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(tally.live == 1);

    const auto* object = JetEngine::ObjectRuntime::Cast<CountedObject>(table.Resolve(id));
    JET_CHECK(object != nullptr);
    JET_CHECK(object->Label() == 1);
    // R10 / contract C8: the identity is stamped after construction returns, so
    // by the time creation has returned the object knows its own identity.
    JET_CHECK(object->Id() == id);
}

JET_TEST("A rejected resolution observes nothing and mutates nothing (FR-003)") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId live = CreateCounted(table, tally, 1);
    const std::size_t aliveBefore = table.AliveCount();
    const std::size_t pendingBefore = table.PendingDestroyCount();

    // The invalid identity: rejected before any storage is touched.
    JET_CHECK(table.Resolve(ObjectId{}) == nullptr);
    // Out of range: rejected at the index check, which is first.
    JET_CHECK((table.Resolve(ObjectId{live.domain, 9999, 1}) == nullptr));
    // In range, live slot, wrong occupancy: rejected at the generation check.
    JET_CHECK((table.Resolve(ObjectId{live.domain, live.index, live.generation + 1}) == nullptr));

    // Nothing above changed a count, and the live object is untouched.
    JET_CHECK(table.AliveCount() == aliveBefore);
    JET_CHECK(table.PendingDestroyCount() == pendingBefore);
    JET_CHECK(table.Resolve(live) != nullptr);
    JET_CHECK(tally.live == 1);
    JET_CHECK(tally.destroyed == 0);
}

JET_TEST("A released identity resolves to nothing") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = CreateCounted(table, tally, 1);
    JET_CHECK(table.Destroy(id));
    table.Control().FlushPendingDestroy();

    JET_CHECK(table.Resolve(id) == nullptr);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(tally.live == 0);
    JET_CHECK(tally.destroyed == 1);
}

JET_TEST("An identity issued by one table does not resolve against another (FR-005, FR-027)") {
    // Two independent tables, no ambient state between them: the property a
    // process-wide object array would have destroyed, and the reason a test can
    // hold two unrelated object graphs at once.
    //
    // ObjectId carries no table tag -- ADR-0011 fixes it at {index,
    // generation}, because a session holds exactly one table and its slot
    // indices are already unambiguous. The rejection below is therefore the
    // rejection the layout can guarantee: an identity naming a slot or an
    // occupancy the receiving table does not have. Two tables that happen to
    // hold the same slot at the same occupancy would each answer for their own
    // object, which is unreachable in a session with one table and is recorded
    // as a known limit in the feature's closure notes.
    ObjectTable first;
    ObjectTable second;
    CountedObject::Tally firstTally;
    CountedObject::Tally secondTally;

    const ObjectId fromFirst = CreateCounted(first, firstTally, 1);
    JET_CHECK(fromFirst.IsValid());
    // The second table has never issued anything, so the identity names storage
    // that does not exist there.
    JET_CHECK(second.Resolve(fromFirst) == nullptr);
    JET_CHECK(!second.Destroy(fromFirst));
    JET_CHECK(second.AliveCount() == 0);

    // Give the second table a different shape -- three slots, the first two
    // released -- so an identity crossing into it names a slot at a different
    // occupancy and is rejected on the generation check.
    const ObjectId secondFirst = CreateCounted(second, secondTally, 2);
    const ObjectId secondSecond = CreateCounted(second, secondTally, 3);
    JET_CHECK(second.Destroy(secondFirst));
    JET_CHECK(second.Destroy(secondSecond));
    second.Control().FlushPendingDestroy();
    const ObjectId fromSecond = CreateCounted(second, secondTally, 4);

    JET_CHECK(second.Resolve(fromFirst) == nullptr);
    JET_CHECK(!second.Destroy(fromFirst));
    JET_CHECK(first.Resolve(fromSecond) == nullptr);
    JET_CHECK(!first.Destroy(fromSecond));

    // Each table still answers for its own object.
    JET_CHECK(first.Resolve(fromFirst) != nullptr);
    JET_CHECK(second.Resolve(fromSecond) != nullptr);
    JET_CHECK(firstTally.live == 1);
    JET_CHECK(secondTally.live == 1);

    // Destroying in one table leaves the other's count alone.
    JET_CHECK(first.Destroy(fromFirst));
    first.Control().FlushPendingDestroy();
    JET_CHECK(first.AliveCount() == 0);
    JET_CHECK(second.AliveCount() == 1);
}

JET_TEST("Slot reuse permanently rejects every identity of every earlier occupancy "
         "(FR-004, SC-001)") {
    ObjectTable table;
    CountedObject::Tally tally;

    // SC-001 names the threshold: at least 100 create-and-release cycles over
    // the same storage, retaining every identity issued, with zero incorrect
    // resolutions. A single cycle would not meet it, and a single cycle is
    // exactly what a wrong generation rule still passes.
    constexpr int kCycles = 128;
    std::vector<ObjectId> retired;
    retired.reserve(kCycles);

    for (int cycle = 0; cycle < kCycles; ++cycle) {
        const ObjectId id = CreateCounted(table, tally, cycle);
        JET_CHECK(id.IsValid());
        // Every cycle after the first reuses the same slot, which is what makes
        // this a reuse test rather than an allocation test.
        JET_CHECK(id.index == 0);
        JET_CHECK(id.generation == static_cast<std::uint32_t>(cycle + 1));
        JET_CHECK(table.Resolve(id) != nullptr);

        // Every identity from an earlier occupancy of this slot is rejected,
        // now and forever after.
        for (const ObjectId earlier : retired) {
            JET_CHECK(table.Resolve(earlier) == nullptr);
        }

        retired.push_back(id);
        JET_CHECK(table.Destroy(id));
        table.Control().FlushPendingDestroy();
        JET_CHECK(table.Resolve(id) == nullptr);
    }

    JET_CHECK(static_cast<int>(retired.size()) == kCycles);
    for (const ObjectId earlier : retired) {
        JET_CHECK(table.Resolve(earlier) == nullptr);
    }
    // The leak guard: everything created was destroyed, so nothing is alive.
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(tally.live == 0);
    JET_CHECK(tally.constructed == kCycles);
    JET_CHECK(tally.destroyed == kCycles);
}

JET_TEST("Destroying an invalid, released, or foreign identity reports failure and mutates "
         "nothing (FR-009)") {
    ObjectTable table;
    ObjectTable other;
    CountedObject::Tally tally;
    CountedObject::Tally otherTally;

    const ObjectId live = CreateCounted(table, tally, 1);
    const ObjectId released = CreateCounted(table, tally, 2);
    JET_CHECK(table.Destroy(released));
    table.Control().FlushPendingDestroy();

    const std::size_t aliveBefore = table.AliveCount();
    const std::size_t pendingBefore = table.PendingDestroyCount();
    const int destroyedBefore = tally.destroyed;

    JET_CHECK(!table.Destroy(ObjectId{}));
    JET_CHECK(!table.Destroy(released));
    JET_CHECK((!table.Destroy(ObjectId{live.domain, 9999, 1})));

    // An identity from a second table, naming a slot index this table has
    // never appended. See the cross-table test above for why the guarantee is
    // stated in terms of the slot rather than the table.
    // This table appended exactly two slots, so the third slot the second table
    // appends names storage that does not exist here at all.
    const ObjectId otherFirst = CreateCounted(other, otherTally, 3);
    const ObjectId otherSecond = CreateCounted(other, otherTally, 4);
    const ObjectId foreign = CreateCounted(other, otherTally, 5);
    JET_CHECK(foreign.index == 2);
    JET_CHECK(!table.Destroy(foreign));
    JET_CHECK(table.Resolve(foreign) == nullptr);
    JET_CHECK(other.Destroy(otherFirst));
    JET_CHECK(other.Destroy(otherSecond));
    JET_CHECK(other.Destroy(foreign));
    other.Control().FlushPendingDestroy();

    JET_CHECK(table.AliveCount() == aliveBefore);
    JET_CHECK(table.PendingDestroyCount() == pendingBefore);
    JET_CHECK(tally.destroyed == destroyedBefore);
    JET_CHECK(table.Resolve(live) != nullptr);
}

JET_TEST("A slot whose occupancy counter saturates is retired, never reused (research R5)") {
    ObjectTable table;
    CountedObject::Tally tally;

    // Saturation cannot be reached by running 2^32 releases, so the slot is
    // placed at the threshold directly and then driven over it by the ordinary
    // release path. What is verified is the release path's behaviour, not the
    // placement.
    const ObjectId first = CreateCounted(table, tally, 1);
    JET_CHECK(first.index == 0);
    JET_CHECK(table.Destroy(first));
    table.Control().FlushPendingDestroy();
    JET_CHECK(ObjectTableTestAccess::FreeSlotCount(table) == 1);

    ObjectTableTestAccess::ForceSlotGeneration(table, 0,
                                               ObjectTableTestAccess::RetirementGeneration());
    const ObjectId saturated = CreateCounted(table, tally, 2);
    JET_CHECK(saturated.index == 0);
    JET_CHECK(saturated.generation == ObjectTableTestAccess::RetirementGeneration());

    JET_CHECK(table.Destroy(saturated));
    table.Control().FlushPendingDestroy();
    // Retired: the slot did not go back on the free list, so its index can
    // never be issued again and its identity can never be revalidated.
    JET_CHECK(ObjectTableTestAccess::FreeSlotCount(table) == 0);
    JET_CHECK(table.Resolve(saturated) == nullptr);

    const ObjectId afterRetirement = CreateCounted(table, tally, 3);
    JET_CHECK(afterRetirement.index != 0);
    JET_CHECK(afterRetirement.index == 1);
    JET_CHECK(ObjectTableTestAccess::SlotCount(table) == 2);

    JET_CHECK(table.Destroy(afterRetirement));
    table.Control().FlushPendingDestroy();
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(tally.live == 0);
}

// ---------------------------------------------------------------------------
// US2 -- destruction happens at one predictable moment.
// ---------------------------------------------------------------------------

JET_TEST("Destruction is a request: the object stays alive and resolvable until the flush "
         "(FR-008, FR-012)") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = CreateCounted(table, tally, 1);
    JET_CHECK(table.Destroy(id));

    // Between the request and the flush the object is unchanged in every way a
    // caller can see. This is the property that lets gameplay destroy something
    // mid-frame without anything else in the frame tripping over the hole.
    JET_CHECK(table.Resolve(id) != nullptr);
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(table.PendingDestroyCount() == 1);
    JET_CHECK(tally.live == 1);
    JET_CHECK(tally.destroyed == 0);

    table.Control().FlushPendingDestroy();

    JET_CHECK(table.Resolve(id) == nullptr);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(table.PendingDestroyCount() == 0);
    JET_CHECK(tally.live == 0);
    JET_CHECK(tally.destroyed == 1);
}

JET_TEST("A repeated destruction request reports success, queues once, and destroys once") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = CreateCounted(table, tally, 1);
    JET_CHECK(table.Destroy(id));
    JET_CHECK(table.PendingDestroyCount() == 1);
    // Already scheduled: the destruction is and remains queued, so a repeat is
    // a safe no-op that still reports success rather than a rejection.
    JET_CHECK(table.Destroy(id));
    JET_CHECK(table.Destroy(id));
    JET_CHECK(table.PendingDestroyCount() == 1);

    table.Control().FlushPendingDestroy();
    // The destructor counter is what proves it, not the count: a slot queued
    // three times would have been released three times.
    JET_CHECK(tally.destroyed == 1);
    JET_CHECK(table.AliveCount() == 0);
}

JET_TEST("An object whose destructor destroys another leaves both gone after a single flush "
         "(research R4)") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId target = CreateCounted(table, tally, 2);
    const ObjectId destroyer = table.Create<DestroyerObject>();
    auto* destroyerObject =
        JetEngine::ObjectRuntime::Cast<DestroyerObject>(table.Resolve(destroyer));
    JET_CHECK(destroyerObject != nullptr);
    destroyerObject->Attach(tally, 1);
    destroyerObject->AimAt(table, target);
    JET_CHECK(table.AliveCount() == 2);

    JET_CHECK(table.Destroy(destroyer));
    // One flush. The request the destructor appends is serviced by the walk
    // that is already running, because the walk is by index and re-reads the
    // queue length -- a range-for would have missed it and left the target
    // alive for another frame.
    table.Control().FlushPendingDestroy();

    JET_CHECK(table.Resolve(destroyer) == nullptr);
    JET_CHECK(table.Resolve(target) == nullptr);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(table.PendingDestroyCount() == 0);
    JET_CHECK(tally.destroyed == 2);
    JET_CHECK(tally.live == 0);
}

JET_TEST("A destructor-issued request is serviced even when it is chained several deep") {
    ObjectTable table;
    CountedObject::Tally tally;

    // A chain of five: each one's destructor destroys the next. A flush that
    // serviced only what was queued when it started would leave four alive.
    constexpr int kChainLength = 5;
    ObjectId ids[kChainLength]{};
    for (int index = kChainLength - 1; index >= 0; --index) {
        ids[index] = table.Create<DestroyerObject>();
        auto* object = JetEngine::ObjectRuntime::Cast<DestroyerObject>(table.Resolve(ids[index]));
        JET_CHECK(object != nullptr);
        object->Attach(tally, index);
        if (index + 1 < kChainLength) {
            object->AimAt(table, ids[index + 1]);
        }
    }
    JET_CHECK(table.AliveCount() == kChainLength);

    JET_CHECK(table.Destroy(ids[0]));
    table.Control().FlushPendingDestroy();

    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(table.PendingDestroyCount() == 0);
    JET_CHECK(tally.destroyed == kChainLength);
    for (const ObjectId id : ids) {
        JET_CHECK(table.Resolve(id) == nullptr);
    }
}
