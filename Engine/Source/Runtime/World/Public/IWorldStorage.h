#pragma once

#include "EntityId.h"
#include "LevelDesc.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore {
class RenderSceneBuilder;
} // namespace JetEngine::RenderCore

namespace JetEngine::World {

class World;

inline constexpr std::size_t kMaxWorldStorageChannels = 32;
using WorldStorageSlot = std::uint32_t;
inline constexpr WorldStorageSlot kDrawableStorageSlot = 0;
inline constexpr WorldStorageSlot kLightStorageSlot = 1;
inline constexpr WorldStorageSlot kSkyLightStorageSlot = 2;

struct WorldExtractContext final {
    const World* world = nullptr;
};

// Narrow coarse lifecycle contract for World-owned technical storage channels
// (ADR-0035). Storages live in fixed-capacity O(1) slots on World and are
// notified only on coarse lifecycle transitions (deferred entity release,
// level close/release, teardown) and render extraction -- never per-entity
// virtual dispatch in hot loops.
class IWorldStorage {
public:
    virtual ~IWorldStorage() = default;

    virtual void OnBind(const World& world) noexcept {
        (void)world;
    }
    virtual void OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept = 0;
    virtual void OnLevelClosing(LevelId level) noexcept = 0;
    virtual void ClearAll() noexcept = 0;
    virtual void ExtractRenderScene(const WorldExtractContext& context,
                                    RenderCore::RenderSceneBuilder& builder) const {
        (void)context;
        (void)builder;
    }
};

} // namespace JetEngine::World
