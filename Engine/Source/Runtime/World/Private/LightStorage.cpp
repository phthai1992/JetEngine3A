#include "LightStorage.h"

#include "RenderSceneBuilder.h"
#include "World.h"

#include <cmath>
#include <new>

namespace JetEngine::World {

namespace {

[[nodiscard]] Math::Vec3 ExtractRhForwardMinusZ(const Math::Mat4& worldMatrix) noexcept {
    // Column 2 is local +Z in world space; RH forward is -Z.
    const Math::Vec3 raw{-worldMatrix.Elem(2, 0), -worldMatrix.Elem(2, 1), -worldMatrix.Elem(2, 2)};
    const float lenSq = raw.LengthSquared();
    if (!std::isfinite(lenSq) || lenSq <= 1e-12F) {
        return Math::Vec3{0.0F, 0.0F, -1.0F};
    }
    const float invLen = 1.0F / std::sqrt(lenSq);
    const Math::Vec3 dir{raw.x * invLen, raw.y * invLen, raw.z * invLen};
    if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z)) {
        return Math::Vec3{0.0F, 0.0F, -1.0F};
    }
    return dir;
}

} // namespace

void LightStorage::OnBind(const World& world) noexcept {
    world_ = &world;
}

const LightStorage::Record* LightStorage::FindRecord(std::uint32_t slotIndex,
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

LightStorage::Record* LightStorage::EnsureRecord(std::uint32_t slotIndex, std::uint32_t generation,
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

void LightStorage::RemoveRecordAtDense(std::uint32_t denseIndex) noexcept {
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

bool LightStorage::SetLight(EntityId id, const WorldLightDesc& desc) {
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

bool LightStorage::ClearLight(EntityId id) noexcept {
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

bool LightStorage::TryGetLight(EntityId id, WorldLightDesc& outDesc) const noexcept {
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

bool LightStorage::HasLight(EntityId id) const noexcept {
    WorldLightDesc ignored{};
    return TryGetLight(id, ignored);
}

void LightStorage::OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept {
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

void LightStorage::OnLevelClosing(LevelId level) noexcept {
    std::uint32_t i = 0;
    while (i < records_.size()) {
        if (records_[i].level == level) {
            RemoveRecordAtDense(i);
        } else {
            ++i;
        }
    }
}

void LightStorage::ClearAll() noexcept {
    records_.clear();
    sparse_.clear();
}

void LightStorage::ExtractRenderScene(const WorldExtractContext& context,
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
        RenderCore::RenderSceneLight light{};
        light.objectId =
            (static_cast<std::uint64_t>(record.generation) << 32U) | record.slotIndex;
        light.type = record.desc.type;
        light.position =
            Math::Vec3{worldMatrix.Elem(3, 0), worldMatrix.Elem(3, 1), worldMatrix.Elem(3, 2)};
        light.direction = ExtractRhForwardMinusZ(worldMatrix);
        light.color = record.desc.color;
        light.intensity = record.desc.intensity;
        light.falloffRadius = record.desc.falloffRadius;
        light.innerConeRadians = record.desc.innerConeRadians;
        light.outerConeRadians = record.desc.outerConeRadians;
        light.priority = record.desc.priority;
        light.castShadows = record.desc.castShadows;
        light.shadowDistance = record.desc.shadowDistance;
        (void)builder.AddLight(light);
    }
}

} // namespace JetEngine::World
