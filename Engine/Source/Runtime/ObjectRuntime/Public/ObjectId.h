#pragma once

#include <cstdint>

namespace JetEngine::ObjectRuntime {

// Names at most one object in one ObjectTable. Observation only: an identity
// keeps nothing alive, and copying one affects no object. Holding one past its
// object's release is safe and detectable -- resolution reports null and every
// operation rejects it without observing or mutating the storage it names
// (ADR-0011 stage 1).
//
// The generation is which *occupancy* of the slot this identity was issued for.
// A freshly appended slot starts at 1 and only release advances it, so every
// identity issued for a previous occupancy is permanently rejectable. A
// default-constructed value carries generation 0 and is the invalid identity,
// matching EntityId's convention so the two handles read the same way.
//
// Unlike EntityId this carries no world tag, because a session holds exactly
// one table and its slot indices are already unambiguous; EntityId needs a tag
// only because every World numbers its slots from zero independently.
//
// The consequence is worth stating rather than leaving to be discovered: with
// no tag, an identity presented to a *different* table is rejected exactly when
// that table has no live occupancy under the same {index, generation} -- which
// is every case reachable in a session, because a session has one table. Two
// tables exist together only inside a test, and a test that deliberately hands
// one table's identity to another at the same slot and occupancy gets an
// answer. Widening the handle to close that is an ADR-0011 decision, not an
// implementation choice.
//
// Neither half identifies anything on its own: an index alone names a slot that
// is reused from a free list, and a generation alone names an occupancy of no
// particular slot.
struct ObjectId final {
    std::uint32_t index = 0;      // slot position in the issuing table
    std::uint32_t generation = 0; // 0 => invalid; live occupancies are >= 1

    [[nodiscard]] constexpr bool IsValid() const noexcept { return generation != 0; }

    friend constexpr bool operator==(ObjectId lhs, ObjectId rhs) noexcept {
        return lhs.index == rhs.index && lhs.generation == rhs.generation;
    }
    friend constexpr bool operator!=(ObjectId lhs, ObjectId rhs) noexcept { return !(lhs == rhs); }
};

} // namespace JetEngine::ObjectRuntime
