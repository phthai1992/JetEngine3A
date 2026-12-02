#pragma once

#include "Core/Public/Math.h"
#include "IWorldStorage.h"
#include "RenderScene.h"

#include <cstdint>
#include <vector>

namespace JetEngine::World {

struct WorldLightDesc final {
    RenderBackend::RenderLightType type = RenderBackend::RenderLightType::Point;
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensity = 1000.0F;
    float falloffRadius = 10.0F;
    float innerConeRadians = 0.35F;
    float outerConeRadians = 0.65F;
    std::int32_t priority = 0;
    bool castShadows = false;
    float shadowDistance = 60.0F;
    bool enabled = true;
};

// Fixed-slot typed technical storage for dynamic scene lights (ADR-0035,
// slot kLightStorageSlot = 1). Contiguous dense pool with O(1) sparse slot
// lookup and zero per-frame heap allocation during ExtractRenderScene.
class LightStorage final : public IWorldStorage {
public:
    LightStorage() = default;
    ~LightStorage() override = default;

    LightStorage(const LightStorage&) = delete;
    LightStorage& operator=(const LightStorage&) = delete;

    void OnBind(const World& world) noexcept override;
    void OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept override;
    void OnLevelClosing(LevelId level) noexcept override;
    void ClearAll() noexcept override;
    void ExtractRenderScene(const WorldExtractContext& context,
                            RenderCore::RenderSceneBuilder& builder) const override;

    bool SetLight(EntityId id, const WorldLightDesc& desc);
    bool ClearLight(EntityId id) noexcept;
    [[nodiscard]] bool TryGetLight(EntityId id, WorldLightDesc& outDesc) const noexcept;
    [[nodiscard]] bool HasLight(EntityId id) const noexcept;

private:
    static constexpr std::uint32_t kInvalidDenseIndex = ~std::uint32_t{0};

    struct Record final {
        std::uint32_t slotIndex = 0;
        std::uint32_t generation = 0;
        LevelId level{};
        WorldLightDesc desc{};
    };

    const Record* FindRecord(std::uint32_t slotIndex, std::uint32_t generation) const noexcept;
    Record* EnsureRecord(std::uint32_t slotIndex, std::uint32_t generation, LevelId level) noexcept;
    void RemoveRecordAtDense(std::uint32_t denseIndex) noexcept;

    const World* world_ = nullptr;
    std::vector<Record> records_;
    std::vector<std::uint32_t> sparse_;
};

} // namespace JetEngine::World
