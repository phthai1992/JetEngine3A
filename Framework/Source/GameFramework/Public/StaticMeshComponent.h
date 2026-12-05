#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "SceneComponent.h"

namespace JetEngine::GameFramework {
namespace Detail {
class StaticMeshDomain;
}
struct StaticMeshSettings final {
    PlayVisual visual{};
    bool visible = true;
};
// Whole mesh + one material, owned by this native component. Selection survives
// hiding; display readiness is a qualified observation, independent of Ready.
// Checked operations require the current owner-thread callback/issuer. Rejected
// reads leave outputs unchanged; Stop/Release may read the final copied state.
class StaticMeshComponent : public SceneComponent {
    JET_OBJECT_BODY(StaticMeshComponent, SceneComponent)
public:
    explicit StaticMeshComponent(const StaticMeshSettings& settings = {})
        : visual_(settings.visual), visible_(settings.visible) {
    }
    explicit StaticMeshComponent(const PlayMeshSectionsSettings& sections, bool visible = true);
    Core::RuntimeResult GetVisual(PlayVisual&) const;
    Core::RuntimeResult SetVisual(PlayVisual);
    Core::RuntimeResult SetMesh(Asset::AssetId);
    Core::RuntimeResult SetMaterial(Asset::AssetId);
    Core::RuntimeResult ClearVisual();
    Core::RuntimeResult SetVisible(bool);
    Core::RuntimeResult GetVisualStatus(PlayVisualStatus&) const;
    Core::RuntimeResult SetSectionedMesh(const PlayMeshSectionsSettings&);
    Core::RuntimeResult GetSectionedMeshStatus(PlayMeshSectionsStatus&) const;
    Core::RuntimeResult GetSlotCount(std::uint32_t&) const;
    Core::RuntimeResult GetSlotState(std::uint32_t, PlayMaterialSlotState&) const;
    PlayMaterialSlotListResult GetSlotStates(PlayMaterialSlotState*, std::size_t) const;
    Core::RuntimeResult FindSlotState(std::string_view, PlayMaterialSlotState&) const;
    Core::RuntimeResult SetMaterialOverride(std::string_view, Asset::AssetId);
    Core::RuntimeResult SetMaterialOverrides(const PlayMaterialOverrideBatch&);
    Core::RuntimeResult ResetMaterialOverride(std::string_view);
    Core::RuntimeResult ClearMaterialOverrides();

private:
    friend class Detail::StaticMeshDomain;
    PlayVisual visual_{};
    PlayVisualStatus status_{};
    PlayMeshVisualMode visualMode_ = PlayMeshVisualMode::None;
    PlayMeshSelectionToken selection_{};
    Asset::AssetId sectionedMesh_{};
    Asset::ContentKey sectionedMeshKey_{};
    std::uint32_t layoutRevision_ = 0;
    std::uint32_t slotCount_ = 0;
    std::uint32_t usedSlotMask_ = 0;
    std::uint32_t modelNodeMask_ = 0;
    std::uint32_t instanceOverrideMask_ = 0;
    std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots> slotKeys_{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> baseMaterials_{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> instanceOverrides_{};
    bool visible_ = true;
    bool selectionClaimed_ = false;
    bool sectionedInitInvalid_ = false;
    bool fixedLayout_ = false;
    bool legacySingleton_ = false;
};
}
