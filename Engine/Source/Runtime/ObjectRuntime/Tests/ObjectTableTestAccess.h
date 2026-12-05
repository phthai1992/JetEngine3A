#pragma once

#include "ObjectTable.h"

namespace JetEngine::ObjectRuntime {

// Test-only access to the table's slot-retirement threshold. See the friend
// declaration and comment on ObjectTable.
//
// The threshold exists so that a slot whose occupancy counter has saturated is
// retired instead of wrapping, which would revalidate every identity ever
// issued for that slot in one step. Reaching it honestly would mean running
// 2^32 releases of one slot, so the behaviour would be documented and never
// executed. This access point lets a test place a slot at the threshold
// directly and then drive the ordinary release path over it, so the retirement
// is verified rather than merely asserted in a comment (research R5).
//
// Production code never reaches these; nothing outside ObjectRuntime/Tests
// includes this header.
struct ObjectTableTestAccess final {
    static std::uint64_t IssueIsolatedDomain(std::atomic<std::uint64_t>& model) noexcept {
        return Detail::ObjectLifecycleAttorney::IssueDomain(model);
    }
    [[nodiscard]] static constexpr std::uint32_t RetirementGeneration() noexcept {
        return Detail::ObjectLifecycleAttorney::RetirementGeneration();
    }

    static void ForceSlotGeneration(ObjectTable& table, std::uint32_t index,
                                    std::uint32_t generation) noexcept {
        Detail::ObjectLifecycleAttorney::ForceSlotGeneration(table, index, generation);
    }

    [[nodiscard]] static std::size_t FreeSlotCount(const ObjectTable& table) noexcept {
        return Detail::ObjectLifecycleAttorney::FreeSlotCount(table);
    }

    [[nodiscard]] static std::size_t SlotCount(const ObjectTable& table) noexcept {
        return Detail::ObjectLifecycleAttorney::SlotCount(table);
    }
};

} // namespace JetEngine::ObjectRuntime
