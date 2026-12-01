#pragma once
#include "WorldId.h"
namespace JetEngine::World {
// Inert identity, owned by one World. Zero is invalid. Reuse advances the
// generation; saturated slots retire. It conveys no mutation/apply authority.
struct LevelId final {
    WorldId world{};
    WorldGeneration worldGeneration = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return !world.IsNone() && worldGeneration && index < 16 && generation;
    }
    friend bool operator==(LevelId a, LevelId b) noexcept {
        return a.world == b.world && a.worldGeneration == b.worldGeneration && a.index == b.index &&
               a.generation == b.generation;
    }
    friend bool operator!=(LevelId a, LevelId b) noexcept {
        return !(a == b);
    }
};
}
