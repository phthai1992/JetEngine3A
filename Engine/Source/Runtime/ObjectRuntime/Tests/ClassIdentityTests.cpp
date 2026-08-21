#include "ClassInfo.h"

#include "ObjectTable.h"
#include "ObjectTestTypes.h"
#include "TestFramework.h"

#include <string_view>

namespace {

using JetEngine::ObjectRuntime::Cast;
using JetEngine::ObjectRuntime::ClassInfo;
using JetEngine::ObjectRuntime::IsA;
using JetEngine::ObjectRuntime::Object;
using JetEngine::ObjectRuntime::ObjectId;
using JetEngine::ObjectRuntime::ObjectTable;
using JetEngine::ObjectRuntime::Tests::BaseThing;
using JetEngine::ObjectRuntime::Tests::LeafThing;
using JetEngine::ObjectRuntime::Tests::MiddleThing;
using JetEngine::ObjectRuntime::Tests::OtherBranchThing;

// The hierarchy under test:
//
//   Object
//     +-- BaseThing
//           +-- MiddleThing
//           |     +-- LeafThing
//           +-- OtherBranchThing        (the unrelated branch)
//
// Three levels below Object plus one sibling branch, which is the smallest
// shape in which "is a" and "is not a" can both be wrong in interesting ways.

} // namespace

// ---------------------------------------------------------------------------
// US4 -- code can ask what a reference is.
// ---------------------------------------------------------------------------

JET_TEST("An object is its own class, its parent, and its grandparent (FR-016)") {
    ObjectTable table;
    const ObjectId id = table.Create<LeafThing>();
    const Object* leaf = table.Resolve(id);
    JET_CHECK(leaf != nullptr);

    JET_CHECK(IsA<LeafThing>(*leaf));
    JET_CHECK(IsA<MiddleThing>(*leaf));
    JET_CHECK(IsA<BaseThing>(*leaf));
    // The chain terminates at the root, and everything is an Object.
    JET_CHECK(IsA<Object>(*leaf));
}

JET_TEST("A base instance is not a derived class (FR-016)") {
    ObjectTable table;
    const ObjectId baseId = table.Create<BaseThing>();
    const ObjectId middleId = table.Create<MiddleThing>();
    const Object* base = table.Resolve(baseId);
    const Object* middle = table.Resolve(middleId);
    JET_CHECK(base != nullptr);
    JET_CHECK(middle != nullptr);

    // Downward is not a relationship: a BaseThing is not a MiddleThing, however
    // convenient that would sometimes be.
    JET_CHECK(!IsA<MiddleThing>(*base));
    JET_CHECK(!IsA<LeafThing>(*base));
    JET_CHECK(!IsA<LeafThing>(*middle));
    JET_CHECK(IsA<BaseThing>(*middle));
}

JET_TEST("An object is not a class from a sibling branch, in either direction (FR-016)") {
    ObjectTable table;
    const ObjectId leafId = table.Create<LeafThing>();
    const ObjectId branchId = table.Create<OtherBranchThing>();
    const Object* leaf = table.Resolve(leafId);
    const Object* branch = table.Resolve(branchId);
    JET_CHECK(leaf != nullptr);
    JET_CHECK(branch != nullptr);

    JET_CHECK(!IsA<OtherBranchThing>(*leaf));
    JET_CHECK(!IsA<MiddleThing>(*branch));
    JET_CHECK(!IsA<LeafThing>(*branch));
    // They do share the ancestor they actually share, and no more.
    JET_CHECK(IsA<BaseThing>(*leaf));
    JET_CHECK(IsA<BaseThing>(*branch));
}

JET_TEST("Cast to an unrelated class yields null, never a wrongly-typed pointer (FR-017)") {
    ObjectTable table;
    const ObjectId leafId = table.Create<LeafThing>();
    Object* leaf = table.Resolve(leafId);
    JET_CHECK(leaf != nullptr);

    // Upward conversions hold and produce the same object.
    JET_CHECK(Cast<LeafThing>(leaf) != nullptr);
    JET_CHECK(static_cast<Object*>(Cast<MiddleThing>(leaf)) == leaf);
    JET_CHECK(static_cast<Object*>(Cast<BaseThing>(leaf)) == leaf);

    // A conversion that does not hold yields nothing rather than an invalid
    // object -- the failure a C-style cast would have hidden until first use.
    JET_CHECK(Cast<OtherBranchThing>(leaf) == nullptr);

    const ObjectId branchId = table.Create<OtherBranchThing>();
    const Object* branch = table.Resolve(branchId);
    JET_CHECK(Cast<LeafThing>(branch) == nullptr);
    JET_CHECK(Cast<MiddleThing>(branch) == nullptr);
    // The const overload preserves constness and answers the same question.
    JET_CHECK(Cast<BaseThing>(branch) != nullptr);

    // A null input is a null output, not a crash: resolution already returns
    // null for a stale identity, and casting that must stay safe.
    JET_CHECK(Cast<LeafThing>(static_cast<Object*>(nullptr)) == nullptr);
    JET_CHECK(Cast<LeafThing>(static_cast<const Object*>(nullptr)) == nullptr);
}

JET_TEST("Every class reports its registered name and its parent chain terminates at the root "
         "(FR-015)") {
    JET_CHECK(LeafThing::StaticClass().name == std::string_view("LeafThing"));
    JET_CHECK(MiddleThing::StaticClass().name == std::string_view("MiddleThing"));
    JET_CHECK(BaseThing::StaticClass().name == std::string_view("BaseThing"));
    JET_CHECK(Object::StaticClass().name == std::string_view("Object"));

    // Class identity is by address, which is what the walk compares.
    JET_CHECK(LeafThing::StaticClass().parent == &MiddleThing::StaticClass());
    JET_CHECK(MiddleThing::StaticClass().parent == &BaseThing::StaticClass());
    JET_CHECK(BaseThing::StaticClass().parent == &Object::StaticClass());
    JET_CHECK(Object::StaticClass().parent == nullptr);

    // Walking it explicitly: four links, and then the root.
    int depth = 0;
    for (const ClassInfo* info = &LeafThing::StaticClass(); info != nullptr; info = info->parent) {
        ++depth;
        JET_CHECK(info->name != nullptr);
        JET_CHECK(info->size > 0);
    }
    JET_CHECK(depth == 4);

    // `Super` names the parent the macro was given, so there is one source of
    // truth for the link rather than two that can disagree.
    JET_CHECK(&LeafThing::Super::StaticClass() == &MiddleThing::StaticClass());
    JET_CHECK(&MiddleThing::Super::StaticClass() == &BaseThing::StaticClass());
}

JET_TEST("An object reports its class through the table, without the caller knowing its type") {
    ObjectTable table;
    const ObjectId leafId = table.Create<LeafThing>();
    const ObjectId branchId = table.Create<OtherBranchThing>();

    // What a caller holding only an identity can find out: what kind of thing
    // it is, before deciding whether it can act on it. An entity identity
    // cannot answer this, which is one of the two gaps this tier exists to fill.
    const Object* first = table.Resolve(leafId);
    const Object* second = table.Resolve(branchId);
    JET_CHECK(&first->GetClass() == &LeafThing::StaticClass());
    JET_CHECK(&second->GetClass() == &OtherBranchThing::StaticClass());
    JET_CHECK(first->GetClass().name == std::string_view("LeafThing"));
    JET_CHECK(first->GetClass().size == sizeof(LeafThing));
}
