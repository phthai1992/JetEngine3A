#include "StaticMeshDomain.h"
#include "StaticMeshDomainHelpers.h"
#include "DrawableStorage.h"
#include "PlayInternalAccess.h"
#include "PlayWorldState.h"
#include "World.h"
#include <cstdio>

namespace JetEngine::GameFramework::Detail {

const ObjectRuntime::ClassInfo* StaticMeshDomain::HandledClass() const noexcept {
    return &StaticMeshComponent::StaticClass();
}

void StaticMeshDomain::BindWorld(const DomainBindContext& context) noexcept {
    worldState_ = context.worldState;
    nativeWorld_ = context.nativeWorld;
    visualStatus_ = context.visualStatus;
    meshSelections_ = context.meshSelections;
    tupleCount_ = 0;
    tuples_ = {};
}

void StaticMeshDomain::UnbindWorld() noexcept {
    worldState_ = nullptr;
    nativeWorld_ = nullptr;
    visualStatus_ = nullptr;
    meshSelections_ = nullptr;
    tupleCount_ = 0;
    tuples_ = {};
}

World::DrawableStorage* StaticMeshDomain::Drawables() const noexcept {
    return nativeWorld_ ? nativeWorld_->Storage<World::DrawableStorage>(World::kDrawableStorageSlot)
                        : nullptr;
}

Core::RuntimeResult StaticMeshDomain::OnComponentPrepare(ComponentRecord& record) {
    if (!record.object ||
        !ObjectRuntime::ClassDescendsFrom(record.type, StaticMeshComponent::StaticClass()))
        return Core::RuntimeResult::Success();
    auto& mesh = static_cast<StaticMeshComponent&>(*record.object);
    if (mesh.sectionedInitInvalid_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Mesh.Selection");
    if (mesh.legacySingleton_) {
        if (!FindCatalogPayload(worldState_->content_, mesh.sectionedMesh_, Asset::AssetKind::Mesh,
                                &mesh.sectionedMeshKey_) ||
            !FindCatalogPayload(worldState_->content_, mesh.baseMaterials_[0],
                                Asset::AssetKind::Material))
            return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                           "Play.Mesh.Selection");
    }
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
        const auto cand =
            CandidateFromMesh(mesh, mesh.sectionedMesh_, mesh.sectionedMeshKey_,
                              mesh.layoutRevision_, mesh.slotCount_, mesh.usedSlotMask_,
                              mesh.modelNodeMask_, mesh.instanceOverrideMask_, mesh.slotKeys_,
                              mesh.baseMaterials_, mesh.instanceOverrides_);
        auto result = ValidateSectionedCandidate(cand, worldState_->content_);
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
        const auto& owner = worldState_->records_[record.owner];
        if (!(owner.visible && mesh.visible_)) {
            const auto scope = worldState_->streaming_ ? (owner.level.index <
                                                               worldState_->levelAssets_.size()
                                                               ? worldState_->levelAssets_[owner.level.index].Scope()
                                                               : Asset::AssetScope{})
                                                        : worldState_->assets_.Scope();
            const auto req = BuildSelectionRequest(scope, cand);
            RenderCore::RenderSelectionId probeId{};
            EngineRuntime::GameMeshSelectionTicket ticket{};
            result = meshSelections_->ReserveSelection(req, probeId, ticket);
            if (!result)
                return result;
            (void)meshSelections_->CancelSelection(ticket);
            if (record.entity.IsValid()) {
                auto* drawables = Drawables();
                if (drawables)
                    (void)drawables->SetDrawable(record.entity, false);
            }
            mesh.selection_ = {};
            mesh.selectionClaimed_ = false;
            mesh.status_ = {};
            mesh.status_.state = PlayVisualState::NotRequested;
            return Core::RuntimeResult::Success();
        }
        result = ApplyMesh(record, mesh, {}, owner.visible, mesh.visible_);
        return result;
    }
    auto result = CheckVisual(mesh.visual_);
    if (result)
        result = ReserveTuple(mesh.visual_, false);
    if (!result)
        return result;
    result = ApplyMesh(record, mesh, mesh.visual_, worldState_->records_[record.owner].visible,
                       mesh.visible_);
    if (result) {
        mesh.visualMode_ = EmptyVisual(mesh.visual_) ? PlayMeshVisualMode::None
                                                     : PlayMeshVisualMode::LegacyPair;
        mesh.status_ = {};
        mesh.status_.state =
            EmptyVisual(mesh.visual_) ? PlayVisualState::None : PlayVisualState::NotRequested;
    }
    return result;
}

void StaticMeshDomain::OnComponentEnd(ComponentRecord& record) noexcept {
    if (record.entity.IsValid() && Drawables())
        (void)Drawables()->SetDrawable(record.entity, false);
    ReleaseMeshSelection(record);
}

Core::RuntimeResult StaticMeshDomain::OnOwnerPrepare(std::uint32_t ownerIndex) {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects)
        return Core::RuntimeResult::Success();
    auto& rec = worldState_->records_[ownerIndex];
    return ApplyVisual(rec, rec.visual, rec.visible);
}

Core::RuntimeResult StaticMeshDomain::OnOwnerVisibilityChanged(std::uint32_t ownerIndex,
                                                               bool visible) {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects)
        return Core::RuntimeResult::Success();
    auto& owner = worldState_->records_[ownerIndex];
    auto result = ApplyVisual(owner, owner.visual, visible);
    if (!result)
        return result;
    const auto* links = worldState_->components_.Owner(
        static_cast<std::uint32_t>(&owner - worldState_->records_.get()));
    for (auto i = links->first; i != UINT32_MAX; i = worldState_->components_.records_[i].nextOwner) {
        auto& c = worldState_->components_.records_[i];
        if (!c.object ||
            !ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()) ||
            c.phase == ComponentPhase::Ending || c.phase == ComponentPhase::Retiring)
            continue;
        auto& mesh = static_cast<StaticMeshComponent&>(*c.object);
        result = ApplyMesh(c, mesh, mesh.visual_, visible, mesh.visible_);
        if (!result) {
            // Commit the logical owner flag only after all technical lanes
            // succeed. Roll back earlier lanes using their retained selections.
            (void)ApplyVisual(owner, owner.visual, owner.visible);
            for (auto j = links->first; j != i; j = worldState_->components_.records_[j].nextOwner) {
                auto& previous = worldState_->components_.records_[j];
                if (!previous.object || previous.phase == ComponentPhase::Ending ||
                    previous.phase == ComponentPhase::Retiring ||
                    !ObjectRuntime::ClassDescendsFrom(previous.type,
                                                      StaticMeshComponent::StaticClass()))
                    continue;
                auto& old = static_cast<StaticMeshComponent&>(*previous.object);
                (void)ApplyMesh(previous, old, old.visual_, owner.visible, old.visible_);
            }
            return result;
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::OnOwnerValidateVisual(PlayVisual visual) const {
    return CheckVisual(visual);
}

Core::RuntimeResult StaticMeshDomain::OnOwnerReserveVisual(PlayVisual visual, bool apply) {
    return ReserveTuple(visual, apply);
}

void StaticMeshDomain::OnOwnerDetaching(std::uint32_t ownerIndex) noexcept {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects)
        return;
    const auto& rec = worldState_->records_[ownerIndex];
    if (rec.entity.IsValid() && Drawables())
        (void)Drawables()->SetDrawable(rec.entity, false);
}

Core::RuntimeResult StaticMeshDomain::ReadMesh(const StaticMeshComponent& mesh,
                                               PlayVisual& out) const {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported, "Play.Mesh.Sections");
    out = mesh.visual_;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::SelectMesh(StaticMeshComponent& mesh, PlayVisual visual) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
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
        result = ApplyMesh(*c, mesh, visual, worldState_->records_[c->owner].visible, mesh.visible_);
    if (!result) {
        worldState_->RememberComponent(mesh.Reference(), ComponentFailureStage::Visual, result);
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

Core::RuntimeResult StaticMeshDomain::MeshVisibility(StaticMeshComponent& mesh, bool visible) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::Mutate, c);
    if (!result)
        return result;
    if (mesh.visible_ == visible)
        return Core::RuntimeResult::Success();
    result = ApplyMesh(*c, mesh, mesh.visual_, worldState_->records_[c->owner].visible, visible);
    if (result)
        mesh.visible_ = visible;
    return result;
}

Core::RuntimeResult StaticMeshDomain::ReadMeshStatus(const StaticMeshComponent& mesh,
                                                     PlayVisualStatus& out) {
    ComponentRecord* c = nullptr;
    auto result = worldState_->CheckScene(mesh, Operation::OwnRead, c);
    if (!result)
        return result;
    const auto* slot = worldState_->arena_.OwnedSlot(worldState_->key_);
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
        const auto& owner = worldState_->records_[c->owner];
        EngineRuntime::GameVisualQuery query{};
        query.sessionGeneration = worldState_->session_;
        query.world = World::WorldId{worldState_->key_.world};
        query.worldGeneration = worldState_->key_.worldGeneration;
        query.sceneScope = worldState_->streaming_ ? (owner.level.index <
                                                           worldState_->levelAssets_.size()
                                                           ? worldState_->levelAssets_[owner.level.index].Scope()
                                                           : Asset::AssetScope{})
                                                     : worldState_->assets_.Scope();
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
    result = ObserveVisual(worldState_->records_[c->owner], mesh.visual_, status);
    if (!result)
        return result;
    // The native payload owns its bounded last observation, never an Asset scope.
    const_cast<StaticMeshComponent&>(mesh).status_ = status;
    out = status;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::CheckVisual(PlayVisual visual) const {
    if (EmptyVisual(visual))
        return Core::RuntimeResult::Success();
    if (!visual.mesh.IsValid() || !visual.material.IsValid() || !worldState_->content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Visual.Selection");
    bool mesh = false, material = false;
    for (const auto& file : worldState_->content_->Files()) {
        if (file.payload.id == visual.mesh && file.payload.kind == Asset::AssetKind::Mesh)
            mesh = true;
        if (file.payload.id == visual.material && file.payload.kind == Asset::AssetKind::Material)
            material = true;
    }
    return mesh && material ? Core::RuntimeResult::Success()
                            : PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                                      "Play.Visual.Selection");
}

Core::RuntimeResult StaticMeshDomain::CheckLogicalTupleCap(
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
        if (total() >= worldState_->limits_.maxVisualTuples || legacyCount >= legacyLive.size())
            return false;
        legacyLive[legacyCount++] = v;
        return true;
    };
    auto addSectioned = [&](const SectionedCandidate& cand) {
        for (unsigned j = 0; j < sectionedCount; ++j)
            if (SameEffectiveUsedSelection(sectionedLive[j], cand))
                return true;
        if (total() >= worldState_->limits_.maxVisualTuples || sectionedCount >= sectionedLive.size())
            return false;
        sectionedLive[sectionedCount++] = cand;
        return true;
    };
    for (std::uint32_t i = 0; i < worldState_->orderCount_; ++i) {
        if (!addLegacy(worldState_->records_[worldState_->order_[i]].visual))
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Tuples");
    }
    for (std::uint32_t i = 0; i < worldState_->components_.orderCount_; ++i) {
        const auto& c = worldState_->components_.records_[worldState_->components_.order_[i]];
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

Core::RuntimeResult StaticMeshDomain::ReserveTuple(PlayVisual visual, bool) {
    if (EmptyVisual(visual))
        return Core::RuntimeResult::Success();
    return CheckLogicalTupleCap(nullptr, visual, {}, {}, 0, 0, 0, 0, {}, {});
}

void StaticMeshDomain::ReleaseMeshSelection(ComponentRecord& c) noexcept {
    if (!c.object || !ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()))
        return;
    auto& mesh = static_cast<StaticMeshComponent&>(*c.object);
    if (mesh.selectionClaimed_ && mesh.selection_.IsValid() && meshSelections_ &&
        c.owner < worldState_->limits_.maxObjects) {
        const auto& owner = worldState_->records_[c.owner];
        const auto scope = worldState_->streaming_ ? (owner.level.index <
                                                           worldState_->levelAssets_.size()
                                                           ? worldState_->levelAssets_[owner.level.index].Scope()
                                                           : Asset::AssetScope{})
                                                     : worldState_->assets_.Scope();
        if (scope.IsValid())
            (void)meshSelections_->ReleaseSelection(scope, ToRenderSelection(mesh.selection_));
    }
    mesh.selectionClaimed_ = false;
}

Core::RuntimeResult StaticMeshDomain::ApplyMesh(ComponentRecord& c, StaticMeshComponent& mesh,
                                                PlayVisual visual, bool ownerVisible,
                                                bool localVisible) {
    if (mesh.visualMode_ == PlayMeshVisualMode::SectionedMesh) {
        if (!c.entity.IsValid())
            return Core::RuntimeResult::Success();
        auto* drawables = Drawables();
        if (!drawables || !nativeWorld_->IsAlive(c.entity))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Visual.Entity");
        const auto& owner = worldState_->records_[c.owner];
        const auto scope = worldState_->streaming_ ? (owner.level.index <
                                                           worldState_->levelAssets_.size()
                                                           ? worldState_->levelAssets_[owner.level.index].Scope()
                                                           : Asset::AssetScope{})
                                                     : worldState_->assets_.Scope();
        const bool wantVisible = ownerVisible && localVisible &&
                                 c.phase != ComponentPhase::Ending &&
                                 c.phase != ComponentPhase::Retiring;
        if (!wantVisible) {
            if (!drawables->SetDrawable(c.entity, false))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
            (void)drawables->SetRenderContent(c.entity, {});
            ReleaseMeshSelection(c);
            return Core::RuntimeResult::Success();
        }
        if (mesh.selectionClaimed_ && mesh.selection_.IsValid()) {
            try {
                if (!drawables->SetRenderContent(
                        c.entity, {{}, {}, ToRenderSelection(mesh.selection_)}))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                                   "Play.Visual.Entity");
                if (!drawables->SetDrawable(c.entity, true))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Visual.Entity");
            } catch (...) {
                (void)drawables->SetDrawable(c.entity, false);
                (void)drawables->SetRenderContent(c.entity, {});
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
            if (!drawables->SetRenderContent(c.entity, {{}, {}, selId})) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)drawables->SetDrawable(c.entity, false);
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Entity");
            }
            if (!drawables->SetDrawable(c.entity, true)) {
                (void)meshSelections_->CancelSelection(ticket);
                (void)drawables->SetDrawable(c.entity, false);
                (void)drawables->SetRenderContent(c.entity, {});
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
            }
        } catch (...) {
            (void)meshSelections_->CancelSelection(ticket);
            (void)drawables->SetDrawable(c.entity, false);
            (void)drawables->SetRenderContent(c.entity, {});
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Visual.Entity");
        }
        auto commitRes = meshSelections_->CommitSelection(ticket);
        if (!commitRes) {
            (void)drawables->SetDrawable(c.entity, false);
            (void)drawables->SetRenderContent(c.entity, {});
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
    lane.visible = worldState_->records_[c.owner].visible && mesh.visible_;
    return ApplyVisual(lane, visual, ownerVisible && localVisible);
}

Core::RuntimeResult StaticMeshDomain::ObserveVisual(const Record& record, PlayVisual visual,
                                                    PlayVisualStatus& status) {
    if (!visualStatus_) {
        status.state = PlayVisualState::Unavailable;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameVisualQuery query;
    query.sessionGeneration = worldState_->session_;
    query.world = World::WorldId{worldState_->key_.world};
    query.worldGeneration = worldState_->key_.worldGeneration;
    query.sceneScope = worldState_->streaming_ ? worldState_->levelAssets_[record.level.index].Scope()
                                                 : worldState_->assets_.Scope();
    query.mesh = visual.mesh;
    query.material = visual.material;
    EngineRuntime::GameVisualObservation observed;
    auto result = visualStatus_->Query(query, observed);
    if (!result)
        return result;
    return TranslateObservation(query, observed, status);
}

Core::RuntimeResult StaticMeshDomain::ApplyVisual(Record& record, PlayVisual visual, bool visible) {
    if (!record.entity.IsValid())
        return Core::RuntimeResult::Success();
    if (!nativeWorld_->IsAlive(record.entity))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Visual.Entity");
    auto* drawables = Drawables();
    if (!drawables)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Visual.Entity");
    try {
        if (!visible || EmptyVisual(visual)) {
            if (!drawables->SetDrawable(record.entity, false))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
        } else {
            if (!drawables->SetRenderContent(record.entity, {visual.mesh, visual.material}))
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Visual.Entity");
            if (!drawables->SetDrawable(record.entity, true))
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                               "Play.Visual.Entity");
        }
    } catch (...) {
        // A failed insertion cannot change the old visible state. Hidden
        // entities must not retain a newly staged content record on rejection.
        if (!record.visible || EmptyVisual(record.visual))
            (void)drawables->SetDrawable(record.entity, false);
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.Visual.Entity");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::SelectVisual(PlayObject& object, PlayVisual visual) {
    Record* record = nullptr;
    auto result = worldState_->MutableActor(object, record);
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
    PlayInternalAccess::FinalVisual(object) = record->visualStatus;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::AvailableVisuals(PlayVisualChoices& out) const {
    if (!worldState_->content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
    PlayVisualChoices choices;
    for (const auto& f : worldState_->content_->Files()) {
        if (f.payload.kind == Asset::AssetKind::Mesh)
            choices.meshes[choices.meshCount++] = f.payload.id;
        if (f.payload.kind == Asset::AssetKind::Material)
            choices.materials[choices.materialCount++] = f.payload.id;
    }
    out = choices;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StaticMeshDomain::StartupVisual(PlayVisual& out) const {
    if (!worldState_->content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.StartupVisual");
    PlayVisual visual;
    for (const auto& file : worldState_->content_->Files()) {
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

Core::RuntimeResult StaticMeshDomain::ReadVisualStatus(const PlayObject& object,
                                                        PlayVisualStatus& out) {
    if (!worldState_->arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto code = worldState_->arena_.CheckCode(worldState_->ObjectKey(object),
                                               Operation::OwnRead);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    const std::uint32_t recordIndex = PlayInternalAccess::RecordIndex(object);
    if (recordIndex >= worldState_->limits_.maxObjects)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto& record = worldState_->records_[recordIndex];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto* slot = worldState_->arena_.OwnedSlot(worldState_->key_);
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
    if (worldState_->diagnostics_ && (record.visualStatus.state != status.state ||
                                       record.visualStatus.deviceEpoch != status.deviceEpoch ||
                                       record.visualStatus.surfaceGeneration !=
                                           status.surfaceGeneration)) {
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
            record.id.generation, static_cast<unsigned long long>(worldState_->session_),
            static_cast<unsigned long long>(worldState_->key_.world),
            static_cast<unsigned long long>(worldState_->key_.worldGeneration), mesh.data(),
            material.data(), states[static_cast<unsigned>(status.state)],
            static_cast<unsigned>(status.code), status.stage,
            static_cast<unsigned long long>(status.frame),
            static_cast<unsigned long long>(status.deviceEpoch),
            static_cast<unsigned long long>(status.surfaceGeneration));
        worldState_->diagnostics_->Record("Play.Visual", message.data());
    }
    record.visualStatus = status;
    PlayInternalAccess::FinalVisual(*record.object) = status;
    out = status;
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::GameFramework::Detail

namespace JetEngine::GameFramework {

Core::RuntimeResult PlayObject::SetVisual(PlayVisual visual) {
    Detail::PlayWorldState* owner = Detail::PlayInternalAccess::Owner(*this);
    if (!owner)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto* domain = owner->Domain<Detail::StaticMeshDomain>(Detail::kStaticMeshDomainSlot);
    return domain ? domain->SelectVisual(*this, visual)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayObject::ClearVisual() {
    return SetVisual({});
}

Core::RuntimeResult PlayObject::GetVisualStatus(PlayVisualStatus& out) const {
    Detail::PlayWorldState* owner = Detail::PlayInternalAccess::Owner(*this);
    if (!owner) {
        out = Detail::PlayInternalAccess::FinalVisual(*this);
        return Core::RuntimeResult::Success();
    }
    auto* domain = owner->Domain<Detail::StaticMeshDomain>(Detail::kStaticMeshDomainSlot);
    return domain ? domain->ReadVisualStatus(*this, out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayWorld::StartupVisual(PlayVisual& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                      Detail::Operation::Inspect, result);
    if (!world) {
        return result;
    }
    auto* domain = world->Domain<Detail::StaticMeshDomain>(Detail::kStaticMeshDomainSlot);
    return domain ? domain->StartupVisual(out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayWorld::AvailableVisuals(PlayVisualChoices& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                      Detail::Operation::Inspect, result);
    if (!world) {
        return result;
    }
    auto* domain = world->Domain<Detail::StaticMeshDomain>(Detail::kStaticMeshDomainSlot);
    return domain ? domain->AvailableVisuals(out)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

} // namespace JetEngine::GameFramework
