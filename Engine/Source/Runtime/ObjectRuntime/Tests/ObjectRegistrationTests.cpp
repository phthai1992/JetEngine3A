// Object.h first and alone, so this file also proves that header is
// includable on its own without a companion.
#include "Object.h"

#include "ObjectTable.h"
#include "ClassRegistry.h"
#include "ObjectTestTypes.h"
#include "TestFramework.h"

#include <cstddef>

namespace {

using JetEngine::ObjectRuntime::Cast;
using JetEngine::ObjectRuntime::ObjectId;
using JetEngine::ObjectRuntime::ObjectTable;
using JetEngine::ObjectRuntime::Tests::CountedObject;
using JetEngine::ObjectRuntime::Tests::SpawnerObject;
int gAdmissionFactoryCalls = 0;
JetEngine::ObjectRuntime::Object* AdmissionFactory() {
    ++gAdmissionFactoryCalls;
    return new CountedObject;
}

} // namespace

JET_TEST("Foreign table registration rejects without changing instance identity or counts") {
    CountedObject external;
    ObjectTable owner;
    ObjectTable foreign;
    const ObjectId id = owner.Control().Register(external);
    JET_CHECK(id.IsValid());
    const auto duplicate = foreign.Control().Register(external);
    const bool rejected = !duplicate.IsValid();
    // Restore the old implementation's accidental registration before assertions,
    // so failing-before evidence never leaves a dangling external registration.
    if (duplicate.IsValid()) {
        foreign.Control().Unregister(duplicate);
    }
    JET_CHECK(rejected);
    JET_CHECK(external.Id() == id);
    JET_CHECK(owner.Resolve(id) == &external);
    JET_CHECK(owner.AliveCount() == 1);
    JET_CHECK(foreign.AliveCount() == 0);
    JET_CHECK(owner.Control().Unregister(id));
}

JET_TEST("Register rejects an instance owned by another table") {
    ObjectTable owner;
    ObjectTable foreign;
    const ObjectId id = owner.Create<CountedObject>();
    auto* instance = owner.Resolve(id);
    const auto duplicate = foreign.Control().Register(*instance);
    const bool rejected = !duplicate.IsValid();
    if (duplicate.IsValid()) {
        foreign.Control().Unregister(duplicate);
    }
    JET_CHECK(rejected);
    JET_CHECK(instance->Id() == id);
    JET_CHECK(foreign.AliveCount() == 0);
}

// ---------------------------------------------------------------------------
// US2 -- registered mode: the table names and types what someone else owns.
// ---------------------------------------------------------------------------

JET_TEST("A stack-allocated object registers, resolves, and reports its class (FR-007)") {
    ObjectTable table;
    CountedObject::Tally tally;
    CountedObject owned;
    owned.Attach(tally, 1);

    // Before registration the instance has no identity: an object learns its
    // identity from a table, and this one has not met one yet.
    JET_CHECK(!owned.Id().IsValid());

    const ObjectId id = table.Control().Register(owned);
    JET_CHECK(id.IsValid());
    JET_CHECK(owned.Id() == id);
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(table.Resolve(id) == &owned);
    JET_CHECK(&table.Resolve(id)->GetClass() == &CountedObject::StaticClass());

    // The table stored a non-owning pointer: nothing was copied, and the tally
    // has seen exactly one construction.
    JET_CHECK(tally.constructed == 1);
    JET_CHECK(tally.live == 1);

    JET_CHECK(table.Control().Unregister(id));
    JET_CHECK(tally.destroyed == 0);
}

JET_TEST("Unregister takes effect at once, with no flush in between (FR-010)") {
    ObjectTable table;
    CountedObject::Tally tally;
    CountedObject owned;
    owned.Attach(tally, 1);

    const ObjectId id = table.Control().Register(owned);
    JET_CHECK(table.Resolve(id) != nullptr);

    JET_CHECK(table.Control().Unregister(id));
    // Immediately, on the very next resolution -- unlike an owned Destroy,
    // which leaves the object resolvable until the flush. The difference is the
    // whole point: the owner is about to destroy the instance, and a table
    // holding a pointer to it for the rest of the frame would be holding a
    // pointer to freed memory.
    JET_CHECK(table.Resolve(id) == nullptr);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(table.PendingDestroyCount() == 0);
    // The instance itself is untouched: the table never owned it.
    JET_CHECK(tally.live == 1);
    JET_CHECK(tally.destroyed == 0);
    // And it no longer claims an identity it does not have.
    JET_CHECK(!owned.Id().IsValid());

    // A second unregister is a rejection, not a second release.
    JET_CHECK(!table.Control().Unregister(id));
}

JET_TEST("Registering the same instance twice returns the invalid identity") {
    ObjectTable table;
    CountedObject::Tally tally;
    CountedObject owned;
    owned.Attach(tally, 1);

    const ObjectId first = table.Control().Register(owned);
    JET_CHECK(first.IsValid());
    // One instance, one identity. A second identity for the same instance would
    // let two references to the same object disagree about whether it is alive.
    const ObjectId second = table.Control().Register(owned);
    JET_CHECK(!second.IsValid());
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(owned.Id() == first);

    // After unregistering, the same instance may be registered again -- it is a
    // fresh registration of a live instance, not a duplicate of a standing one.
    JET_CHECK(table.Control().Unregister(first));
    const ObjectId third = table.Control().Register(owned);
    JET_CHECK(third.IsValid());
    JET_CHECK(third != first);
    JET_CHECK(table.Control().Unregister(third));
}

JET_TEST("The correct order -- unregister, then destroy -- leaves the table with nothing "
         "resolvable (contract C6)") {
    ObjectTable table;
    CountedObject::Tally tally;
    ObjectId id{};
    {
        CountedObject owned;
        owned.Attach(tally, 1);
        id = table.Control().Register(owned);
        JET_CHECK(table.Resolve(id) != nullptr);
        // The obligation contract C6 places on the caller, in the order it
        // places it: unregister first, and only then let the instance go. The
        // table cannot detect the reverse order, which is exactly why the
        // obligation is stated rather than checked.
        JET_CHECK(table.Control().Unregister(id));
    }
    JET_CHECK(table.Resolve(id) == nullptr);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(tally.live == 0);
    JET_CHECK(tally.destroyed == 1);
}

JET_TEST("Destroy rejects a registered identity: the table releases only what it owns") {
    ObjectTable table;
    CountedObject::Tally tally;
    CountedObject owned;
    owned.Attach(tally, 1);

    const ObjectId id = table.Control().Register(owned);
    // Deferred destruction would mean the table destroying an instance it does
    // not own. Unregister is the only release for a registered slot.
    JET_CHECK(!table.Destroy(id));
    JET_CHECK(table.PendingDestroyCount() == 0);
    JET_CHECK(table.Resolve(id) != nullptr);
    JET_CHECK(tally.destroyed == 0);

    {
        auto safePoint = table.Control().OpenApplyScope();
        JET_CHECK(!table.Control().DestroyImmediate(id));
    }
    JET_CHECK(table.Resolve(id) != nullptr);
    JET_CHECK(tally.destroyed == 0);

    JET_CHECK(table.Control().Unregister(id));
}

// ---------------------------------------------------------------------------
// US2 -- the safe-point rule.
// ---------------------------------------------------------------------------

JET_TEST("DestroyImmediate inside an open safe point destroys at once (FR-011)") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = table.Create<CountedObject>();
    Cast<CountedObject>(table.Resolve(id))->Attach(tally, 1);
    JET_CHECK(table.AliveCount() == 1);

    {
        auto safePoint = table.Control().OpenApplyScope();
        JET_CHECK(table.SafePointOpen());
        JET_CHECK(table.Control().DestroyImmediate(id));
        // At once, inside the scope -- no flush, and the identity is rejected
        // from this moment.
        JET_CHECK(table.Resolve(id) == nullptr);
        JET_CHECK(table.AliveCount() == 0);
        JET_CHECK(tally.destroyed == 1);
    }
    JET_CHECK(!table.SafePointOpen());
}

JET_TEST("DestroyImmediate with no safe point open is rejected (contract C5)") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = table.Create<CountedObject>();
    Cast<CountedObject>(table.Resolve(id))->Attach(tally, 1);

    JET_CHECK(!table.SafePointOpen());
    // This is the test that keeps C5 from being decorative. The table cannot
    // check that nothing is traversing storage; it can check that nobody has
    // claimed it, and it refuses rather than corrupting state. Reported rather
    // than asserted, so the rule holds in every configuration and not only
    // where assertions are compiled in.
    JET_CHECK(!table.Control().DestroyImmediate(id));
    JET_CHECK(table.Resolve(id) != nullptr);
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(tally.destroyed == 0);

    // Scopes nest: the rule is "at least one open", so an inner scope closing
    // does not end an outer one.
    {
        auto outer = table.Control().OpenApplyScope();
        {
            auto inner = table.Control().OpenApplyScope();
            JET_CHECK(table.SafePointOpen());
        }
        JET_CHECK(table.SafePointOpen());
        JET_CHECK(table.Control().DestroyImmediate(id));
    }
    JET_CHECK(!table.SafePointOpen());
    JET_CHECK(tally.destroyed == 1);
}

JET_TEST("DestroyImmediate of an object already pending destruction leaves the flush clean") {
    ObjectTable table;
    CountedObject::Tally tally;

    const ObjectId id = table.Create<CountedObject>();
    Cast<CountedObject>(table.Resolve(id))->Attach(tally, 1);
    JET_CHECK(table.Destroy(id));
    JET_CHECK(table.PendingDestroyCount() == 1);

    {
        auto safePoint = table.Control().OpenApplyScope();
        JET_CHECK(table.Control().DestroyImmediate(id));
    }
    JET_CHECK(table.PendingDestroyCount() == 0);
    JET_CHECK(tally.destroyed == 1);

    // The stale queue entry must not release a later occupancy of that slot.
    const ObjectId reused = table.Create<CountedObject>();
    Cast<CountedObject>(table.Resolve(reused))->Attach(tally, 2);
    JET_CHECK(reused.index == id.index);
    table.Control().FlushPendingDestroy();
    JET_CHECK(table.Resolve(reused) != nullptr);
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(tally.destroyed == 1);
}

// ---------------------------------------------------------------------------
// US2 -- teardown (FR-014).
// ---------------------------------------------------------------------------

JET_TEST("Teardown destroys remaining owned objects in reverse creation order, leaves "
         "registered entries alone, and makes the outstanding count observable") {
    CountedObject::Tally tally;
    CountedObject external;
    external.Attach(tally, 99);

    {
        ObjectTable table;
        for (int label = 1; label <= 4; ++label) {
            const ObjectId id = table.Create<CountedObject>();
            Cast<CountedObject>(table.Resolve(id))->Attach(tally, label);
        }
        const ObjectId registered = table.Control().Register(external);
        JET_CHECK(registered.IsValid());

        // Deliberately no destroy and no flush: this is the leak case, and the
        // outstanding count is observable right up to the moment teardown
        // begins. Five alive -- four owned and one registered.
        JET_CHECK(table.AliveCount() == 5);
        JET_CHECK(tally.live == 5);
    }

    // Reverse creation order: the object created last is destroyed first, so an
    // object holding identities issued before it goes away before they do.
    JET_CHECK(tally.destroyed == 4);
    JET_CHECK(tally.destructionOrderCount == 4);
    JET_CHECK(tally.destructionOrder[0] == 4);
    JET_CHECK(tally.destructionOrder[1] == 3);
    JET_CHECK(tally.destructionOrder[2] == 2);
    JET_CHECK(tally.destructionOrder[3] == 1);

    // The registered instance is untouched: the table never owned it, and it
    // outlives the table exactly as its own owner intended.
    JET_CHECK(tally.live == 1);
    JET_CHECK(external.Label() == 99);
    // It still carries the identity that registration gave it, and that
    // identity now names a table which no longer exists. Nothing can resolve
    // it, because resolution needs a table to ask. This is the concrete reason
    // contract C6 puts the obligation on the caller: unregister before letting
    // either side go, and neither is left holding a claim on the other.
    JET_CHECK(!external.Id().IsValid());
}

JET_TEST("Teardown rejects destructor creation before constructing a replacement") {
    CountedObject::Tally tally;
    {
        ObjectTable table;
        const auto id = table.Create<SpawnerObject>();
        auto* spawner = Cast<SpawnerObject>(table.Resolve(id));
        spawner->Attach(tally, 1);
        spawner->SpawnFrom(table, 4);
    }
    JET_CHECK(tally.constructed == 1);
    JET_CHECK(tally.destroyed == 1);
    JET_CHECK(tally.live == 0);
}

JET_TEST("Apply and close scopes reject admission before constructor and factory side effects") {
    struct Effect final : JetEngine::ObjectRuntime::Object {
        explicit Effect(int& calls) {
            ++calls;
        }
    };
    ObjectTable table;
    int calls = 0;
    JetEngine::ObjectRuntime::ClassRegistry registry;
    const JetEngine::ObjectRuntime::ClassInfo info{"AdmissionProbe", nullptr, sizeof(CountedObject),
                                                   &AdmissionFactory};
    JET_CHECK(registry.Register(info));
    gAdmissionFactoryCalls = 0;
    {
        auto scope = table.Control().OpenApplyScope();
        JET_CHECK(scope.IsActive());
        JET_CHECK(!table.Access().Create<Effect>(calls).IsValid());
        JET_CHECK(calls == 0);
        JET_CHECK(!table.Access().CreateByName(registry, "AdmissionProbe").IsValid());
        JET_CHECK(gAdmissionFactoryCalls == 0);
        CountedObject external;
        JET_CHECK(!table.Control().Register(external).IsValid());
        auto nested = table.Control().OpenCloseScope();
        JET_CHECK(!nested.IsActive());
    }
    JET_CHECK(table.Access().Create<Effect>(calls).IsValid());
    JET_CHECK(calls == 1);
    table.Control().BeginShutdown();
    JET_CHECK(!table.Access().Create<Effect>(calls).IsValid());
    JET_CHECK(calls == 1);
    table.Control().DestroyAll();
    JET_CHECK(table.AliveCount() == 0);
}

JET_TEST("A close capability cannot release a foreign-store identity or survive expiry") {
    ObjectTable first;
    ObjectTable second;
    const auto a = first.Create<CountedObject>();
    const auto b = second.Create<CountedObject>();
    JetEngine::ObjectRuntime::ObjectCloseAccess copy;
    {
        auto scope = first.Control().OpenCloseScope();
        copy = scope.CloseAccess();
        JET_CHECK(copy.IsActive());
        JET_CHECK(!copy.DestroyImmediate(b));
        scope.ExpireCloseAccess();
        JET_CHECK(!copy.DestroyImmediate(a));
    }
    auto later = first.Control().OpenCloseScope();
    JET_CHECK(!copy.IsActive());
    JET_CHECK(!copy.DestroyImmediate(a));
    JET_CHECK(later.CloseAccess().DestroyImmediate(a));
    JET_CHECK(second.Resolve(b) != nullptr);
}

JET_TEST(
    "Owner shutdown clears leftover registration bindings without destroying external memory") {
    CountedObject external;
    ObjectTable table;
    const auto id = table.Control().Register(external);
    JET_CHECK(id.IsValid());
    JET_CHECK(table.Control().RegisteredCount() == 1);
    table.Control().BeginShutdown();
    table.Control().CloseRegistrations();
    JET_CHECK(table.Control().RegisteredCount() == 0);
    JET_CHECK(table.AliveCount() == 0);
    JET_CHECK(!external.Id().IsValid());
    JET_CHECK(table.Resolve(id) == nullptr);
    table.Control().CloseRegistrations();
    JET_CHECK(table.Control().RegisteredCount() == 0);
}
