#pragma once

#include "StaticMeshComponent.h"
#include "RenderContent.h"
#include "GameContentStatus.h"
#include "ProjectContent.h"
#include "RuntimeResult.h"
#include <array>
#include <cstdint>
#include <string_view>

namespace JetEngine::GameFramework::Detail {

RenderCore::RenderSelectionId ToRenderSelection(PlayMeshSelectionToken t) noexcept;
PlayMeshSelectionToken ToSelectionToken(RenderCore::RenderSelectionId id) noexcept;

Asset::AssetId EffectiveSlotMaterial(
    std::uint32_t idx, std::uint32_t overrideMask,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& baseMaterials,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& instanceOverrides) noexcept;

struct SectionedCandidate final {
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t layoutRevision = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::uint32_t modelNodeMask = 0;
    std::uint32_t instanceOverrideMask = 0;
    std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots> slotKeys{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> baseMaterials{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> instanceOverrides{};
};

SectionedCandidate CandidateFromMesh(const StaticMeshComponent& m, Asset::AssetId AssetMesh,
                  Asset::ContentKey AssetMeshKey, std::uint32_t rev, std::uint32_t slotCount,
                  std::uint32_t usedMask, std::uint32_t nodeMask, std::uint32_t ovrMask,
                  const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                  const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& bases,
                  const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& overrides) noexcept;

bool SameEffectiveUsedSelection(const SectionedCandidate& a, const SectionedCandidate& b) noexcept;

bool FindCatalogPayload(const Asset::ProjectContentDesc* content, Asset::AssetId id,
                        Asset::AssetKind kind,
                        const Asset::ContentKey* requiredKey = nullptr) noexcept;

Core::RuntimeResult ValidateSectionedCandidate(const SectionedCandidate& s,
                                               const Asset::ProjectContentDesc* content);

bool FindSlotIndex(const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                   std::uint32_t count, const Asset::MeshSlotKey& target,
                   std::uint32_t& outIndex) noexcept;

EngineRuntime::GameMeshSelectionRequest
BuildSelectionRequest(Asset::AssetScope scope, const SectionedCandidate& s) noexcept;

void FillSlotState(const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                   const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& baseMaterials,
                   const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& instanceOverrides,
                   std::uint32_t usedMask, std::uint32_t nodeMask, std::uint32_t overrideMask,
                   std::uint32_t index, PlayMaterialSlotState& out) noexcept;

Core::RuntimeResult TranslateObservation(const EngineRuntime::GameVisualQuery& query,
                                         const EngineRuntime::GameVisualObservation& observed,
                                         PlayVisualStatus& status) noexcept;

} // namespace JetEngine::GameFramework::Detail
