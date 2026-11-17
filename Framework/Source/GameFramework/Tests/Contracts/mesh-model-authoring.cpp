#include "StaticMeshComponent.h"
#include "PlayLevel.h"
#include "PreparedModel.h"
#include "PlayTypes.h"

using namespace JetEngine;
using namespace JetEngine::GameFramework;

static_assert(sizeof(StaticMeshComponent) <= 4096, "ADR-0028 StaticMeshComponent size ceiling.");

void ValidMeshAndModelAuthoring(PlayLevel& level, StaticMeshComponent& meshComponent) {
    Asset::AssetId meshId{};
    meshId.bytes[0] = 1;
    Asset::AssetId matId{};
    matId.bytes[0] = 2;

    // Legacy aggregate initialization and legacy calls remain valid.
    StaticMeshSettings legacySettings{PlayVisual{meshId, matId}, true};
    (void)legacySettings;
    PlayVisual visual{};
    (void)meshComponent.GetVisual(visual);
    (void)meshComponent.SetVisual(PlayVisual{meshId, matId});

    // Sectioned mesh and override values compile using ordinary GameFramework headers only.
    PlayMeshSectionsSettings sectioned{};
    sectioned.mesh = meshId;
    sectioned.slotCount = 1;
    sectioned.usedSlotMask = 1u;
    (void)Asset::TryMakeMeshSlotKey("body", sectioned.slotKeys[0]);
    sectioned.baseMaterials[0] = matId;
    (void)meshComponent.SetSectionedMesh(sectioned);

    PlayMaterialOverrideBatch batch{};
    batch.count = 1;
    batch.entries[0].key = sectioned.slotKeys[0];
    batch.entries[0].material = matId;
    (void)meshComponent.SetMaterialOverrides(batch);

    PlayMeshSectionsStatus status{};
    (void)meshComponent.GetSectionedMeshStatus(status);

    PreparedModelRef modelRef{};
    (void)level.FindPreparedModel(meshId, modelRef);
    PlayModelDesc modelDesc{};
    (void)level.CreateModel(modelRef, modelDesc);
}
