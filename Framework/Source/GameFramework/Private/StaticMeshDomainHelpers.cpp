#include "StaticMeshDomainHelpers.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework::Detail {

RenderCore::RenderSelectionId ToRenderSelection(PlayMeshSelectionToken t) noexcept {
    return {t.domain, t.index, t.generation};
}
PlayMeshSelectionToken ToSelectionToken(RenderCore::RenderSelectionId id) noexcept {
    return {id.domain, id.index, id.generation};
}

Asset::AssetId EffectiveSlotMaterial(
    std::uint32_t idx, std::uint32_t overrideMask,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& baseMaterials,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& instanceOverrides) noexcept {
    return (overrideMask & (1u << idx)) != 0u ? instanceOverrides[idx] : baseMaterials[idx];
}

SectionedCandidate
CandidateFromMesh(const StaticMeshComponent& m, Asset::AssetId AssetMesh,
                  Asset::ContentKey AssetMeshKey, std::uint32_t rev, std::uint32_t slotCount,
                  std::uint32_t usedMask, std::uint32_t nodeMask, std::uint32_t ovrMask,
                  const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                  const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& bases,
                  const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& overrides) noexcept {
    (void)m;
    SectionedCandidate out{};
    out.mesh = AssetMesh;
    out.meshKey = AssetMeshKey;
    out.layoutRevision = rev;
    out.slotCount = slotCount;
    out.usedSlotMask = usedMask;
    out.modelNodeMask = nodeMask;
    out.instanceOverrideMask = ovrMask;
    out.slotKeys = keys;
    out.baseMaterials = bases;
    out.instanceOverrides = overrides;
    return out;
}

bool SameEffectiveUsedSelection(const SectionedCandidate& a, const SectionedCandidate& b) noexcept {
    if (a.mesh != b.mesh || a.meshKey != b.meshKey || a.layoutRevision != b.layoutRevision ||
        a.slotCount != b.slotCount || a.usedSlotMask != b.usedSlotMask)
        return false;
    for (std::uint32_t i = 0; i < a.slotCount; ++i) {
        if ((a.usedSlotMask & (1u << i)) == 0u)
            continue;
        if (EffectiveSlotMaterial(i, a.instanceOverrideMask, a.baseMaterials,
                                  a.instanceOverrides) !=
            EffectiveSlotMaterial(i, b.instanceOverrideMask, b.baseMaterials, b.instanceOverrides))
            return false;
    }
    return true;
}

bool FindCatalogPayload(const Asset::ProjectContentDesc* content, Asset::AssetId id,
                        Asset::AssetKind kind,
                        const Asset::ContentKey* requiredKey) noexcept {
    if (!content || !id.IsValid())
        return false;
    for (const auto& file : content->Files()) {
        if (file.payload.id == id && file.payload.kind == kind) {
            return !requiredKey || file.payload.key == *requiredKey;
        }
    }
    return false;
}

Core::RuntimeResult ValidateSectionedCandidate(const SectionedCandidate& s,
                                               const Asset::ProjectContentDesc* content) {
    using C = Core::RuntimeResultCode;
    if (!content || !s.mesh.IsValid() || !s.meshKey.IsValid() ||
        s.layoutRevision != Asset::kJetCook3MeshLayoutVersion || s.slotCount == 0 ||
        s.slotCount > Asset::kMaxMeshSlots || s.usedSlotMask == 0u ||
        (s.slotCount < 32 && (s.usedSlotMask >> s.slotCount) != 0u) ||
        (s.slotCount < 32 && (s.modelNodeMask >> s.slotCount) != 0u) ||
        (s.slotCount < 32 && (s.instanceOverrideMask >> s.slotCount) != 0u)) {
        return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
    }
    for (std::uint32_t i = 0; i < s.slotCount; ++i) {
        if (!s.slotKeys[i].IsValid())
            return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
        if (i > 0 && !(s.slotKeys[i - 1] < s.slotKeys[i]))
            return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
        const std::uint32_t bit = (1u << i);
        if ((s.usedSlotMask & bit) != 0u && !s.baseMaterials[i].IsValid())
            return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
        if ((s.instanceOverrideMask & bit) != 0u && !s.instanceOverrides[i].IsValid())
            return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
    }
    for (std::uint32_t i = s.slotCount; i < Asset::kMaxMeshSlots; ++i) {
        if (s.slotKeys[i].length != 0 || s.baseMaterials[i] != Asset::AssetId{} ||
            s.instanceOverrides[i] != Asset::AssetId{})
            return PlayAccessArena::Result(C::InvalidArgument, "Play.Mesh.Selection");
    }
    if (!FindCatalogPayload(content, s.mesh, Asset::AssetKind::Mesh, &s.meshKey))
        return PlayAccessArena::Result(C::DataInvalid, "Play.Mesh.Selection");
    for (std::uint32_t i = 0; i < s.slotCount; ++i) {
        const std::uint32_t bit = (1u << i);
        if ((s.usedSlotMask & bit) != 0u) {
            if (!FindCatalogPayload(content, s.baseMaterials[i], Asset::AssetKind::Material))
                return PlayAccessArena::Result(C::DataInvalid, "Play.Mesh.Selection");
        }
        if ((s.instanceOverrideMask & bit) != 0u) {
            if (!FindCatalogPayload(content, s.instanceOverrides[i], Asset::AssetKind::Material))
                return PlayAccessArena::Result(C::DataInvalid, "Play.Mesh.Selection");
        }
    }
    return Core::RuntimeResult::Success();
}

bool FindSlotIndex(const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                   std::uint32_t count, const Asset::MeshSlotKey& target,
                   std::uint32_t& outIndex) noexcept {
    for (std::uint32_t i = 0; i < count; ++i) {
        if (keys[i] == target) {
            outIndex = i;
            return true;
        }
    }
    return false;
}

EngineRuntime::GameMeshSelectionRequest
BuildSelectionRequest(Asset::AssetScope scope, const SectionedCandidate& s) noexcept {
    EngineRuntime::GameMeshSelectionRequest req{};
    req.scope = scope;
    req.mesh = s.mesh;
    req.meshKey = s.meshKey;
    req.layoutRevision = s.layoutRevision;
    req.slotCount = s.slotCount;
    req.usedSlotMask = s.usedSlotMask;
    for (std::uint32_t i = 0; i < s.slotCount; ++i) {
        if ((s.usedSlotMask & (1u << i)) == 0u)
            continue;
        req.materials[i] =
            EffectiveSlotMaterial(i, s.instanceOverrideMask, s.baseMaterials, s.instanceOverrides);
    }
    return req;
}

void FillSlotState(const std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots>& keys,
                   const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& baseMaterials,
                   const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& instanceOverrides,
                   std::uint32_t usedMask, std::uint32_t nodeMask, std::uint32_t overrideMask,
                   std::uint32_t index, PlayMaterialSlotState& out) noexcept {
    PlayMaterialSlotState s{};
    s.key = keys[index];
    s.baseMaterial = baseMaterials[index];
    const std::uint32_t bit = (1u << index);
    s.used = (usedMask & bit) != 0u;
    if ((overrideMask & bit) != 0u) {
        s.effectiveMaterial = instanceOverrides[index];
        s.origin = PlayMaterialOverrideOrigin::InstanceOverride;
    } else if ((nodeMask & bit) != 0u && (s.used || s.baseMaterial.IsValid())) {
        s.effectiveMaterial = s.baseMaterial;
        s.origin = PlayMaterialOverrideOrigin::ModelNode;
    } else if (s.used || s.baseMaterial.IsValid()) {
        s.effectiveMaterial = s.baseMaterial;
        s.origin = PlayMaterialOverrideOrigin::MeshDefault;
    } else {
        s.effectiveMaterial = {};
        s.origin = PlayMaterialOverrideOrigin::None;
    }
    out = s;
}

Core::RuntimeResult TranslateObservation(const EngineRuntime::GameVisualQuery& query,
                                         const EngineRuntime::GameVisualObservation& observed,
                                         PlayVisualStatus& status) noexcept {
    if (observed.sessionGeneration != query.sessionGeneration || observed.world != query.world ||
        observed.worldGeneration != query.worldGeneration ||
        observed.sceneScope.domain != query.sceneScope.domain ||
        observed.sceneScope.index != query.sceneScope.index ||
        observed.sceneScope.generation != query.sceneScope.generation ||
        (observed.state == EngineRuntime::GameVisualState::Ready &&
         (!observed.deviceEpoch || !observed.surfaceGeneration)))
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                       "Play.Visual.Observation");
    switch (observed.state) {
    case EngineRuntime::GameVisualState::NotRequested:
        status.state = PlayVisualState::NotRequested;
        break;
    case EngineRuntime::GameVisualState::Loading:
        status.state = PlayVisualState::Loading;
        break;
    case EngineRuntime::GameVisualState::Ready:
        status.state = PlayVisualState::Ready;
        break;
    case EngineRuntime::GameVisualState::Failed:
        status.state = PlayVisualState::Failed;
        break;
    case EngineRuntime::GameVisualState::Unavailable:
        status.state = PlayVisualState::Unavailable;
        break;
    default:
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                       "Play.Visual.Observation");
    }
    status.code = observed.code;
    status.stage = observed.stage;
    status.frame = observed.frame;
    status.deviceEpoch = observed.deviceEpoch;
    status.surfaceGeneration = observed.surfaceGeneration;
    if (status.state == PlayVisualState::Failed) {
        status.failingSlot = observed.failingSlot;
        status.failingSection = observed.failingSection;
        status.failingMaterial = observed.failingMaterial;
    } else {
        status.failingSlot = 0xFFFFFFFFu;
        status.failingSection = 0xFFFFFFFFu;
        status.failingMaterial = {};
    }
    status.failingOrigin = PlayMaterialOverrideOrigin::None;
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::GameFramework::Detail
