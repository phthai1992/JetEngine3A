#pragma once

#include "IWorldStorage.h"
#include "RenderContent.h"

#include <cstdint>
#include <vector>

namespace JetEngine::World {

// Fixed-slot typed technical storage for entity drawable state and render
// content (ADR-0035, slot kDrawableStorageSlot = 0). Uses a contiguous dense
// record pool with O(1) sparse slot indexing and deterministic slot-order
// extraction with zero per-frame heap allocation.
class DrawableStorage final : public IWorldStorage {
public:
    DrawableStorage() = default;
    ~DrawableStorage() override = default;

    DrawableStorage(const DrawableStorage&) = delete;
    DrawableStorage& operator=(const DrawableStorage&) = delete;

    void OnBind(const World& world) noexcept override;
    void OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept override;
    void OnLevelClosing(LevelId level) noexcept override;
    void ClearAll() noexcept override;
    void ExtractRenderScene(const WorldExtractContext& context,
                            RenderCore::RenderSceneBuilder& builder) const override;

    bool SetDrawable(EntityId id, bool drawable);
    bool SetRenderContent(EntityId id, RenderCore::RenderContent content);
    [[nodiscard]] bool IsDrawable(EntityId id) const noexcept;

private:
    static constexpr std::uint32_t kInvalidDenseIndex = ~std::uint32_t{0};

    struct Record final {
        std::uint32_t slotIndex = 0;
        std::uint32_t generation = 0;
        LevelId level{};
        bool drawable = false;
        RenderCore::RenderContent content{};
    };

    Record* FindRecord(std::uint32_t slotIndex, std::uint32_t generation) noexcept;
    const Record* FindRecord(std::uint32_t slotIndex, std::uint32_t generation) const noexcept;
    Record* EnsureRecord(std::uint32_t slotIndex, std::uint32_t generation, LevelId level) noexcept;
    void RemoveRecordAtDense(std::uint32_t denseIndex) noexcept;
    void RebuildOrderedDrawableSlots() const noexcept;

    const World* world_ = nullptr;
    std::vector<Record> records_;
    std::vector<std::uint32_t> sparse_;
    mutable std::vector<std::uint32_t> orderedDrawableSlots_;
    mutable bool orderDirty_ = false;
};

} // namespace JetEngine::World
