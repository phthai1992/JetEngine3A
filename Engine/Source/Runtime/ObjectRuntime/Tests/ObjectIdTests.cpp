// ObjectId is included first and alone, so this file also proves the header is
// includable on its own without a companion (FR-025's "each on its own" half).
#include "ObjectId.h"

#include "TestFramework.h"
#include "ObjectTable.h"
#include "ObjectTableTestAccess.h"
#include <new>
#include <thread>
#include <unordered_set>
#include <vector>

#include <cstdint>
#include <type_traits>

namespace {

using JetEngine::ObjectRuntime::ObjectId;
struct DomainProbeObject final : JetEngine::ObjectRuntime::Object {};

JET_TEST("Foreign identities never resolve matching live index and generation") {
    JetEngine::ObjectRuntime::ObjectTable first;
    JetEngine::ObjectRuntime::ObjectTable second;
    const auto a = first.Create<DomainProbeObject>();
    const auto b = second.Create<DomainProbeObject>();
    JET_CHECK(a.index == b.index && a.generation == b.generation);
    JET_CHECK(first.Resolve(b) == nullptr);
    JET_CHECK(second.Resolve(a) == nullptr);
    JET_CHECK(!second.Destroy(a));
}

JET_TEST("Same-address table reconstruction never revives an earlier identity") {
    using Table = JetEngine::ObjectRuntime::ObjectTable;
    alignas(Table) unsigned char storage[sizeof(Table)];
    auto* first = new (storage) Table;
    const auto old = first->Create<DomainProbeObject>();
    first->~Table();
    auto* replacement = new (storage) Table;
    const auto fresh = replacement->Create<DomainProbeObject>();
    const bool rejected = replacement->Resolve(old) == nullptr;
    replacement->~Table();
    JET_CHECK(old.index == fresh.index && old.generation == fresh.generation);
    JET_CHECK(rejected);
}

// FR-001: the identity is a value with no lifetime of its own. A handle that
// grew a destructor, a pointer, or an ordering would stop being
// observation-only, and copying one would start affecting an object.
static_assert(sizeof(ObjectId) == 16);
static_assert(std::is_trivially_copyable_v<ObjectId>);
static_assert(std::is_trivially_destructible_v<ObjectId>);
static_assert(std::is_standard_layout_v<ObjectId>);
static_assert(std::is_same_v<decltype(ObjectId::index), std::uint32_t>);
static_assert(std::is_same_v<decltype(ObjectId::generation), std::uint32_t>);
static_assert(std::is_same_v<decltype(ObjectId::domain), std::uint64_t>);
// Neither an implicit truth value nor an implicit number: a caller must ask
// IsValid(), so "it compiled" never stands in for "it is valid".
static_assert(!std::is_convertible_v<ObjectId, bool>);
static_assert(!std::is_convertible_v<ObjectId, std::uint32_t>);

// FR-002: the invalid identity is what a default-constructed value carries, and
// it is a compile-time fact rather than a runtime one.
static_assert(!ObjectId{}.IsValid());
static_assert(ObjectId{} == ObjectId{});

JET_TEST("A default-constructed identity is the invalid identity") {
    const ObjectId invalid;
    JET_CHECK(!invalid.IsValid());
    JET_CHECK(invalid.index == 0);
    JET_CHECK(invalid.generation == 0);
    JET_CHECK(invalid == ObjectId{});
}

JET_TEST("Generation zero is what makes an identity invalid, not the index") {
    // Slot 0 is an ordinary slot: index 0 with a live generation is valid, and
    // any index with generation 0 is not. Reading the index alone would get
    // this backwards.
    JET_CHECK((ObjectId{1, 0, 1}.IsValid()));
    JET_CHECK((!ObjectId{1, 7, 0}.IsValid()));
    JET_CHECK((!ObjectId{1, 0, 0}.IsValid()));
}

JET_TEST("Identities from distinct slots differ") {
    const ObjectId first{1, 0, 1};
    const ObjectId second{1, 1, 1};
    JET_CHECK(first != second);
    JET_CHECK(!(first == second));
}

JET_TEST("Identities for different occupancies of one slot differ") {
    // The same storage, two occupancies. This is the comparison that makes a
    // retained identity from an earlier occupancy rejectable rather than
    // accidentally equal to the current one.
    const ObjectId firstOccupancy{1, 4, 1};
    const ObjectId secondOccupancy{1, 4, 2};
    JET_CHECK(firstOccupancy.index == secondOccupancy.index);
    JET_CHECK(firstOccupancy != secondOccupancy);
}

JET_TEST("Equality compares both halves and copying an identity changes nothing") {
    const ObjectId original{1, 3, 9};
    ObjectId copy = original;
    JET_CHECK(copy == original);
    JET_CHECK((original == ObjectId{1, 3, 9}));

    copy.generation = 10;
    JET_CHECK(copy != original);
    // The copy is a value: mutating it left the original alone.
    JET_CHECK(original.generation == 9);
    copy = original;
    ++copy.domain;
    JET_CHECK(copy != original);
    std::unordered_set<ObjectId> ids{original, copy};
    JET_CHECK(ids.size() == 2);
}

JET_TEST("Domain issuance saturates in an isolated model without resetting real issuance") {
    std::atomic<std::uint64_t> isolated{UINT64_MAX - 1};
    using Access = JetEngine::ObjectRuntime::ObjectTableTestAccess;
    JET_CHECK(Access::IssueIsolatedDomain(isolated) == UINT64_MAX - 1);
    JET_CHECK(Access::IssueIsolatedDomain(isolated) == UINT64_MAX);
    JET_CHECK(Access::IssueIsolatedDomain(isolated) == 0);
    JET_CHECK(Access::IssueIsolatedDomain(isolated) == 0);
    JetEngine::ObjectRuntime::ObjectTable normal;
    JET_CHECK(normal.IsUsable());
}

JET_TEST("Concurrent independent tables receive unique domains") {
    constexpr int count = 32;
    std::uint64_t domains[count]{};
    std::vector<std::thread> workers;
    for (int index = 0; index < count; ++index) {
        workers.emplace_back([&, index] {
            JetEngine::ObjectRuntime::ObjectTable table;
            domains[index] = table.Domain();
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    std::unordered_set<std::uint64_t> unique(domains, domains + count);
    JET_CHECK(unique.size() == count);
    JET_CHECK(unique.count(0) == 0);
}

} // namespace
