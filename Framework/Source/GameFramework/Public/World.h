#pragma once

#include <cstdint>

namespace JetEngine::GameFramework {

class WorldId final {
public:
    explicit constexpr WorldId(std::uint64_t value) noexcept : value_(value) {}

    [[nodiscard]] constexpr std::uint64_t Value() const noexcept { return value_; }

    friend constexpr bool operator==(WorldId lhs, WorldId rhs) noexcept {
        return lhs.value_ == rhs.value_;
    }

    friend constexpr bool operator!=(WorldId lhs, WorldId rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    std::uint64_t value_;
};

// Minimal game-owned state for the first lifecycle milestone. World has no Runtime
// dependency and deliberately owns no actors, scene, transform, or rendering data.
class World final {
public:
    explicit World(WorldId id) noexcept;

    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;

    [[nodiscard]] WorldId Id() const noexcept { return id_; }
    [[nodiscard]] bool IsPlaying() const noexcept { return isPlaying_; }

    // Lifecycle owners call each transition once. Repeated cleanup calls are safe,
    // which permits reverse-order teardown after partially completed startup.
    void BeginPlay() noexcept;
    void EndPlay() noexcept;

private:
    const WorldId id_;
    bool isPlaying_ = false;
};

} // namespace JetEngine::GameFramework
