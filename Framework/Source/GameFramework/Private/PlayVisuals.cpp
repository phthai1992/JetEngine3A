#include "PlayVisuals.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "PlaySessionAdapter.h"
#include <cstdio>

namespace JetEngine::GameFramework::Detail {
namespace {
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
                        const Asset::ContentKey* requiredKey = nullptr) noexcept {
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
} // namespace

Core::RuntimeResult PlayWorldState::CheckVisual(PlayVisual visual) const {
    if (EmptyVisual(visual))
        return Core::RuntimeResult::Success();
    if (!visual.mesh.IsValid() || !visual.material.IsValid() || !content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Visual.Selection");
    bool mesh = false, material = false;
    for (const auto& file : content_->Files()) {
        if (file.payload.id == visual.mesh && file.payload.kind == Asset::AssetKind::Mesh)
            mesh = true;
        if (file.payload.id == visual.material && file.payload.kind == Asset::AssetKind::Material)
            material = true;
    }
    return mesh && material ? Core::RuntimeResult::Success()
                            : PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                                      "Play.Visual.Selection");
}

Core::RuntimeResult PlayWorldState::CheckLogicalTupleCap(
    const StaticMeshComponent* skip, PlayVisual legacy, Asset::AssetId meshId,
    Asset::ContentKey meshKey, std::uint32_t rev, std::uint32_t slotCount, std::uint32_t usedMask,
    std::uint32_t overrideMask, const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& bases,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& overrides) const {
    std::array<PlayVisual, 64> legacyLive{};
    unsigned legacyCount = 0;
    std::array<SectionedCandidate, 64> sectionedLive{};
    unsigned sectionedCount = 0;
    auto total = [&]() {
        return legacyCount + sectionedCount;
    };
    auto addLegacy = [&](PlayVisual v) {
        if (EmptyVisual(v))
            return true;
        for (unsigned j = 0; j < legacyCount; ++j)
            if (SameVisual(legacyLive[j], v))
                return true;
        if (total() >= limits_.maxVisualTuples || legacyCount >= legacyLive.size())
            return false;
        legacyLive[legacyCount++] = v;
        return true;
    };
    auto addSectioned = [&](const SectionedCandidate& cand) {
        for (unsigned j = 0; j < sectionedCount; ++j)
            if (SameEffectiveUsedSelection(sectionedLive[j], cand))
                return true;
        if (total() >= limits_.maxVisualTuples || sectionedCount >= sectionedLive.size())
            return false;
        sectionedLive[sectionedCount++] = cand;
        return true;
    };
    for (std::uint32_t i = 0; i < orderCount_; ++i) {
        if (!addLegacy(records_[order_[i]].visual))
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Tuples");
    }
    for (std::uint32_t i = 0; i < components_.orderCount_; ++i) {
        const auto& c = components_.records_[components_.order_[i]];
        if (!c.object || c.phase == ComponentPhase::Retiring ||
            !ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()))
            continue;
        const auto& m = static_cast<const StaticMeshComponent&>(*c.object);
        if (&m == skip)
            continue;
        if (m.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
            const SectionedCandidate ec{
                m.sectionedMesh_, m.sectionedMeshKey_, m.layoutRevision_,       m.slotCount_,
                m.usedSlotMask_,  m.modelNodeMask_,    m.instanceOverrideMask_, m.slotKeys_,
                m.baseMaterials_, m.instanceOverrides_};
            if (!addSectioned(ec))
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Tuples");
        } else if (!addLegacy(m.visual_)) {
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Tuples");
        }
    }
    if (!EmptyVisual(legacy)) {
        if (!addLegacy(legacy))
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Tuples");
    }
    if (meshId.IsValid()) {
        const SectionedCandidate cand{meshId, meshKey,      rev, slotCount, usedMask,
                                      0,      overrideMask, {},  bases,     overrides};
        if (!addSectioned(cand))
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Tuples");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::ReserveTuple(PlayVisual visual, bool) {
    if (EmptyVisual(visual))
        return Core::RuntimeResult::Success();
    return CheckLogicalTupleCap(nullptr, visual, {}, {}, 0, 0, 0, 0, {}, {});
}

void PlayWorldState::ReleaseMeshSelection(ComponentRecord& c) noexcept {
    if (!c.object || !ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()))
        return;
    auto& mesh = static_cast<StaticMeshComponent&>(*c.object);
    if (mesh.selectionClaimed_ && mesh.selection_.IsValid() && meshSelections_ &&
        c.owner < limits_.maxObjects) {
        const auto& owner = records_[c.owner];
        const auto scope = streaming_ ? (owner.level.index < levelAssets_.size()
                                             ? levelAssets_[owner.level.index].Scope()
                                             : Asset::AssetScope{})
                                      : assets_.Scope();
        if (scope.IsValid())
            (void)meshSelections_->ReleaseSelection(scope, ToRenderSelection(mesh.selection_));
    }
    mesh.selectionClaimed_ = false;
}

Core::RuntimeResult PlayWorldState::ApplyMesh(ComponentRecord& c, StaticMeshComponent& mesh,
                                              PlayVisual visual, bool ownerVisible,
                                              bool localVisible) {
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
        if (!c.entity.IsValid())
            return Core::RuntimeResult::Success();
        if (!native_->IsAlive(c.entity))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Visual.Entity");
        const auto& owner = records_[c.owner];
        const auto scope = streaming_ ? (owner.level.index < levelAssets_.size()
                                             ? levelAssets_[owner.level.index].Scope()
                                             : Asset::AssetScope{})
                                      : assets_.Scope();
        const bool wantVisible = ownerVisible && localVisible &&
                                 c.phase != ComponentPhase::Ending &&
                                 c.phase != ComponentPhase::Retiring;
        if (!wantVisible) {
            if (!native_->SetDrawable(c.entity, false))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
            (void)native_->SetRenderContent(c.entity, {});
            ReleaseMeshSelection(c);
            return Core::RuntimeResult::Success();
        }
        if (mesh.selectionClaimed_ && mesh.selection_.IsValid()) {
            try {
                if (!native_->SetRenderContent(c.entity,
                                               {{}, {}, ToRenderSelection(mesh.selection_)}))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                if (!native_->SetDrawable(c.entity, true))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
            } catch (...) {
                (void)native_->SetDrawable(c.entity, false);
                (void)native_->SetRenderContent(c.entity, {});
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Entity");
            }
            return Core::RuntimeResult::Success();
        }
        if (!meshSelections_)
            return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,
                                           "Play.Mesh.Sections");
        EngineRuntime::GameMeshSelectionTicket ticket{};
        RenderCore::RenderSelectionId selId{};
        bool reacquired = false;
        if (mesh.selection_.IsValid()) {
            const auto rr = meshSelections_->ReacquireSelection(
                scope, ToRenderSelection(mesh.selection_), ticket);
            if (rr) {
                selId = ToRenderSelection(mesh.selection_);
                reacquired = true;
            } else if (rr.Code() != Core::RuntimeResultCode::NotFound &&
                       rr.Code() != Core::RuntimeResultCode::InvalidTransition) {
                return rr;
            }
        }
        if (!reacquired) {
            const auto cand =
                CandidateFromMesh(mesh, mesh.sectionedMesh_, mesh.sectionedMeshKey_,
                                  mesh.layoutRevision_, mesh.slotCount_, mesh.usedSlotMask_,
                                  mesh.modelNodeMask_, mesh.instanceOverrideMask_, mesh.slotKeys_,
                                  mesh.baseMaterials_, mesh.instanceOverrides_);
            const auto req = BuildSelectionRequest(scope, cand);
            auto rr = meshSelections_->ReserveSelection(req, selId, ticket);
            if (!rr)
                return rr;
        }
        try {
            if (!native_->SetRenderContent(c.entity, {{}, {}, selId})) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)native_->SetDrawable(c.entity, false);
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Entity");
            }
            if (!native_->SetDrawable(c.entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)native_->SetDrawable(c.entity, false);
                (void)native_->SetRenderContent(c.entity, {});
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
            }
        } catch (...) {
            (void)meshSelections_->CancelSelection(ticket);
            (void)native_->SetDrawable(c.entity, false);
            (void)native_->SetRenderContent(c.entity, {});
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        }
        auto commitRes = meshSelections_->CommitSelection(ticket);
        if (!commitRes) {
            (void)native_->SetDrawable(c.entity, false);
            (void)native_->SetRenderContent(c.entity, {});
            return commitRes;
        }
        mesh.selection_ = ToSelectionToken(selId);
        mesh.selectionClaimed_ = true;
        mesh.status_ = {};
        mesh.status_.state = PlayVisualState::NotRequested;
        return Core::RuntimeResult::Success();
    }
    Record lane;
    lane.entity = c.entity;
    lane.visual = mesh.visual_;
    lane.visible = records_[c.owner].visible && mesh.visible_;
    return ApplyVisual(lane, visual, ownerVisible && localVisible);
}

Core::RuntimeResult PlayWorldState::PrepareAdapter(ComponentRecord& c) {
    if (ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass())) {
        auto& mesh = static_cast<StaticMeshComponent&>(*c.object);
        if (mesh.sectionedInitInvalid_)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Selection");
        if (mesh.legacySingleton_) {
            if (!FindCatalogPayload(content_, mesh.sectionedMesh_, Asset::AssetKind::Mesh,
                                    &mesh.sectionedMeshKey_) ||
                !FindCatalogPayload(content_, mesh.baseMaterials_[0], Asset::AssetKind::Material))
                return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                               "Play.Mesh.Selection");
        }
        if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
            const auto cand =
                CandidateFromMesh(mesh, mesh.sectionedMesh_, mesh.sectionedMeshKey_,
                                  mesh.layoutRevision_, mesh.slotCount_, mesh.usedSlotMask_,
                                  mesh.modelNodeMask_, mesh.instanceOverrideMask_, mesh.slotKeys_,
                                  mesh.baseMaterials_, mesh.instanceOverrides_);
            auto result = ValidateSectionedCandidate(cand, content_);
            if (result)
                result = CheckLogicalTupleCap(&mesh, {}, cand.mesh, cand.meshKey,
                                              cand.layoutRevision, cand.slotCount,
                                              cand.usedSlotMask, cand.instanceOverrideMask,
                                              cand.baseMaterials, cand.instanceOverrides);
            if (!result)
                return result;
            mesh.fixedLayout_ = true;
            if (!meshSelections_)
                return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported,
                                               "Play.Mesh.Sections");
            const auto& owner = records_[c.owner];
            if (!(owner.visible && mesh.visible_)) {
                const auto scope = streaming_ ? (owner.level.index < levelAssets_.size()
                                                     ? levelAssets_[owner.level.index].Scope()
                                                     : Asset::AssetScope{})
                                              : assets_.Scope();
                const auto req = BuildSelectionRequest(scope, cand);
                RenderCore::RenderSelectionId probeId{};
                EngineRuntime::GameMeshSelectionTicket ticket{};
                result = meshSelections_->ReserveSelection(req, probeId, ticket);
                if (!result)
                    return result;
                (void)meshSelections_->CancelSelection(ticket);
                if (c.entity.IsValid())
                    (void)native_->SetDrawable(c.entity, false);
                mesh.selection_ = {};
                mesh.selectionClaimed_ = false;
                mesh.status_ = {};
                mesh.status_.state = PlayVisualState::NotRequested;
                return Core::RuntimeResult::Success();
            }
            result = ApplyMesh(c, mesh, {}, owner.visible, mesh.visible_);
            return result;
        }
        auto result = CheckVisual(mesh.visual_);
        if (result)
            result = ReserveTuple(mesh.visual_, false);
        if (!result)
            return result;
        result = ApplyMesh(c, mesh, mesh.visual_, records_[c.owner].visible, mesh.visible_);
        if (result) {
            mesh.visualMode_ = EmptyVisual(mesh.visual_) ? PlayMeshVisualMode::None
                                                         : PlayMeshVisualMode::LegacyPair;
            mesh.status_ = {};
            mesh.status_.state =
                EmptyVisual(mesh.visual_) ? PlayVisualState::None : PlayVisualState::NotRequested;
        }
        return result;
    }
    if (ObjectRuntime::ClassDescendsFrom(c.type, CameraComponent::StaticClass()))
        return CheckPerspective(static_cast<CameraComponent&>(*c.object).settings_);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::ReadMesh(const StaticMeshComponent& mesh,
                                             PlayVisual& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    out = mesh.visual_;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::SelectMesh(StaticMeshComponent& mesh, PlayVisual visual) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.fixedLayout_ || mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    result = CheckVisual(visual);
    if (!result)
        return result;
    if (SameVisual(mesh.visual_, visual))
        return Core::RuntimeResult::Success();
    result = ReserveTuple(visual, false);
    if (result)
        result = ApplyMesh(*c, mesh, visual, records_[c->owner].visible, mesh.visible_);
    if (!result) {
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
        return result;
    }
    mesh.visual_ = visual;
    mesh.visualMode_ =
        EmptyVisual(visual) ? PlayMeshVisualMode::None : PlayMeshVisualMode::LegacyPair;
    mesh.status_ = {};
    mesh.status_.state =
        EmptyVisual(visual) ? PlayVisualState::None : PlayVisualState::NotRequested;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::MeshVisibility(StaticMeshComponent& mesh, bool visible) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visible_ == visible)
        return Core::RuntimeResult::Success();
    result = ApplyMesh(*c, mesh, mesh.visual_, records_[c->owner].visible, visible);
    if (result)
        mesh.visible_ = visible;
    return result;
}

Core::RuntimeResult PlayWorldState::ReadMeshStatus(const StaticMeshComponent& mesh,
                                                   PlayVisualStatus& out) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    const auto* slot = arena_.OwnedSlot(key_);
    const bool stopped = c->phase == ComponentPhase::Ending ||
                         c->phase == ComponentPhase::Retiring ||
                         (slot && (slot->stage == Stage::Stop || slot->stage == Stage::Release));
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
        if (stopped) {
            out = mesh.status_;
            return Core::RuntimeResult::Success();
        }
        if (!mesh.selectionClaimed_ || !mesh.selection_.IsValid()) {
            PlayVisualStatus status{};
            status.state = PlayVisualState::NotRequested;
            const_cast<StaticMeshComponent&>(mesh).status_ = status;
            out = status;
            return Core::RuntimeResult::Success();
        }
        if (!meshSelections_) {
            out = {};
            out.state = PlayVisualState::Unavailable;
            return Core::RuntimeResult::Success();
        }
        const auto& owner = records_[c->owner];
        EngineRuntime::GameVisualQuery query{};
        query.sessionGeneration = session_;
        query.world = World::WorldId{key_.world};
        query.worldGeneration = key_.worldGeneration;
        query.sceneScope = streaming_ ? (owner.level.index < levelAssets_.size()
                                             ? levelAssets_[owner.level.index].Scope()
                                             : Asset::AssetScope{})
                                      : assets_.Scope();
        query.selection = ToRenderSelection(mesh.selection_);
        EngineRuntime::GameVisualObservation observed{};
        result = meshSelections_->QuerySelection(query, observed);
        if (!result)
            return result;
        PlayVisualStatus status{};
        result = TranslateObservation(query, observed, status);
        if (!result)
            return result;
        if (status.state == PlayVisualState::Failed && status.failingSlot < mesh.slotCount_) {
            const std::uint32_t bit = (1u << status.failingSlot);
            if ((mesh.instanceOverrideMask_ & bit) != 0u) {
                status.failingOrigin = PlayMaterialOverrideOrigin::InstanceOverride;
            } else if ((mesh.modelNodeMask_ & bit) != 0u) {
                status.failingOrigin = PlayMaterialOverrideOrigin::ModelNode;
            } else {
                status.failingOrigin = PlayMaterialOverrideOrigin::MeshDefault;
            }
        }
        const_cast<StaticMeshComponent&>(mesh).status_ = status;
        out = status;
        return Core::RuntimeResult::Success();
    }
    if (EmptyVisual(mesh.visual_)) {
        out = {};
        return Core::RuntimeResult::Success();
    }
    if (stopped) {
        out = mesh.status_;
        return Core::RuntimeResult::Success();
    }
    PlayVisualStatus status;
    result = ObserveVisual(records_[c->owner], mesh.visual_, status);
    if (!result)
        return result;
    // The native payload owns its bounded last observation, never an Asset scope.
    const_cast<StaticMeshComponent&>(mesh).status_ = status;
    out = status;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::SetSectionedMesh(StaticMeshComponent& mesh,
                                                     const PlayMeshSectionsSettings& settings) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::None)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    if (settings.overrides.count > settings.slotCount ||
        settings.overrides.count > Asset::kMaxMeshSlots)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Mesh.Selection");
    std::uint32_t ovrMask = 0;
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> overrides{};
    for (std::uint32_t k = 0; k < settings.overrides.count; ++k) {
        const auto& e = settings.overrides.entries[k];
        if (!e.key.IsValid() || !e.material.IsValid())
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Selection");
        std::uint32_t idx = 0;
        if (!FindSlotIndex(settings.slotKeys, settings.slotCount, e.key, idx) ||
            (ovrMask & (1u << idx)) != 0u)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Selection");
        ovrMask |= (1u << idx);
        overrides[idx] = e.material;
    }
    const SectionedCandidate cand{settings.mesh,
                                  settings.meshKey,
                                  settings.layoutRevision,
                                  settings.slotCount,
                                  settings.usedSlotMask,
                                  settings.modelNodeMask,
                                  ovrMask,
                                  settings.slotKeys,
                                  settings.baseMaterials,
                                  overrides};
    result = ValidateSectionedCandidate(cand, content_);
    if (result)
        result = CheckLogicalTupleCap(&mesh, {}, cand.mesh, cand.meshKey, cand.layoutRevision,
                                      cand.slotCount, cand.usedSlotMask, cand.instanceOverrideMask,
                                      cand.baseMaterials, cand.instanceOverrides);
    if (!result)
        return result;
    if (!meshSelections_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    const auto& owner = records_[c->owner];
    const auto scope = streaming_ ? (owner.level.index < levelAssets_.size()
                                         ? levelAssets_[owner.level.index].Scope()
                                         : Asset::AssetScope{})
                                  : assets_.Scope();
    const auto req = BuildSelectionRequest(scope, cand);
    RenderCore::RenderSelectionId newId{};
    EngineRuntime::GameMeshSelectionTicket ticket{};
    result = meshSelections_->ReserveSelection(req, newId, ticket);
    if (!result) {
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
        return result;
    }
    const bool needGpu = owner.visible && mesh.visible_;
    if (!needGpu) {
        (void)meshSelections_->CancelSelection(ticket);
        mesh.visualMode_ = PlayMeshVisualMode::SectionedMesh;
        mesh.fixedLayout_ = true;
        mesh.sectionedMesh_ = cand.mesh;
        mesh.sectionedMeshKey_ = cand.meshKey;
        mesh.layoutRevision_ = cand.layoutRevision;
        mesh.slotCount_ = cand.slotCount;
        mesh.usedSlotMask_ = cand.usedSlotMask;
        mesh.modelNodeMask_ = cand.modelNodeMask;
        mesh.instanceOverrideMask_ = cand.instanceOverrideMask;
        mesh.slotKeys_ = cand.slotKeys;
        mesh.baseMaterials_ = cand.baseMaterials;
        mesh.instanceOverrides_ = cand.instanceOverrides;
        mesh.selection_ = {};
        mesh.selectionClaimed_ = false;
        mesh.sectionedInitInvalid_ = false;
        mesh.status_ = {};
        mesh.status_.state = PlayVisualState::NotRequested;
        return Core::RuntimeResult::Success();
    }
    try {
        if (c->entity.IsValid()) {
            if (!native_->SetRenderContent(c->entity, {{}, {}, newId})) {
                (void)meshSelections_->CancelSelection(ticket);
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
            if (!native_->SetDrawable(c->entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)native_->SetDrawable(c->entity, false);
                (void)native_->SetRenderContent(c->entity, {});
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
                RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
        }
    } catch (...) {
        (void)meshSelections_->CancelSelection(ticket);
        if (c->entity.IsValid()) {
            (void)native_->SetDrawable(c->entity, false);
            (void)native_->SetRenderContent(c->entity, {});
        }
        auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
        return err;
    }
    result = meshSelections_->CommitSelection(ticket);
    if (!result) {
        if (c->entity.IsValid()) {
            (void)native_->SetDrawable(c->entity, false);
            (void)native_->SetRenderContent(c->entity, {});
        }
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
        return result;
    }
    mesh.visualMode_ = PlayMeshVisualMode::SectionedMesh;
    mesh.fixedLayout_ = true;
    mesh.sectionedMesh_ = cand.mesh;
    mesh.sectionedMeshKey_ = cand.meshKey;
    mesh.layoutRevision_ = cand.layoutRevision;
    mesh.slotCount_ = cand.slotCount;
    mesh.usedSlotMask_ = cand.usedSlotMask;
    mesh.modelNodeMask_ = cand.modelNodeMask;
    mesh.instanceOverrideMask_ = cand.instanceOverrideMask;
    mesh.slotKeys_ = cand.slotKeys;
    mesh.baseMaterials_ = cand.baseMaterials;
    mesh.instanceOverrides_ = cand.instanceOverrides;
    mesh.selection_ = ToSelectionToken(newId);
    mesh.selectionClaimed_ = true;
    mesh.sectionedInitInvalid_ = false;
    mesh.status_ = {};
    mesh.status_.state = PlayVisualState::NotRequested;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::ReadSectionedMeshStatus(const StaticMeshComponent& mesh,
                                                            PlayMeshSectionsStatus& out) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    PlayMeshSectionsStatus s{};
    s.mode = mesh.visualMode_;
    if (mesh.visualMode_ == PlayMeshVisualMode::LegacyPair) {
        s.mesh = mesh.visual_.mesh;
        if (mesh.legacySingleton_) {
            s.meshKey = mesh.sectionedMeshKey_;
            s.slotCount = mesh.slotCount_;
            s.usedSlotMask = mesh.usedSlotMask_;
            s.modelNodeMask = mesh.modelNodeMask_;
            s.instanceOverrideMask = mesh.instanceOverrideMask_;
        }
        PlayVisualStatus vs{};
        result = ReadMeshStatus(mesh, vs);
        if (!result)
            return result;
        s.ready = (vs.state == PlayVisualState::Ready);
        s.visual = vs;
        out = s;
        return Core::RuntimeResult::Success();
    }
    if (mesh.visualMode_ == PlayMeshVisualMode::None) {
        out = s;
        return Core::RuntimeResult::Success();
    }
    s.selection = mesh.selection_;
    s.mesh = mesh.sectionedMesh_;
    s.meshKey = mesh.sectionedMeshKey_;
    s.layoutRevision = mesh.layoutRevision_;
    s.slotCount = mesh.slotCount_;
    s.usedSlotMask = mesh.usedSlotMask_;
    s.modelNodeMask = mesh.modelNodeMask_;
    s.instanceOverrideMask = mesh.instanceOverrideMask_;
    PlayVisualStatus vs{};
    result = ReadMeshStatus(mesh, vs);
    if (!result)
        return result;
    s.ready = (vs.state == PlayVisualState::Ready);
    s.visual = vs;
    out = s;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::ReadMeshSlotCount(const StaticMeshComponent& mesh,
                                                      std::uint32_t& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    out = mesh.slotCount_;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::ReadMeshSlotState(const StaticMeshComponent& mesh,
                                                      std::uint32_t index,
                                                      PlayMaterialSlotState& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    if (index >= mesh.slotCount_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot");
    FillSlotState(mesh.slotKeys_, mesh.baseMaterials_, mesh.instanceOverrides_, mesh.usedSlotMask_,
                  mesh.modelNodeMask_, mesh.instanceOverrideMask_, index, out);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::FindMeshSlotState(const StaticMeshComponent& mesh,
                                                      std::string_view keyText,
                                                      PlayMaterialSlotState& out) const {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    Asset::MeshSlotKey key{};
    if (!Asset::TryMakeMeshSlotKey(keyText, key))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot");
    std::uint32_t idx = 0;
    if (!FindSlotIndex(mesh.slotKeys_, mesh.slotCount_, key, idx))
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Mesh.Slot");
    FillSlotState(mesh.slotKeys_, mesh.baseMaterials_, mesh.instanceOverrides_, mesh.usedSlotMask_,
                  mesh.modelNodeMask_, mesh.instanceOverrideMask_, idx, out);
    return Core::RuntimeResult::Success();
}

PlayMaterialSlotListResult PlayWorldState::ReadMeshSlotStates(const StaticMeshComponent& mesh,
                                                              PlayMaterialSlotState* out,
                                                              std::size_t capacity) const {
    if (capacity > 0 && !out)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot"),
                0, 0};
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return {result, 0, 0};
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return {Core::RuntimeResult::Success(), 0, 0};
    const std::size_t required = mesh.slotCount_;
    if (capacity < required)
        return {
            PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Mesh.Slot"),
            required, 0};
    for (std::uint32_t i = 0; i < mesh.slotCount_; ++i) {
        FillSlotState(mesh.slotKeys_, mesh.baseMaterials_, mesh.instanceOverrides_,
                      mesh.usedSlotMask_, mesh.modelNodeMask_, mesh.instanceOverrideMask_, i,
                      out[i]);
    }
    return {Core::RuntimeResult::Success(), required, required};
}

Core::RuntimeResult PlayWorldState::ApplyMeshOverrides(
    StaticMeshComponent& mesh, ComponentRecord& c, std::uint32_t newMask,
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& newOverrides) {
    if (mesh.legacySingleton_) {
        if ((newMask & ~1u) != 0u)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Slot");
        const PlayVisual nextVisual{
            mesh.sectionedMesh_, (newMask & 1u) != 0u ? newOverrides[0] : mesh.baseMaterials_[0]};
        auto r = CheckVisual(nextVisual);
        if (!r)
            return r;
        if (!SameVisual(mesh.visual_, nextVisual)) {
            r = ReserveTuple(nextVisual, false);
            if (r)
                r = ApplyMesh(c, mesh, nextVisual, records_[c.owner].visible, mesh.visible_);
            if (!r) {
                RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
                return r;
            }
            (void)ReserveTuple(nextVisual, true);
        }
        mesh.visual_ = nextVisual;
        mesh.instanceOverrideMask_ = newMask;
        mesh.instanceOverrides_ = newOverrides;
        mesh.status_ = {};
        mesh.status_.state = PlayVisualState::NotRequested;
        return Core::RuntimeResult::Success();
    }
    const auto oldCand = CandidateFromMesh(
        mesh, mesh.sectionedMesh_, mesh.sectionedMeshKey_, mesh.layoutRevision_, mesh.slotCount_,
        mesh.usedSlotMask_, mesh.modelNodeMask_, mesh.instanceOverrideMask_, mesh.slotKeys_,
        mesh.baseMaterials_, mesh.instanceOverrides_);
    const auto newCand =
        CandidateFromMesh(mesh, mesh.sectionedMesh_, mesh.sectionedMeshKey_, mesh.layoutRevision_,
                          mesh.slotCount_, mesh.usedSlotMask_, mesh.modelNodeMask_, newMask,
                          mesh.slotKeys_, mesh.baseMaterials_, newOverrides);
    auto r = ValidateSectionedCandidate(newCand, content_);
    if (!r)
        return r;
    const bool sameUsed = SameEffectiveUsedSelection(oldCand, newCand);
    const bool needGpu = records_[c.owner].visible && mesh.visible_ &&
                         c.phase != ComponentPhase::Ending && c.phase != ComponentPhase::Retiring;
    if (sameUsed && (!needGpu || (mesh.selectionClaimed_ && mesh.selection_.IsValid()))) {
        mesh.instanceOverrideMask_ = newMask;
        mesh.instanceOverrides_ = newOverrides;
        return Core::RuntimeResult::Success();
    }
    r = CheckLogicalTupleCap(&mesh, {}, newCand.mesh, newCand.meshKey, newCand.layoutRevision,
                             newCand.slotCount, newCand.usedSlotMask, newMask,
                             newCand.baseMaterials, newOverrides);
    if (!r)
        return r;
    if (!needGpu) {
        mesh.instanceOverrideMask_ = newMask;
        mesh.instanceOverrides_ = newOverrides;
        if (!sameUsed) {
            mesh.selection_ = {};
            mesh.status_ = {};
            mesh.status_.state = PlayVisualState::NotRequested;
        }
        return Core::RuntimeResult::Success();
    }
    if (!meshSelections_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    const auto& owner = records_[c.owner];
    const auto scope = streaming_ ? (owner.level.index < levelAssets_.size()
                                         ? levelAssets_[owner.level.index].Scope()
                                         : Asset::AssetScope{})
                                  : assets_.Scope();
    const auto req = BuildSelectionRequest(scope, newCand);
    RenderCore::RenderSelectionId newId{};
    EngineRuntime::GameMeshSelectionTicket ticket{};
    r = meshSelections_->ReserveSelection(req, newId, ticket);
    if (!r) {
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
        return r;
    }
    const auto oldSel = mesh.selection_;
    const bool hadClaim = mesh.selectionClaimed_;
    auto rollbackEntity = [&]() {
        if (c.entity.IsValid() && native_) {
            if (hadClaim && oldSel.IsValid()) {
                (void)native_->SetRenderContent(c.entity, {{}, {}, ToRenderSelection(oldSel)});
                (void)native_->SetDrawable(c.entity, true);
            } else {
                (void)native_->SetDrawable(c.entity, false);
                (void)native_->SetRenderContent(c.entity, {});
            }
        }
    };
    try {
        if (c.entity.IsValid()) {
            if (!native_->SetRenderContent(c.entity, {{}, {}, newId})) {
                (void)meshSelections_->CancelSelection(ticket);
                rollbackEntity();
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
            if (!native_->SetDrawable(c.entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                rollbackEntity();
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
                RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
        }
    } catch (...) {
        (void)meshSelections_->CancelSelection(ticket);
        rollbackEntity();
        auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
        return err;
    }
    r = meshSelections_->CommitSelection(ticket);
    if (!r) {
        rollbackEntity();
        RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
        return r;
    }
    mesh.instanceOverrideMask_ = newMask;
    mesh.instanceOverrides_ = newOverrides;
    mesh.selection_ = ToSelectionToken(newId);
    mesh.selectionClaimed_ = true;
    mesh.status_ = {};
    mesh.status_.state = PlayVisualState::NotRequested;
    if (hadClaim && oldSel.IsValid())
        (void)meshSelections_->ReleaseSelection(scope, ToRenderSelection(oldSel));
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::SetMeshMaterialOverride(StaticMeshComponent& mesh,
                                                            std::string_view keyText,
                                                            Asset::AssetId material) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    Asset::MeshSlotKey key{};
    if (!Asset::TryMakeMeshSlotKey(keyText, key) || !material.IsValid())
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot");
    std::uint32_t idx = 0;
    if (!FindSlotIndex(mesh.slotKeys_, mesh.slotCount_, key, idx))
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Mesh.Slot");
    if (!FindCatalogPayload(content_, material, Asset::AssetKind::Material))
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Mesh.Slot");
    auto newMask = mesh.instanceOverrideMask_ | (1u << idx);
    auto newOverrides = mesh.instanceOverrides_;
    newOverrides[idx] = material;
    return ApplyMeshOverrides(mesh, *c, newMask, newOverrides);
}

Core::RuntimeResult
PlayWorldState::SetMeshMaterialOverrides(StaticMeshComponent& mesh,
                                         const PlayMaterialOverrideBatch& batch) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    if (batch.count > mesh.slotCount_ || batch.count > Asset::kMaxMeshSlots)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot");
    auto newMask = mesh.instanceOverrideMask_;
    auto newOverrides = mesh.instanceOverrides_;
    std::uint32_t seen = 0;
    for (std::uint32_t k = 0; k < batch.count; ++k) {
        const auto& e = batch.entries[k];
        if (!e.key.IsValid() || !e.material.IsValid())
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Slot");
        std::uint32_t idx = 0;
        if (!FindSlotIndex(mesh.slotKeys_, mesh.slotCount_, e.key, idx))
            return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Mesh.Slot");
        if ((seen & (1u << idx)) != 0u)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Mesh.Slot");
        if (!FindCatalogPayload(content_, e.material, Asset::AssetKind::Material))
            return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Mesh.Slot");
        seen |= (1u << idx);
        newMask |= (1u << idx);
        newOverrides[idx] = e.material;
    }
    return ApplyMeshOverrides(mesh, *c, newMask, newOverrides);
}

Core::RuntimeResult PlayWorldState::ResetMeshMaterialOverride(StaticMeshComponent& mesh,
                                                              std::string_view keyText) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    Asset::MeshSlotKey key{};
    if (!Asset::TryMakeMeshSlotKey(keyText, key))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot");
    std::uint32_t idx = 0;
    if (!FindSlotIndex(mesh.slotKeys_, mesh.slotCount_, key, idx))
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Mesh.Slot");
    if ((mesh.instanceOverrideMask_ & (1u << idx)) == 0u)
        return Core::RuntimeResult::Success();
    auto newMask = mesh.instanceOverrideMask_ & ~(1u << idx);
    auto newOverrides = mesh.instanceOverrides_;
    newOverrides[idx] = {};
    return ApplyMeshOverrides(mesh, *c, newMask, newOverrides);
}

Core::RuntimeResult PlayWorldState::ClearMeshMaterialOverrides(StaticMeshComponent& mesh) {
    ComponentRecord* c = nullptr;
    auto result = CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    if (mesh.instanceOverrideMask_ == 0u)
        return Core::RuntimeResult::Success();
    return ApplyMeshOverrides(mesh, *c, 0u, {});
}

Core::RuntimeResult PlayWorldState::ObserveVisual(const Record& record, PlayVisual visual,
                                                  PlayVisualStatus& status) {
    if (!visualStatus_) {
        status.state = PlayVisualState::Unavailable;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameVisualQuery query;
    query.sessionGeneration = session_;
    query.world = World::WorldId{key_.world};
    query.worldGeneration = key_.worldGeneration;
    query.sceneScope = streaming_ ? levelAssets_[record.level.index].Scope() : assets_.Scope();
    query.mesh = visual.mesh;
    query.material = visual.material;
    EngineRuntime::GameVisualObservation observed;
    auto result = visualStatus_->Query(query, observed);
    if (!result)
        return result;
    return TranslateObservation(query, observed, status);
}

Core::RuntimeResult PlayWorldState::ApplyVisual(Record& record, PlayVisual visual, bool visible) {
    if (!record.entity.IsValid())
        return Core::RuntimeResult::Success();
    if (!native_->IsAlive(record.entity))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Visual.Entity");
    try {
        if (!visible || EmptyVisual(visual)) {
            if (!native_->SetDrawable(record.entity, false))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
        } else {
            if (!native_->SetRenderContent(record.entity, {visual.mesh, visual.material}))
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Entity");
            if (!native_->SetDrawable(record.entity, true))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
        }
    } catch (...) {
        // A failed insertion cannot change the old visible state. Hidden
        // entities must not retain a newly staged content record on rejection.
        if (!record.visible || EmptyVisual(record.visual))
            (void)native_->SetDrawable(record.entity, false);
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.Visual.Entity");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayWorldState::SelectVisual(PlayObject& object, PlayVisual visual) {
    Record* record = nullptr;
    auto result = MutableActor(object, record);
    if (!result)
        return result;
    result = CheckVisual(visual);
    if (!result)
        return result;
    if (SameVisual(record->visual, visual))
        return Core::RuntimeResult::Success();
    result = ReserveTuple(visual, false);
    if (!result)
        return result;
    result = ApplyVisual(*record, visual, record->visible);
    if (!result)
        return result;
    (void)ReserveTuple(visual, true);
    record->visual = visual;
    record->visualStatus = {};
    record->visualStatus.state =
        EmptyVisual(visual) ? PlayVisualState::None : PlayVisualState::NotRequested;
    object.finalVisual_ = record->visualStatus;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::AvailableVisuals(PlayVisualChoices& out) const {
    if (!content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
    PlayVisualChoices choices;
    for (const auto& f : content_->Files()) {
        if (f.payload.kind == Asset::AssetKind::Mesh)
            choices.meshes[choices.meshCount++] = f.payload.id;
        if (f.payload.kind == Asset::AssetKind::Material)
            choices.materials[choices.materialCount++] = f.payload.id;
    }
    out = choices;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::StartupVisual(PlayVisual& out) const {
    if (!content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.StartupVisual");
    PlayVisual visual;
    for (const auto& file : content_->Files()) {
        if (file.payload.kind == Asset::AssetKind::Mesh)
            visual.mesh = file.payload.id;
        if (file.payload.kind == Asset::AssetKind::Material)
            visual.material = file.payload.id;
    }
    auto result = CheckVisual(visual);
    if (!result || EmptyVisual(visual))
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.StartupVisual");
    out = visual;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ReadVisualStatus(const PlayObject& object,
                                                     PlayVisualStatus& out) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code = arena_.CheckCode(ObjectKey(object), Operation::OwnRead);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    if (object.record_ >= limits_.maxObjects)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record = records_[object.record_];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto* slot = arena_.OwnedSlot(key_);
    if (EmptyVisual(record.visual)) {
        out = {};
        return Core::RuntimeResult::Success();
    }
    if (slot->stage == Stage::Stop || slot->stage == Stage::Release) {
        out = record.visualStatus;
        return Core::RuntimeResult::Success();
    }
    PlayVisualStatus status;
    auto observed = ObserveVisual(record, record.visual, status);
    if (!observed)
        return observed;
    if (diagnostics_ && (record.visualStatus.state != status.state ||
                         record.visualStatus.deviceEpoch != status.deviceEpoch ||
                         record.visualStatus.surfaceGeneration != status.surfaceGeneration)) {
        std::array<char, 33> mesh{}, material{};
        const char hex[] = "0123456789abcdef";
        for (std::size_t i = 0; i < 16; ++i) {
            mesh[i * 2] = hex[record.visual.mesh.bytes[i] >> 4];
            mesh[i * 2 + 1] = hex[record.visual.mesh.bytes[i] & 15];
            material[i * 2] = hex[record.visual.material.bytes[i] >> 4];
            material[i * 2 + 1] = hex[record.visual.material.bytes[i] & 15];
        }
        const char* states[] = {"None",  "NotRequested", "Loading",
                                "Ready", "Failed",       "Unavailable"};
        std::array<char, 512> message{};
        (void)std::snprintf(
            message.data(), message.size(),
            "obj=%llu:%u:%u;session=%llu;world=%llu:%llu;mesh=%s;material=%s;state=%s;code=%u;stage=%u;frame=%llu;device=%llu;surface=%llu",
            static_cast<unsigned long long>(record.id.domain), record.id.index,
            record.id.generation, static_cast<unsigned long long>(session_),
            static_cast<unsigned long long>(key_.world),
            static_cast<unsigned long long>(key_.worldGeneration), mesh.data(), material.data(),
            states[static_cast<unsigned>(status.state)], static_cast<unsigned>(status.code),
            status.stage, static_cast<unsigned long long>(status.frame),
            static_cast<unsigned long long>(status.deviceEpoch),
            static_cast<unsigned long long>(status.surfaceGeneration));
        diagnostics_->Record("Play.Visual", message.data());
    }
    record.visualStatus = status;
    record.object->finalVisual_ = status;
    out = status;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SelectViewpoint(PlayViewpoint value) {
    if (!SameScope(value.object))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Viewpoint");
    auto* record = Locate(value.object);
    if (!record || record->phase == RecordPhase::Ending || record->phase == RecordPhase::Retiring)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Viewpoint");
    auto projection = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    auto result = RenderCore::TryMakePerspective(value.verticalFovRadians, 1, value.nearPlane,
                                                 value.farPlane, projection);
    if (!result)
        return result;
    result = RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(record->transform), view);
    if (!result)
        return result;
    viewpoint_ = value;
    camera_ = {};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::SelectCamera(PlayComponentRef ref) {
    if (!SameScope(ref.Owner()))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Selection");
    auto* c = LocateComponent(ref);
    auto* owner = Locate(ref.Owner());
    if (!c || !owner || !c->object ||
        !ObjectRuntime::ClassDescendsFrom(c->type, CameraComponent::StaticClass()))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Selection");
    if (c->phase != ComponentPhase::Ready || owner->phase != RecordPhase::Ready ||
        !native_->IsLevelPublished(owner->level))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Camera.Selection");
    auto& camera = static_cast<CameraComponent&>(*c->object);
    auto result = CheckPerspective(camera.settings_);
    if (!result)
        return result;
    auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    result = ReadSceneWorld(camera, world);
    if (result)
        result = RenderCore::TryMakeViewFromWorld(world, view);
    if (!result)
        return result;
    camera_ = ref;
    viewpoint_ = {};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::StageStartupCamera(PlayComponentRef ref) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!streaming_ || ready_ || candidate_.IsValid() || !adapter_ || !SameScope(ref.Owner()))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Camera.Startup");
    auto* c = LocateComponent(ref);
    auto* owner = Locate(ref.Owner());
    bool main = false;
    if (owner)
        for (const auto& info : adapter_->levelInfo_)
            if (info.levelAsset == adapter_->activeOpening_.level &&
                NativeLevel(info.instance) == owner->level)
                main = true;
    if (!main || !c || !c->object || c->phase != ComponentPhase::Ready ||
        owner->phase != RecordPhase::Ready || !native_->IsLevelOpen(owner->level) ||
        !ObjectRuntime::ClassDescendsFrom(c->type, CameraComponent::StaticClass()))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Startup");
    const auto& camera = static_cast<const CameraComponent&>(*c->object);
    auto result = CheckPerspective(camera.settings_);
    if (!result)
        return result;
    auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    if (!native_->GetWorldMatrix(c->entity, world))
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Camera.Startup");
    result = RenderCore::TryMakeViewFromWorld(world, view);
    if (!result)
        return result;
    camera_ = ref;
    viewpoint_ = {};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::ClearViewpoint() {
    viewpoint_ = {};
    camera_ = {};
    return Core::RuntimeResult::Success();
}
EngineRuntime::ViewpointDesc PlayWorldState::NativeViewpoint() const noexcept {
    if (!arena_.OnOwnerThread())
        return {};
    if (!native_ || closing_)
        return {};
    if (streaming_ && !ready_)
        return {}; // retain the private main startup selection until publication
    if (camera_.IsValid()) {
        auto* c = LocateComponent(camera_);
        auto* owner = Locate(camera_.Owner());
        auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
        if (!c || !owner || c->phase != ComponentPhase::Ready ||
            owner->phase != RecordPhase::Ready || !native_->IsLevelPublished(owner->level) ||
            !native_->IsAlive(c->entity) || !native_->GetWorldMatrix(c->entity, world) ||
            !RenderCore::TryMakeViewFromWorld(world, view)) {
            camera_ = {};
            return {};
        }
        const auto& lens = static_cast<const CameraComponent&>(*c->object).settings_;
        return {c->entity, lens.verticalFovRadians, lens.nearPlane, lens.farPlane};
    }
    if (!viewpoint_.object.IsValid())
        return {};
    auto* record = Locate(viewpoint_.object);
    if (!record || record->phase != RecordPhase::Ready || !native_->IsAlive(record->entity) ||
        (streaming_ && !native_->IsLevelPublished(record->level)))
        return {};
    return {record->entity, viewpoint_.verticalFovRadians, viewpoint_.nearPlane,
            viewpoint_.farPlane};
}
}
