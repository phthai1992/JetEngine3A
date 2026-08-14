#pragma once

#include <cstdint>

namespace JetEngine::World {

// Ordinary World vocabulary: identity, storage, placement, lifecycle. Nothing
// here interprets what an entity means to a game.
struct EntityRecord final {
    std::uint32_t generation = 1;
    bool alive = false;
    bool pendingDestroy = false;
};

class EntityStorage final {
public:
    [[nodiscard]] std::uint32_t AliveCount() const noexcept;
    void UpdatePlacements();
};

} // namespace JetEngine::World
