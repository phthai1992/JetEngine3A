#pragma once

#include <cstdint>

namespace JetEngine::World {

// Explicit identity for one World. Zero means "no world". Stable for the whole
// life of the World it identifies; never arithmetic.
class WorldId final {
public:
    explicit constexpr WorldId(std::uint64_t value = 0) noexcept : value_(value) {
    }

    [[nodiscard]] constexpr std::uint64_t Value() const noexcept {
        return value_;
    }
    [[nodiscard]] constexpr bool IsNone() const noexcept {
        return value_ == 0;
    }

    friend constexpr bool operator==(WorldId lhs, WorldId rhs) noexcept {
        return lhs.value_ == rhs.value_;
    }
    friend constexpr bool operator!=(WorldId lhs, WorldId rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    std::uint64_t value_;
};

// Advances once per successfully opened World. Never advances for a failed open,
// a surface change, or a pause.
using WorldGeneration = std::uint64_t;

} // namespace JetEngine::World
