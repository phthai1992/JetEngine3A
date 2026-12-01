#pragma once

#include "IComponentDomain.h"
#include "StaticMeshComponent.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace JetEngine::World {
class DrawableStorage;
} // namespace JetEngine::World

namespace JetEngine::GameFramework::Detail {

struct Record;

// Visual comparison helpers (migrated from PlayVisuals.h).
inline bool EmptyVisual(PlayVisual visual) noexcept {
    return !visual.mesh.IsValid() && !visual.material.IsValid();
}
inline bool SameVisual(PlayVisual a, PlayVisual b) noexcept {
    return a.mesh == b.mesh && a.material == b.material;
}

// Fixed-slot component domain owning StaticMeshComponent visual/material-slot
// selection, logical tuple accounting, and owner visual synchronization
// (ADR-0035, slot kStaticMeshDomainSlot = 0).
class StaticMeshDomain final : public IComponentDomain {
public:
    StaticMeshDomain() = default;
    ~StaticMeshDomain() override = default;

    StaticMeshDomain(const StaticMeshDomain&) = delete;
    StaticMeshDomain& operator=(const StaticMeshDomain&) = delete;

    [[nodiscard]] const ObjectRuntime::ClassInfo* HandledClass() const noexcept override;
    void BindWorld(const DomainBindContext& context) noexcept override;
    void UnbindWorld() noexcept override;

    Core::RuntimeResult OnComponentPrepare(ComponentRecord& record) override;
    void OnComponentEnd(ComponentRecord& record) noexcept override;
    Core::RuntimeResult OnOwnerPrepare(std::uint32_t ownerIndex) override;
    Core::RuntimeResult OnOwnerVisibilityChanged(std::uint32_t ownerIndex, bool visible) override;
    Core::RuntimeResult OnOwnerValidateVisual(PlayVisual visual) const override;
    Core::RuntimeResult OnOwnerReserveVisual(PlayVisual visual, bool apply) override;
    void OnOwnerDetaching(std::uint32_t ownerIndex) noexcept override;

    // StaticMeshComponent facade entry points
    Core::RuntimeResult ReadMesh(const StaticMeshComponent& mesh, PlayVisual& out) const;
    Core::RuntimeResult SelectMesh(StaticMeshComponent& mesh, PlayVisual visual);
    Core::RuntimeResult MeshVisibility(StaticMeshComponent& mesh, bool visible);
    Core::RuntimeResult ReadMeshStatus(const StaticMeshComponent& mesh, PlayVisualStatus& out);
    Core::RuntimeResult SetSectionedMesh(StaticMeshComponent& mesh,
                                         const PlayMeshSectionsSettings& settings);
    Core::RuntimeResult ReadSectionedMeshStatus(const StaticMeshComponent& mesh,
                                                PlayMeshSectionsStatus& out);
    Core::RuntimeResult ReadMeshSlotCount(const StaticMeshComponent& mesh,
                                          std::uint32_t& out) const;
    Core::RuntimeResult ReadMeshSlotState(const StaticMeshComponent& mesh, std::uint32_t index,
                                          PlayMaterialSlotState& out) const;
    PlayMaterialSlotListResult ReadMeshSlotStates(const StaticMeshComponent& mesh,
                                                  PlayMaterialSlotState* out,
                                                  std::size_t capacity) const;
    Core::RuntimeResult FindMeshSlotState(const StaticMeshComponent& mesh, std::string_view key,
                                          PlayMaterialSlotState& out) const;
    Core::RuntimeResult SetMeshMaterialOverride(StaticMeshComponent& mesh, std::string_view key,
                                                Asset::AssetId material);
    Core::RuntimeResult SetMeshMaterialOverrides(StaticMeshComponent& mesh,
                                                 const PlayMaterialOverrideBatch& batch);
    Core::RuntimeResult ResetMeshMaterialOverride(StaticMeshComponent& mesh, std::string_view key);
    Core::RuntimeResult ClearMeshMaterialOverrides(StaticMeshComponent& mesh);

    // Owner/World visual entry points
    Core::RuntimeResult SelectVisual(PlayObject& object, PlayVisual visual);
    Core::RuntimeResult ReadVisualStatus(const PlayObject& object, PlayVisualStatus& out);
    Core::RuntimeResult StartupVisual(PlayVisual& out) const;
    Core::RuntimeResult AvailableVisuals(PlayVisualChoices& out) const;

private:
    World::DrawableStorage* Drawables() const noexcept;

    Core::RuntimeResult CheckVisual(PlayVisual visual) const;
    Core::RuntimeResult CheckLogicalTupleCap(
        const StaticMeshComponent* skip, PlayVisual legacy, Asset::AssetId meshId,
        Asset::ContentKey meshKey, std::uint32_t layoutRevision, std::uint32_t slotCount,
        std::uint32_t usedSlotMask, std::uint32_t overrideMask,
        const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& baseMaterials,
        const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& overrides) const;
    Core::RuntimeResult ReserveTuple(PlayVisual visual, bool apply);
    void ReleaseMeshSelection(ComponentRecord& record) noexcept;
    Core::RuntimeResult ApplyMesh(ComponentRecord& record, StaticMeshComponent& mesh,
                                  PlayVisual visual, bool ownerVisible, bool localVisible);
    Core::RuntimeResult ApplyMeshOverrides(
        StaticMeshComponent& mesh, ComponentRecord& record, std::uint32_t nextMask,
        const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& nextOverrides);
    Core::RuntimeResult ApplyVisual(Record& record, PlayVisual visual, bool visible);
    Core::RuntimeResult ObserveVisual(const Record& record, PlayVisual visual,
                                      PlayVisualStatus& status);

    PlayWorldState* worldState_ = nullptr;
    World::World* nativeWorld_ = nullptr;
    EngineRuntime::IGameVisualStatus* visualStatus_ = nullptr;
    EngineRuntime::IGameMeshSelectionAccess* meshSelections_ = nullptr;
    std::array<PlayVisual, 64> tuples_{};
    std::uint32_t tupleCount_ = 0;
};

} // namespace JetEngine::GameFramework::Detail
