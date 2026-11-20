# Mesh sections and model authoring

Scope: supported sectioned-mesh (`JETMESH2`), material slot override, `.jetmodel` (`Model-v1`), and opt-in Level semantic schema `4` authoring across Windows and Android.
Owner: `WorldLevelTool`, `SceneFramework`, `GameFramework`. Authority: [ADR-0028](../Architecture/Decisions/0028-mesh-sections-and-model-composition.md).

## Sectioned meshes (`JETMESH2`) and slot precedence

- **Mesh format (`JETMESH2` -> `JETCOOK3`)**: Sectioned meshes partition triangles into `1..32` contiguous index ranges (`sections`) referencing up to `32` named material `slots` (`Asset::MeshSlotKey`, `1..64` printable ASCII bytes). Every slot referenced by any section (`used` slot) MUST declare a valid nonzero `defaultMaterial` (`AssetId`); unused slots may leave `defaultMaterial` empty and allocate no GPU/render demand.
- **Material resolution order (`PlayMaterialOverrideOrigin`)**:
  1. `InstanceOverride`: per-component runtime override applied via `StaticMeshComponent::SetMaterialOverride` or `SetMaterialOverrides`, or passed in `PlayModelDesc::overrides` at `CreateModel` spawn.
  2. `ModelNode`: baseline `[nodes.materials]` table authored on the mesh node inside a `.jetmodel` (plus initial `[objects.components.nodeOverrides]` on placed models in Level v4).
  3. `MeshDefault`: the `JETMESH2` mesh asset's default material for that slot.
- **Reset & clear**: `StaticMeshComponent::ResetMaterialOverride(slot)` clears only the instance override and falls back to the stored `ModelNode` baseline (when present in `modelNodeMask_`) or `MeshDefault`. `ClearMaterialOverrides()` resets all instance overrides on that component at once. Assigning a material equal to the base value still records `InstanceOverride` until reset/cleared.
- **Fixed-layout vs legacy adapter**:
  - `StaticMeshComponent(const PlayMeshSectionsSettings&, bool visible = true)` and `SetSectionedMesh` select a sectioned mesh with fixed `slotKeys` and `baseMaterials`.
  - Sectioned/model components mark `fixedLayout_ = true` and reject layout-changing plain calls; use `SetMaterialOverride` / `SetMaterialOverrides` / `ResetMaterialOverride` / `ClearMaterialOverrides`, `SetVisible`, or `RequestRemoveComponent`.
  - Whole-mesh `PlayVisual` (`LegacyPair` / `SetVisual` / `SetMesh` / `SetMaterial`) keeps its original single-material lane and adapts virtually without adding per-section entities.
- **Whole-component readiness**: `StaticMeshComponent::GetSectionedMeshStatus` and `GetVisualStatus` report qualified `PlayVisualState` (`None`, `NotRequested`, `Loading`, `Ready`, `Failed`, `Unavailable`), failing slot/section/origin, device epoch, and surface generation. If any required slot material or mesh is `Loading` or `Failed`, the entire component suppresses drawing without wrong-material fallback or partial-section rendering.

## Model authoring (`.jetmodel` + `.jetmodel.meta`)

Models live as source/sidecar pairs (`.jetmodel` + `.jetmodel.meta`, `jetasset/1`, `kind = 'model'`) cooked to `ModelDocument` (`kind = 6`, `JETCOOK2`/`DVAL` version `1`).

Minimal valid `.jetmodel` and `.jetmodel.meta`:

```toml
# Content/Models/QuickstartTower.jetmodel.meta
format = 'jetasset'
version = 1
assetId = '71b70d5a-30b8-49dc-bb48-97cc3c320101'
kind = 'model'
```

```toml
# Content/Models/QuickstartTower.jetmodel
format = 'jetmodel'
version = 1
name = 'Quickstart Tower'

[[nodes]]
key = 'pivot'
kind = 'scene'
parent = '@root'
[nodes.transform]
translation = [ 0.0, 0.25, 0.0 ]
rotation = [ 0.0, 0.0, 0.0, 1.0 ]
scale = [ 1.0, 1.0, 1.0 ]

[[nodes]]
key = 'shell'
kind = 'mesh'
parent = 'pivot'
mesh = '71b70d5a-30b8-49dc-bb48-97cc3c310401'
visible = true
[nodes.materials]
wall = '71b70d5a-30b8-49dc-bb48-97cc3c310103'
roof = '71b70d5a-30b8-49dc-bb48-97cc3c310203'
```

- Single-owner rule: every model spawns one `PlayObject` owner (`@root` borrows the owner's `Entity`), spatial scene nodes (`SceneComponent`) and mesh nodes (`StaticMeshComponent`, up to `63` child nodes / `64` total components per owner including `@root`), bounded to `64` retained models and `64` mesh layouts in the unique `4 MiB` `PlanPool`.
- Node kinds: `kind = 'scene'` or `kind = 'mesh'`. Legacy single-material meshes use `material = '<uuid>'` instead of `[nodes.materials]`. Optional `[nodes.transform]` and `visible = true|false` initialize node state before publication.

## Opt-in Level semantic schema 4 & runtime creation

Level semantic schema `4` extends schema `3` opt-in (`--schema 4`; default `new-level` stays `2`, explicit `3` stays `3`):

- Declare `dependencies` covering every mesh/material/model/custom asset referenced initially in the Level.
- Declare `preparedModels = [ 'Content/Models/<Name>.jetmodel' ]` (or compiled `AssetId` list after cooking) so `PlayLevel::FindPreparedModel(modelId, out)` finds the model even if zero instances are initially placed in `[[objects]]`.
- Declare `runtimeMaterials = [ '<uuid>' ]` when materials must enter the cooked package closure (`packageDeps`) for runtime `CreateModel` / `SetMaterialOverride` without creating initial residency demands until selected (`effectivePopulationDemands`).
- Placed `[[objects]]` may compose a `model = '<uuid>'` component (optional `[objects.components.nodeOverrides]` per `<node>.<slot>`) and additional source-initial behavior components (`PlayComponent` subclasses registered via codec). Source-initial behavior joins the opening/activation cohort cleanly.
- Runtime creation from C++ via [PlayLevel](../../Framework/Source/GameFramework/Public/PlayLevel.h) and [PreparedModel](../../Framework/Source/GameFramework/Public/PreparedModel.h):

```cpp
PreparedModelRef modelRef{};
if (level.FindPreparedModel(modelAssetId, modelRef)) {
    PreparedModelInfo info{};
    level.GetPreparedModelInfo(modelRef, info);
    PlayModelDesc desc{};
    desc.transform = spawnTransform;
    auto created = level.CreateModel(modelRef, desc);
    if (created) {
        if (auto owner = level.Find<PlayObject>(created.root)) {
            owner.borrow.Use([&](PlayObject& obj) {
                if (auto shell = obj.FindComponentByKey<StaticMeshComponent>("shell")) {
                    shell.borrow.Use([&](StaticMeshComponent& mesh) {
                        mesh.SetMaterialOverride("wall", altMaterialId);
                    });
                }
                obj.AddComponent<MyBehaviorComponent>(ComponentSpawnDesc{});
            });
        }
    }
}
```

Runtime `AddComponent` on a `Ready` owner runs in a subsequent managed `OnTick` cohort (`Prepare` -> `Start` -> `Update`) and never replays owner `OnPrepare`/`OnStart`. Removing or destroying one instance leaves sibling instances and shared GPU geometry (`GpuContentStore`) intact.

## Package vs residency, cache holds, and errors

- **Package closure vs resident demands**: Unused mesh `defaultMaterial` slots, inactive `preparedModels`, and `runtimeMaterials` are included in the cooked package (`DEPS`/manifest closure) with zero initial CPU/GPU demands until instantiated or selected.
- **Hold reasons and certified drain**: Query [PlayLevelManager::ContentRetention](../../Framework/Source/GameFramework/Public/PlayLevelManager.h) (`PlayContentRetention` in [PlayTypes](../../Framework/Source/GameFramework/Public/PlayTypes.h)) to observe `reasons`, `demands`, `claims`, `pins`, `tuples`, `heldPackets`, `submittedWatermark`, `completedWatermark`, `planCurrent`, `planPeak`, `frameworkMetadata`, `nativeRequested`, and `entries`. Eligible unpinned cache entries release via `TrimContentCache()` only after Level/preload/preparation/packet/GPU-fence holds clear.
- **Bounded error provenance**: Parser, cooker (`WorldLevelTool`), loader (`AssetSessionService`), decoder (`SceneFramework`), slot APIs (`PlayComponentDiagnostics`), and GPU upload/store (`GpuContentStore`) report typed `RuntimeResultCode` failures (`DataInvalid`, `Unsupported`, `CapacityExceeded`, `IoFailure`, `Cancelled`, `NotFound`, `NotReady`) with bounded mesh/model/owner/node/slot provenance and preserve prior accepted state on rejection.

## Runnable CLI, cook, and validation workflow

Build host tooling once via [BuildWorldLevelTool.ps1](../../Scripts/Build/BuildWorldLevelTool.ps1), author/validate via `JetEngineWorldLevelTool.exe`, and cook/check via [CookLevelStreamingContent.ps1](../../Scripts/Build/CookLevelStreamingContent.ps1):

```powershell
$wlt = powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildWorldLevelTool.ps1 -RepositoryRoot .
& $wlt new-model --project-root Projects/Sandbox --path Content/Models/MyModel.jetmodel --name "My Model"
& $wlt new-level --project-root Projects/Sandbox --path Content/Levels/MyLevel.jetlevel --name "My Level" --schema 4
& $wlt validate --project-root Projects/Sandbox

# Supported safe edits preserving AssetId/referencers:
#   & $wlt canonicalize --project-root <proj> --path Content/Models/MyModel.jetmodel
#   & $wlt duplicate --project-root <proj> --source Content/Models/A.jetmodel --destination Content/Models/B.jetmodel
#   & $wlt move --project-root <proj> --source Content/Models/A.jetmodel --destination Content/Models/Moved.jetmodel

# Two-pass technical + model/Level cook with real codec zero-constructor preflight:
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot . -Project Sandbox -Platform Windows -OutputDirectory Saved/Validation/quickstart-cook -IncludeOptInModels -VerifyCodec -CodecReceiptPath Saved/Validation/quickstart-receipt.json
```

See [component authoring](component-authoring.md), [level authoring and migration](level-authoring-and-migration.md), and the [production evidence](../Validation/README.md) for full Windows/MuMu verification commands (`Tests/Integration/mesh-model-production-windows.ps1` and `Tests/Integration/mesh-model-production-android.ps1` with explicit `-DeviceKind MuMu -DeviceSerial <serial> -AdbServerPort <port>`).
