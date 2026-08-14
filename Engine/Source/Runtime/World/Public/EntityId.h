#pragma once

#include <cstdint>

namespace JetEngine::World {

// Names one entity inside one World. Observation only: an identity keeps
// nothing alive, exactly like WorldId. Holding one past its entity's release is
// safe and detectable -- World::IsAlive reports false and every operation
// rejects it without observing or mutating storage (ADR-0008).
//
// The world tag is what makes a cross-world identity a checked rejection
// instead of an accidental hit (FR-003). Every World numbers slots from 0 and
// generations from 1, so {index, generation} alone would name a live entity in
// *both* Worlds -- precisely what happens when a game retains an identity
// across a world transition. The tag is the low 32 bits of the issuing World's
// WorldId, which is process-wide monotonic and never reused.
//
// A World must never be constructed with a WorldId whose low 32 bits are zero:
// it would stamp world = 0 into every identity it issues, making them all read
// as *invalid* rather than making operations reject -- a silent failure mode.
// World's constructor asserts this instead of handling it at runtime.
struct EntityId final {
    std::uint32_t world = 0;      // 0 => invalid; otherwise the issuing World's tag
    std::uint32_t index = 0;      // slot index inside that World's storage
    std::uint32_t generation = 0; // 0 => invalid; alive occupancies are >= 1

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return world != 0 && generation != 0;
    }

    friend constexpr bool operator==(EntityId lhs, EntityId rhs) noexcept {
        return lhs.world == rhs.world && lhs.index == rhs.index &&
               lhs.generation == rhs.generation;
    }
    friend constexpr bool operator!=(EntityId lhs, EntityId rhs) noexcept { return !(lhs == rhs); }
};

} // namespace JetEngine::World
