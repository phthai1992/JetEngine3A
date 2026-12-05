#include "StaticMeshDomain.h"
#include "StaticMeshDomainHelpers.h"
#include "DrawableStorage.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"
#include "World.h"

namespace JetEngine::GameFramework::Detail {

Core::RuntimeResult StaticMeshDomain::SetSectionedMesh(StaticMeshComponent& mesh,
                                                       const PlayMeshSectionsSettings& settings) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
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
    result = ValidateSectionedCandidate(cand, worldState_->content_);
    if (result)
        result = CheckLogicalTupleCap(&mesh, {}, cand.mesh, cand.meshKey, cand.layoutRevision,
                                      cand.slotCount, cand.usedSlotMask, cand.instanceOverrideMask,
                                      cand.baseMaterials, cand.instanceOverrides);
    if (!result)
        return result;
    if (!meshSelections_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    auto* drawables = Drawables();
    if (!drawables)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Visual.Entity");
    const auto& owner = worldState_->records_[c->owner];
    const auto scope = worldState_->streaming_ ? (owner.level.index <
                                                       worldState_->levelAssets_.size()
                                                       ? worldState_->levelAssets_[owner.level.index].Scope()
                                                       : Asset::AssetScope{})
                                                : worldState_->assets_.Scope();
    const auto req = BuildSelectionRequest(scope, cand);
    RenderCore::RenderSelectionId newId{};
    EngineRuntime::GameMeshSelectionTicket ticket{};
    result = meshSelections_->ReserveSelection(req, newId, ticket);
    if (!result) {
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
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
            if (!drawables->SetRenderContent(c->entity, {{}, {}, newId})) {
                (void)meshSelections_->CancelSelection(ticket);
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
            if (!drawables->SetDrawable(c->entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)drawables->SetDrawable(c->entity, false);
                (void)drawables->SetRenderContent(c->entity, {});
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
                worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
        }
    } catch (...) {
        (void)meshSelections_->CancelSelection(ticket);
        if (c->entity.IsValid()) {
            (void)drawables->SetDrawable(c->entity, false);
            (void)drawables->SetRenderContent(c->entity, {});
        }
        auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
        return err;
    }
    result = meshSelections_->CommitSelection(ticket);
    if (!result) {
        if (c->entity.IsValid()) {
            (void)drawables->SetDrawable(c->entity, false);
            (void)drawables->SetRenderContent(c->entity, {});
        }
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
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

Core::RuntimeResult StaticMeshDomain::ReadSectionedMeshStatus(const StaticMeshComponent& mesh,
                                                              PlayMeshSectionsStatus& out) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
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

Core::RuntimeResult StaticMeshDomain::ReadMeshSlotCount(const StaticMeshComponent& mesh,
                                                        std::uint32_t& out) const {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    out = mesh.slotCount_;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::ReadMeshSlotState(const StaticMeshComponent& mesh,
                                                        std::uint32_t index,
                                                        PlayMaterialSlotState& out) const {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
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

Core::RuntimeResult StaticMeshDomain::FindMeshSlotState(const StaticMeshComponent& mesh,
                                                        std::string_view keyText,
                                                        PlayMaterialSlotState& out) const {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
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

PlayMaterialSlotListResult StaticMeshDomain::ReadMeshSlotStates(const StaticMeshComponent& mesh,
                                                                PlayMaterialSlotState* out,
                                                                std::size_t capacity) const {
    if (capacity > 0 && !out)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Mesh.Slot"),
                0, 0};
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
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

Core::RuntimeResult StaticMeshDomain::ApplyMeshOverrides(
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
                r = ApplyMesh(c, mesh, nextVisual, worldState_->records_[c.owner].visible,
                              mesh.visible_);
            if (!r) {
                worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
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
    auto r = ValidateSectionedCandidate(newCand, worldState_->content_);
    if (!r)
        return r;
    const bool sameUsed = SameEffectiveUsedSelection(oldCand, newCand);
    const bool needGpu = worldState_->records_[c.owner].visible && mesh.visible_ &&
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
    auto* drawables = Drawables();
    if (!drawables)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Visual.Entity");
    const auto& owner = worldState_->records_[c.owner];
    const auto scope = worldState_->streaming_ ? (owner.level.index <
                                                       worldState_->levelAssets_.size()
                                                       ? worldState_->levelAssets_[owner.level.index].Scope()
                                                       : Asset::AssetScope{})
                                                : worldState_->assets_.Scope();
    const auto req = BuildSelectionRequest(scope, newCand);
    RenderCore::RenderSelectionId newId{};
    EngineRuntime::GameMeshSelectionTicket ticket{};
    r = meshSelections_->ReserveSelection(req, newId, ticket);
    if (!r) {
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
        return r;
    }
    const auto oldSel = mesh.selection_;
    const bool hadClaim = mesh.selectionClaimed_;
    auto rollbackEntity = [&]() {
        if (c.entity.IsValid()) {
            if (hadClaim && oldSel.IsValid()) {
                (void)drawables->SetRenderContent(c.entity, {{}, {}, ToRenderSelection(oldSel)});
                (void)drawables->SetDrawable(c.entity, true);
            } else {
                (void)drawables->SetDrawable(c.entity, false);
                (void)drawables->SetRenderContent(c.entity, {});
            }
        }
    };
    try {
        if (c.entity.IsValid()) {
            if (!drawables->SetRenderContent(c.entity, {{}, {}, newId})) {
                (void)meshSelections_->CancelSelection(ticket);
                rollbackEntity();
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
            if (!drawables->SetDrawable(c.entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                rollbackEntity();
                auto err = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
                worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
                return err;
            }
        }
    } catch (...) {
        (void)meshSelections_->CancelSelection(ticket);
        rollbackEntity();
        auto err = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, err);
        return err;
    }
    r = meshSelections_->CommitSelection(ticket);
    if (!r) {
        rollbackEntity();
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, r);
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

Core::RuntimeResult StaticMeshDomain::SetMeshMaterialOverride(StaticMeshComponent& mesh,
                                                              std::string_view keyText,
                                                              Asset::AssetId material) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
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
    if (!FindCatalogPayload(worldState_->content_, material, Asset::AssetKind::Material))
        return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Mesh.Slot");
    auto newMask = mesh.instanceOverrideMask_ | (1u << idx);
    auto newOverrides = mesh.instanceOverrides_;
    newOverrides[idx] = material;
    return ApplyMeshOverrides(mesh, *c, newMask, newOverrides);
}

Core::RuntimeResult
StaticMeshDomain::SetMeshMaterialOverrides(StaticMeshComponent& mesh,
                                           const PlayMaterialOverrideBatch& batch) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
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
        if (!FindCatalogPayload(worldState_->content_, e.material, Asset::AssetKind::Material))
            return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid, "Play.Mesh.Slot");
        seen |= (1u << idx);
        newMask |= (1u << idx);
        newOverrides[idx] = e.material;
    }
    return ApplyMeshOverrides(mesh, *c, newMask, newOverrides);
}

Core::RuntimeResult StaticMeshDomain::ResetMeshMaterialOverride(StaticMeshComponent& mesh,
                                                                std::string_view keyText) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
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

Core::RuntimeResult StaticMeshDomain::ClearMeshMaterialOverrides(StaticMeshComponent& mesh) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visualMode_ != PlayMeshVisualMode::SectionedMesh && !mesh.legacySingleton_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    if (mesh.instanceOverrideMask_ == 0u)
        return Core::RuntimeResult::Success();
    return ApplyMeshOverrides(mesh, *c, 0u, {});
}

} // namespace JetEngine::GameFramework::Detail
