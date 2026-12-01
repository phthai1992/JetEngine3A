#include "StaticMeshComponent.h"
#include "PlayWorldState.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(StaticMeshComponent, SceneComponent)
namespace {
Core::RuntimeResult Unbound() {
    return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Mesh.Unbound");
}
bool EmptySections(const PlayMeshSectionsSettings& s) noexcept {
    if (s.mesh != Asset::AssetId{} || s.meshKey != Asset::ContentKey{} || s.layoutRevision != 0 ||
        s.slotCount != 0 || s.usedSlotMask != 0 || s.modelNodeMask != 0 || s.overrides.count != 0)
        return false;
    for (const auto& k : s.slotKeys)
        if (k.length != 0)
            return false;
    for (const auto& m : s.baseMaterials)
        if (m != Asset::AssetId{})
            return false;
    return true;
}
}
StaticMeshComponent::StaticMeshComponent(const PlayMeshSectionsSettings& sections, bool visible)
    : visible_(visible) {
    if (EmptySections(sections))
        return;
    fixedLayout_ = true;
    sectionedMesh_ = sections.mesh;
    sectionedMeshKey_ = sections.meshKey;
    layoutRevision_ = sections.layoutRevision;
    slotCount_ = sections.slotCount;
    usedSlotMask_ = sections.usedSlotMask;
    modelNodeMask_ = sections.modelNodeMask;
    slotKeys_ = sections.slotKeys;
    baseMaterials_ = sections.baseMaterials;
    if (sections.legacySingleton) {
        legacySingleton_ = true;
        bool valid = sections.mesh.IsValid() && sections.meshKey.IsValid() &&
                     sections.layoutRevision == 0u && sections.slotCount == 1u &&
                     sections.usedSlotMask == 1u && (sections.modelNodeMask & ~1u) == 0u &&
                     sections.slotKeys[0].IsValid() && sections.slotKeys[0].View() == "material" &&
                     sections.baseMaterials[0].IsValid() && sections.overrides.count <= 1u;
        for (std::uint32_t i = 1; valid && i < Asset::kMaxMeshSlots; ++i) {
            if (sections.slotKeys[i].length != 0 || sections.baseMaterials[i] != Asset::AssetId{}) {
                valid = false;
                break;
            }
        }
        Asset::AssetId initialOv{};
        std::uint32_t ovMask = 0;
        if (valid && sections.overrides.count == 1u) {
            const auto& e = sections.overrides.entries[0];
            if (!e.key.IsValid() || e.key.View() != "material" || !e.material.IsValid()) {
                valid = false;
            } else {
                ovMask = 1u;
                initialOv = e.material;
            }
        }
        if (valid) {
            visualMode_ = PlayMeshVisualMode::LegacyPair;
            instanceOverrideMask_ = ovMask;
            instanceOverrides_[0] = initialOv;
            visual_.mesh = sections.mesh;
            visual_.material = ovMask ? initialOv : sections.baseMaterials[0];
        } else {
            sectionedInitInvalid_ = true;
        }
        return;
    }
    visualMode_ = PlayMeshVisualMode::SectionedMesh;
    bool valid =
        sections.mesh.IsValid() && sections.meshKey.IsValid() &&
        sections.layoutRevision == Asset::kJetCook3MeshLayoutVersion && sections.slotCount > 0 &&
        sections.slotCount <= Asset::kMaxMeshSlots && sections.usedSlotMask != 0u &&
        (sections.slotCount == 32 || (sections.usedSlotMask >> sections.slotCount) == 0u) &&
        (sections.slotCount == 32 || (sections.modelNodeMask >> sections.slotCount) == 0u) &&
        sections.overrides.count <= sections.slotCount &&
        sections.overrides.count <= Asset::kMaxMeshSlots;
    for (std::uint32_t i = 0; valid && i < sections.slotCount; ++i) {
        if (!sections.slotKeys[i].IsValid()) {
            valid = false;
            break;
        }
        if (i > 0 && !(sections.slotKeys[i - 1] < sections.slotKeys[i])) {
            valid = false;
            break;
        }
        if ((sections.usedSlotMask & (1u << i)) != 0u && !sections.baseMaterials[i].IsValid()) {
            valid = false;
            break;
        }
    }
    for (std::uint32_t i = sections.slotCount; valid && i < Asset::kMaxMeshSlots; ++i) {
        if (sections.slotKeys[i].length != 0 || sections.baseMaterials[i] != Asset::AssetId{}) {
            valid = false;
            break;
        }
    }
    std::uint32_t seenMask = 0;
    for (std::uint32_t k = 0; valid && k < sections.overrides.count; ++k) {
        const auto& e = sections.overrides.entries[k];
        if (!e.key.IsValid() || !e.material.IsValid()) {
            valid = false;
            break;
        }
        std::uint32_t found = Asset::kMaxMeshSlots;
        for (std::uint32_t i = 0; i < sections.slotCount; ++i) {
            if (sections.slotKeys[i] == e.key) {
                found = i;
                break;
            }
        }
        if (found == Asset::kMaxMeshSlots || (seenMask & (1u << found)) != 0u) {
            valid = false;
            break;
        }
        seenMask |= (1u << found);
        instanceOverrides_[found] = e.material;
    }
    instanceOverrideMask_ = valid ? seenMask : 0u;
    sectionedInitInvalid_ = !valid;
}
Core::RuntimeResult StaticMeshComponent::GetVisual(PlayVisual& out) const {
    return world_ ? world_->ReadMesh(*this, out) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::SetVisual(PlayVisual value) {
    return world_ ? world_->SelectMesh(*this, value) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::SetMesh(Asset::AssetId value) {
    if (!world_)
        return Unbound();
    if (fixedLayout_ || visualMode_ == PlayMeshVisualMode::SectionedMesh)
        return world_->SelectMesh(*this, {});
    PlayVisual visual;
    auto result = GetVisual(visual);
    if (!result)
        return result;
    if (!value.IsValid() || !visual.material.IsValid())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                               "Play.Mesh.Pair");
    visual.mesh = value;
    return SetVisual(visual);
}
Core::RuntimeResult StaticMeshComponent::SetMaterial(Asset::AssetId value) {
    if (!world_)
        return Unbound();
    if (legacySingleton_)
        return world_->SetMeshMaterialOverride(*this, "material", value);
    if (fixedLayout_ || visualMode_ == PlayMeshVisualMode::SectionedMesh)
        return world_->SelectMesh(*this, {});
    PlayVisual visual;
    auto result = GetVisual(visual);
    if (!result)
        return result;
    if (!value.IsValid() || !visual.mesh.IsValid())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                               "Play.Mesh.Pair");
    visual.material = value;
    return SetVisual(visual);
}
Core::RuntimeResult StaticMeshComponent::ClearVisual() {
    return SetVisual({});
}
Core::RuntimeResult StaticMeshComponent::SetVisible(bool value) {
    return world_ ? world_->MeshVisibility(*this, value) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::GetVisualStatus(PlayVisualStatus& out) const {
    return world_ ? world_->ReadMeshStatus(*this, out) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::SetSectionedMesh(const PlayMeshSectionsSettings& value) {
    return world_ ? world_->SetSectionedMesh(*this, value) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::GetSectionedMeshStatus(PlayMeshSectionsStatus& out) const {
    return world_ ? world_->ReadSectionedMeshStatus(*this, out) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::GetSlotCount(std::uint32_t& out) const {
    return world_ ? world_->ReadMeshSlotCount(*this, out) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::GetSlotState(std::uint32_t index,
                                                      PlayMaterialSlotState& out) const {
    return world_ ? world_->ReadMeshSlotState(*this, index, out) : Unbound();
}
PlayMaterialSlotListResult StaticMeshComponent::GetSlotStates(PlayMaterialSlotState* out,
                                                              std::size_t capacity) const {
    if (!world_)
        return {Unbound(), 0, 0};
    return world_->ReadMeshSlotStates(*this, out, capacity);
}
Core::RuntimeResult StaticMeshComponent::FindSlotState(std::string_view key,
                                                       PlayMaterialSlotState& out) const {
    return world_ ? world_->FindMeshSlotState(*this, key, out) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::SetMaterialOverride(std::string_view key,
                                                             Asset::AssetId material) {
    return world_ ? world_->SetMeshMaterialOverride(*this, key, material) : Unbound();
}
Core::RuntimeResult
StaticMeshComponent::SetMaterialOverrides(const PlayMaterialOverrideBatch& batch) {
    return world_ ? world_->SetMeshMaterialOverrides(*this, batch) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::ResetMaterialOverride(std::string_view key) {
    return world_ ? world_->ResetMeshMaterialOverride(*this, key) : Unbound();
}
Core::RuntimeResult StaticMeshComponent::ClearMaterialOverrides() {
    return world_ ? world_->ClearMeshMaterialOverrides(*this) : Unbound();
}
}
