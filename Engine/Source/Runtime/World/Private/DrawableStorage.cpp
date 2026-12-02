#include "DrawableStorage.h"

#include "RenderSceneBuilder.h"
#include "World.h"

#include <algorithm>
#include <new>

namespace JetEngine::World {

void DrawableStorage::OnBind(const World& world) noexcept {
    world_ = &world;
}

DrawableStorage::Record* DrawableStorage::FindRecord(std::uint32_t slotIndex,
                                                     std::uint32_t generation) noexcept {
    if (slotIndex >= sparse_.size()) {
        return nullptr;
    }
    const std::uint32_t dense = sparse_[slotIndex];
    if (dense == kInvalidDenseIndex || dense >= records_.size()) {
        return nullptr;
    }
    Record& record = records_[dense];
    if (record.slotIndex != slotIndex || record.generation != generation) {
        return nullptr;
    }
    return &record;
}

const DrawableStorage::Record* DrawableStorage::FindRecord(std::uint32_t slotIndex,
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

DrawableStorage::Record* DrawableStorage::EnsureRecord(std::uint32_t slotIndex,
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
                if (record.drawable) {
                    orderDirty_ = true;
                }
                record = Record{slotIndex, generation, level, false, {}};
            } else {
                record.level = level;
            }
            return &record;
        }
        const auto dense = static_cast<std::uint32_t>(records_.size());
        records_.push_back(Record{slotIndex, generation, level, false, {}});
        sparse_[slotIndex] = dense;
        return &records_[dense];
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

void DrawableStorage::RebuildOrderedDrawableSlots() const noexcept {
    orderedDrawableSlots_.clear();
    try {
        if (orderedDrawableSlots_.capacity() < records_.size()) {
            orderedDrawableSlots_.reserve(records_.size());
        }
        for (const Record& record : records_) {
            if (record.drawable) {
                orderedDrawableSlots_.push_back(record.slotIndex);
            }
        }
    } catch (const std::bad_alloc&) {
        // Keep whatever slots fit; orderDirty_ stays true so next extraction retries.
        std::sort(orderedDrawableSlots_.begin(), orderedDrawableSlots_.end());
        return;
    }
    std::sort(orderedDrawableSlots_.begin(), orderedDrawableSlots_.end());
    orderDirty_ = false;
}

void DrawableStorage::RemoveRecordAtDense(std::uint32_t denseIndex) noexcept {
    if (denseIndex >= records_.size()) {
        return;
    }
    const Record removed = records_[denseIndex];
    if (removed.drawable) {
        orderDirty_ = true;
    }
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

bool DrawableStorage::SetDrawable(EntityId id, bool drawable) {
    if (!world_) {
        return false;
    }
    World::ResolvedEntitySlot resolved{};
    if (!world_->ResolveAliveSlot(id, resolved)) {
        return false;
    }
    if (!drawable) {
        if (resolved.index < sparse_.size()) {
            const std::uint32_t dense = sparse_[resolved.index];
            if (dense != kInvalidDenseIndex && dense < records_.size()) {
                RemoveRecordAtDense(dense);
            }
        }
        return true;
    }
    Record* record = EnsureRecord(resolved.index, resolved.generation, resolved.level);
    if (!record) {
        return false;
    }
    if (!record->drawable) {
        record->drawable = true;
        orderDirty_ = true;
    }
    return true;
}

bool DrawableStorage::SetRenderContent(EntityId id, RenderCore::RenderContent content) {
    if (!world_ || content.IsMixedOrPartial()) {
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
    record->content = content;
    return true;
}

bool DrawableStorage::IsDrawable(EntityId id) const noexcept {
    if (!world_) {
        return false;
    }
    World::ResolvedEntitySlot resolved{};
    if (!world_->ResolveAliveSlot(id, resolved)) {
        return false;
    }
    const Record* record = FindRecord(resolved.index, resolved.generation);
    return record != nullptr && record->drawable;
}

void DrawableStorage::OnEntityDestroyed(std::uint32_t slotIndex,
                                        std::uint32_t generation) noexcept {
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

void DrawableStorage::OnLevelClosing(LevelId level) noexcept {
    std::uint32_t i = 0;
    while (i < records_.size()) {
        if (records_[i].level == level) {
            RemoveRecordAtDense(i);
        } else {
            ++i;
        }
    }
}

void DrawableStorage::ClearAll() noexcept {
    records_.clear();
    sparse_.clear();
    orderedDrawableSlots_.clear();
    orderDirty_ = false;
}

void DrawableStorage::ExtractRenderScene(const WorldExtractContext& context,
                                         RenderCore::RenderSceneBuilder& builder) const {
    if (!context.world) {
        return;
    }
    if (orderDirty_) {
        RebuildOrderedDrawableSlots();
    }
    for (const std::uint32_t slotIndex : orderedDrawableSlots_) {
        if (slotIndex >= sparse_.size()) {
            continue;
        }
        const std::uint32_t dense = sparse_[slotIndex];
        if (dense == kInvalidDenseIndex || dense >= records_.size()) {
            continue;
        }
        const Record& record = records_[dense];
        if (!record.drawable || record.slotIndex != slotIndex) {
            continue;
        }
        std::uint32_t levelIndex = 0;
        Math::Mat4 worldMatrix = Math::Mat4::Identity();
        if (!context.world->TryReadExtractableSlot(record.slotIndex, record.generation, levelIndex,
                                                   worldMatrix)) {
            continue;
        }
        const std::uint64_t objectId =
            (static_cast<std::uint64_t>(record.generation) << 32U) | record.slotIndex;
        if (!builder.AddScopedItem(levelIndex, objectId, worldMatrix, record.content)) {
            break;
        }
    }
}

} // namespace JetEngine::World
