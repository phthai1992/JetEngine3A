#pragma once

#include "IWorldStorage.h"
#include "RenderScene.h"

#include <cstdint>
#include <vector>

namespace JetEngine::World {

struct WorldSkyLightDesc final {
    Asset::AssetId environmentAsset{};
    float intensityLux = 30000.0F;
    float yawRadians = 0.0F;
    RenderBackend::Color solidColor{0.025F, 0.045F, 0.09F, 1.0F};
    bool showSkybox = true;
    std::int32_t priority = 0;
    bool enabled = true;
};

// Fixed-slot typed technical storage for SkyLight / IBL environment state
// (ADR-0035, slot kSkyLightStorageSlot = 2). Contiguous dense pool with O(1)
// sparse slot lookup and zero per-frame heap allocation during extraction.
class SkyLightStorage final : public IWorldStorage {
public:
    SkyLightStorage() = default;
    ~SkyLightStorage() override = default;

    SkyLightStorage(const SkyLightStorage&) = delete;
    SkyLightStorage& operator=(const SkyLightStorage&) = delete;

    void OnBind(const World& world) noexcept override;
    void OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept override;
    void OnLevelClosing(LevelId level) noexcept override;
    void ClearAll() noexcept override;
    void ExtractRenderScene(const WorldExtractContext& context,
                            RenderCore::RenderSceneBuilder& builder) const override;

    bool SetSkyLight(EntityId id, const WorldSkyLightDesc& desc);
    bool ClearSkyLight(EntityId id) noexcept;
    [[nodiscard]] bool TryGetSkyLight(EntityId id, WorldSkyLightDesc& outDesc) const noexcept;
    [[nodiscard]] bool HasSkyLight(EntityId id) const noexcept;

private:
    static constexpr std::uint32_t kInvalidDenseIndex = ~std::uint32_t{0};

    struct Record final {
        std::uint32_t slotIndex = 0;
        std::uint32_t generation = 0;
        LevelId level{};
        WorldSkyLightDesc desc{};
    };

    const Record* FindRecord(std::uint32_t slotIndex, std::uint32_t generation) const noexcept;
    Record* EnsureRecord(std::uint32_t slotIndex, std::uint32_t generation, LevelId level) noexcept;
    void RemoveRecordAtDense(std::uint32_t denseIndex) noexcept;

    const World* world_ = nullptr;
    std::vector<Record> records_;
    std::vector<std::uint32_t> sparse_;
};

} // namespace JetEngine::World
