#include "SkyLightStorage.h"

#include "RenderSceneBuilder.h"
#include "World.h"

#include <new>

namespace JetEngine::World {

void SkyLightStorage::OnBind(const World& world) noexcept {
    world_ = &world;
}

const SkyLightStorage::Record* SkyLightStorage::FindRecord(std::uint32_t slotIndex,
                                                           std::uint32_t generation) const noexcept {
    if (slotIndex >= sparse_.size()) {
        return nullptr;
    }
    const std::uint32_t dense = sparse_[slotIndex];
    if (dense == kInvalidDenseIndex || dense >= records_.size()) {
        return nullptr;
    }
    const Record& record = records_[dense];
    if (record.slotIndex != slotIndex || record.generation != generation) {
        return nullptr;
    }
    return &record;
}

SkyLightStorage::Record* SkyLightStorage::EnsureRecord(std::uint32_t slotIndex,
                                                       std::uint32_t generation,
                                                       LevelId level) noexcept {
    try {
        if (slotIndex >= sparse_.size()) {
            sparse_.resize(static_cast<std::size_t>(slotIndex) + 1u, kInvalidDenseIndex);
        }
        const std::uint32_t existing = sparse_[slotIndex];
        if (existing != kInvalidDenseIndex && existing < records_.size()) {
            Record& record = records_[existing];
            if (record.generation != generation) {
                record = Record{slotIndex, generation, level, {}};
            } else {
                record.level = level;
            }
            return &record;
        }
        const auto dense = static_cast<std::uint32_t>(records_.size());
        records_.push_back(Record{slotIndex, generation, level, {}});
        sparse_[slotIndex] = dense;
        return &records_[dense];
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

void SkyLightStorage::RemoveRecordAtDense(std::uint32_t denseIndex) noexcept {
    if (denseIndex >= records_.size()) {
        return;
    }
    const Record removed = records_[denseIndex];
    if (removed.slotIndex < sparse_.size()) {
        sparse_[removed.slotIndex] = kInvalidDenseIndex;
    }
    const auto lastIndex = static_cast<std::uint32_t>(records_.size() - 1u);
    if (denseIndex != lastIndex) {
        records_[denseIndex] = records_[lastIndex];
        const std::uint32_t movedSlot = records_[denseIndex].slotIndex;
        if (movedSlot < sparse_.size()) {
            sparse_[movedSlot] = denseIndex;
        }
    }
    records_.pop_back();
}

bool SkyLightStorage::SetSkyLight(EntityId id, const WorldSkyLightDesc& desc) {
    if (!world_) {
        return false;
    }
    World::ResolvedEntitySlot resolved{};
    if (!world_->ResolveAliveSlot(id, resolved)) {
        return false;
    }
    Record* record = EnsureRecord(resolved.index, resolved.generation, resolved.level);
    if (!record) {
        return false;
    }
    record->desc = desc;
    return true;
}

bool SkyLightStorage::ClearSkyLight(EntityId id) noexcept {
    if (!world_) {
        return false;
    }
    World::ResolvedEntitySlot resolved{};
    if (!world_->ResolveAliveSlot(id, resolved)) {
        return false;
    }
    if (resolved.index < sparse_.size()) {
        const std::uint32_t dense = sparse_[resolved.index];
        if (dense != kInvalidDenseIndex && dense < records_.size() &&
            records_[dense].generation == resolved.generation) {
            RemoveRecordAtDense(dense);
        }
    }
    return true;
}

bool SkyLightStorage::TryGetSkyLight(EntityId id, WorldSkyLightDesc& outDesc) const noexcept {
    if (!world_) {
        return false;
    }
    World::ResolvedEntitySlot resolved{};
    if (!world_->ResolveAliveSlot(id, resolved)) {
        return false;
    }
    const Record* record = FindRecord(resolved.index, resolved.generation);
    if (!record) {
        return false;
    }
    outDesc = record->desc;
    return true;
}

bool SkyLightStorage::HasSkyLight(EntityId id) const noexcept {
    WorldSkyLightDesc ignored{};
    return TryGetSkyLight(id, ignored);
}

void SkyLightStorage::OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept {
    if (slotIndex >= sparse_.size()) {
        return;
    }
    const std::uint32_t dense = sparse_[slotIndex];
    if (dense == kInvalidDenseIndex || dense >= records_.size()) {
        return;
    }
    if (records_[dense].generation == generation) {
        RemoveRecordAtDense(dense);
    }
}

void SkyLightStorage::OnLevelClosing(LevelId level) noexcept {
    std::uint32_t i = 0;
    while (i < records_.size()) {
        if (records_[i].level == level) {
            RemoveRecordAtDense(i);
        } else {
            ++i;
        }
    }
}

void SkyLightStorage::ClearAll() noexcept {
    records_.clear();
    sparse_.clear();
}

void SkyLightStorage::ExtractRenderScene(const WorldExtractContext& context,
                                         RenderCore::RenderSceneBuilder& builder) const {
    if (!context.world) {
        return;
    }
    for (const Record& record : records_) {
        if (!record.desc.enabled) {
            continue;
        }
        std::uint32_t levelIndex = 0;
        Math::Mat4 worldMatrix = Math::Mat4::Identity();
        if (!context.world->TryReadExtractableSlot(record.slotIndex, record.generation, levelIndex,
                                                   worldMatrix)) {
            continue;
        }
        RenderCore::RenderSceneSkyLight skyLight{};
        skyLight.environmentAsset = record.desc.environmentAsset;
        skyLight.intensityLux = record.desc.intensityLux;
        skyLight.yawRadians = record.desc.yawRadians;
        skyLight.solidColor = record.desc.solidColor;
        skyLight.showSkybox = record.desc.showSkybox;
        skyLight.priority = record.desc.priority;
        skyLight.objectId =
            (static_cast<std::uint64_t>(record.generation) << 32U) | record.slotIndex;
        skyLight.enabled = true;
        builder.SetSkyLight(skyLight);
    }
}

} // namespace JetEngine::World
