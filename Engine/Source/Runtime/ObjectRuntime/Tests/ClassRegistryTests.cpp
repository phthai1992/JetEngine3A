#include "ClassRegistry.h"

#include "ObjectTable.h"
#include "ObjectTestTypes.h"
#include "TestFramework.h"

namespace {

using JetEngine::ObjectRuntime::ClassInfo;
using JetEngine::ObjectRuntime::ClassRegistry;
using JetEngine::ObjectRuntime::ObjectId;
using JetEngine::ObjectRuntime::ObjectTable;
using JetEngine::ObjectRuntime::Tests::BaseThing;
using JetEngine::ObjectRuntime::Tests::LeafThing;
using JetEngine::ObjectRuntime::Tests::MiddleThing;
using JetEngine::ObjectRuntime::Tests::OtherBranchThing;
using JetEngine::ObjectRuntime::Tests::UnconstructibleThing;

} // namespace

// ---------------------------------------------------------------------------
// US3 -- configuration names a type and the engine builds it.
// ---------------------------------------------------------------------------

JET_TEST("A registered name constructs an instance of that exact class (FR-019)") {
    ClassRegistry registry;
    ObjectTable table;

    JET_CHECK(registry.Register(LeafThing::StaticClass()));
    JET_CHECK(registry.Count() == 1);
    JET_CHECK(registry.Find("LeafThing") == &LeafThing::StaticClass());

    // A name as configuration would supply it -- a string, and nothing more.
    const ObjectId id = table.CreateByName(registry, "LeafThing");
    JET_CHECK(id.IsValid());

    const auto* object = table.Resolve(id);
    JET_CHECK(object != nullptr);
    // That exact class, not merely something assignable to it: a factory that
    // silently produced a base instance would still satisfy IsA.
    JET_CHECK(&object->GetClass() == &LeafThing::StaticClass());
    JET_CHECK(object->GetClass().name == std::string_view("LeafThing"));
    JET_CHECK(table.AliveCount() == 1);

    JET_CHECK(table.Destroy(id));
    table.Control().FlushPendingDestroy();
    JET_CHECK(table.AliveCount() == 0);
}

JET_TEST("Registering a second class under a standing name is rejected, not a silent "
         "replacement") {
    ClassRegistry registry;
    JET_CHECK(registry.Register(LeafThing::StaticClass()));

    // A different class asking for a name that is already answered. Silently
    // replacing would make which class a configuration string reaches depend on
    // registration order, which is invisible at the call site.
    static const ClassInfo impostor{"LeafThing", &BaseThing::StaticClass(), sizeof(BaseThing),
                                    nullptr};
    JET_CHECK(!registry.Register(impostor));
    JET_CHECK(registry.Count() == 1);
    JET_CHECK(registry.Find("LeafThing") == &LeafThing::StaticClass());

    // Registering the same class again under its own name is idempotent and
    // reports success, so a caller may register unconditionally.
    JET_CHECK(registry.Register(LeafThing::StaticClass()));
    JET_CHECK(registry.Count() == 1);
}

JET_TEST("An unregistered name returns the invalid identity and constructs nothing (FR-020)") {
    ClassRegistry registry;
    ObjectTable table;
    JET_CHECK(registry.Register(LeafThing::StaticClass()));

    // SC-004: a reported rejection, every time, with no crash and no partially
    // constructed object left behind.
    for (const char* missing : {"NotRegistered", "leafthing", "LeafThing ", "", "MiddleThing"}) {
        const ObjectId id = table.CreateByName(registry, missing);
        JET_CHECK(!id.IsValid());
        JET_CHECK(table.AliveCount() == 0);
        JET_CHECK(table.Resolve(id) == nullptr);
    }
}

JET_TEST("A class whose factory is null cannot be constructed by name, and fails the same way "
         "an unknown name does (FR-020)") {
    ClassRegistry registry;
    ObjectTable table;
    JET_CHECK(registry.Register(UnconstructibleThing::StaticClass()));

    // The class is found -- it is registered, and its identity is intact.
    JET_CHECK(registry.Find("UnconstructibleThing") == &UnconstructibleThing::StaticClass());
    JET_CHECK(UnconstructibleThing::StaticClass().create == nullptr);
    // A null factory is a normal state, not an error, and it produces exactly
    // the rejection an unknown name produces: the caller cannot tell them
    // apart, and neither made an object.
    const ObjectId id = table.CreateByName(registry, "UnconstructibleThing");
    JET_CHECK(!id.IsValid());
    JET_CHECK(table.AliveCount() == 0);

    // The same class still constructs perfectly well from code, which is the
    // point: the null factory withholds construction *by name*, nothing else.
    const ObjectId direct = table.Create<UnconstructibleThing>();
    JET_CHECK(direct.IsValid());
    JET_CHECK(table.AliveCount() == 1);
    JET_CHECK(table.Destroy(direct));
    table.Control().FlushPendingDestroy();
    JET_CHECK(table.AliveCount() == 0);
}

JET_TEST("A class with no name is rejected: it could never be found") {
    ClassRegistry registry;
    static const ClassInfo nameless{nullptr, &BaseThing::StaticClass(), sizeof(BaseThing),
                                    nullptr};
    static const ClassInfo empty{"", &BaseThing::StaticClass(), sizeof(BaseThing), nullptr};
    JET_CHECK(!registry.Register(nameless));
    JET_CHECK(!registry.Register(empty));
    JET_CHECK(registry.Count() == 0);
}

JET_TEST("Two registries and two tables hold different sets at the same time, with no shared or "
         "ambient state (research R6, FR-026, FR-027)") {
    // This is the property self-registration through a static initializer, and
    // a process-wide object array, would each have destroyed. Without it two
    // tests could not hold unrelated object graphs, and Constitution principle
    // VI's headless testability would rest on test ordering.
    ClassRegistry leafOnly;
    ClassRegistry branchOnly;
    JET_CHECK(leafOnly.Register(LeafThing::StaticClass()));
    JET_CHECK(branchOnly.Register(OtherBranchThing::StaticClass()));

    JET_CHECK(leafOnly.Count() == 1);
    JET_CHECK(branchOnly.Count() == 1);
    JET_CHECK(leafOnly.Find("LeafThing") != nullptr);
    JET_CHECK(leafOnly.Find("OtherBranchThing") == nullptr);
    JET_CHECK(branchOnly.Find("OtherBranchThing") != nullptr);
    JET_CHECK(branchOnly.Find("LeafThing") == nullptr);

    ObjectTable leftTable;
    ObjectTable rightTable;
    const ObjectId leaf = leftTable.CreateByName(leafOnly, "LeafThing");
    // The same table, asked through a registry that does not hold that class,
    // constructs nothing: what can be named is a property of the registry, not
    // of the table.
    JET_CHECK(!leftTable.CreateByName(branchOnly, "LeafThing").IsValid());
    const ObjectId branch = rightTable.CreateByName(branchOnly, "OtherBranchThing");
    JET_CHECK(leaf.IsValid());
    JET_CHECK(branch.IsValid());

    JET_CHECK(leftTable.AliveCount() == 1);
    JET_CHECK(rightTable.AliveCount() == 1);
    JET_CHECK(&leftTable.Resolve(leaf)->GetClass() == &LeafThing::StaticClass());
    JET_CHECK(&rightTable.Resolve(branch)->GetClass() == &OtherBranchThing::StaticClass());

    JET_CHECK(leftTable.Destroy(leaf));
    leftTable.Control().FlushPendingDestroy();
    // Flushing one table does not touch the other's objects.
    JET_CHECK(leftTable.AliveCount() == 0);
    JET_CHECK(rightTable.AliveCount() == 1);
    JET_CHECK(rightTable.Resolve(branch) != nullptr);

    JET_CHECK(rightTable.Destroy(branch));
    rightTable.Control().FlushPendingDestroy();
    JET_CHECK(rightTable.AliveCount() == 0);
}

JET_TEST("A registry keeps every registered class findable, and reports how many it holds") {
    ClassRegistry registry;
    JET_CHECK(registry.Count() == 0);
    JET_CHECK(registry.Find("BaseThing") == nullptr);

    JET_CHECK(registry.Register(BaseThing::StaticClass()));
    JET_CHECK(registry.Register(MiddleThing::StaticClass()));
    JET_CHECK(registry.Register(LeafThing::StaticClass()));
    JET_CHECK(registry.Count() == 3);

    JET_CHECK(registry.Find("BaseThing") == &BaseThing::StaticClass());
    JET_CHECK(registry.Find("MiddleThing") == &MiddleThing::StaticClass());
    JET_CHECK(registry.Find("LeafThing") == &LeafThing::StaticClass());
}
