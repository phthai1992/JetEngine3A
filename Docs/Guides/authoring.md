# JetEngine Authoring Guide

Concise reference for C++ gameplay components, `.jetlevel` authoring (v2/v3/v4), sectioned `JETMESH2` meshes, `.jetmodel` composition, Filament `.mat -> .filamat` materials, and `WorldLevelTool` CLI workflows. Governing contracts: [components.md](../Architecture/Contracts/components.md), [level-management.md](../Architecture/Contracts/level-management.md), [cooked-content.md](../Architecture/Contracts/cooked-content.md).

## 1. Gameplay Components (`PlayComponent` & `SceneComponent`)

- Derive behavior components from `GameFramework::PlayComponent` and spatial components from `GameFramework::SceneComponent` (`Framework/Source/GameFramework/Public/PlayComponent.h`, `Framework/Source/GameFramework/Public/SceneComponent.h`).
- Declare `JET_OBJECT_BODY` in the header and `JET_OBJECT_IMPL_NO_FACTORY` (when settings are passed to the constructor) in the `.cpp`; register via `RegisterComponent<T>` in `PlayGame::OnConfigure`. Add every `.cpp` explicitly to `Scripts/Build/JetEngineModules.psd1`.
- Constructors only copy settings; perform setup/work in `OnPrepare`, `OnStart`, `OnUpdate`, `OnStop`, `OnRelease`. Component `updateEnabled` defaults to `false`.
- **Composition**: declare default child components inside owner `OnCompose(ComponentBuilder&)`. Every `PlayObject` has a reserved `@root` borrowing the owner's `Entity`; extra `SceneComponent` instances own separate entities.
- **Runtime access**: `AddComponent` on a `Ready` owner starts `Pending` and activates on a subsequent managed `OnTick` cohort. Reacquire borrows per callback via `FindComponent<T>(ref)` and check `PlayReferenceState::Ready`; never retain raw C++ references across callbacks. Call `RequestRemoveComponent(ref)` / `RequestRemove()` for deferred reaping.
- **Built-in adapters**:
  - `StaticMeshComponent` (`Framework/Source/GameFramework/Public/StaticMeshComponent.h`): binds a whole-mesh `PlayVisual` or a fixed-layout sectioned `JETMESH2` mesh (`PlayMeshSectionsSettings`).
  - `CameraComponent` (`Framework/Source/GameFramework/Public/CameraComponent.h`): requires finite `0 < verticalFovRadians < pi` and `0 < nearPlane < farPlane`; activate explicitly via `GetWorld().SetCamera(ref)`.

## 2. Sectioned Meshes (`JETMESH2`), Materials (`.mat` -> `.filamat`) & `.jetmodel`

- **Filament materials**: author `.mat` sources and compile offline via `matc` into `.filamat` binaries packaged inside cooked output (`ADR-0032`).
- **Sectioned meshes (`JETMESH2` -> `JETCOOK3`)**: partition triangles into `1..32` contiguous index sections referencing up to `32` named material slots (`Asset::MeshSlotKey`, `1..64` printable ASCII bytes). Every referenced (`used`) slot requires a nonzero `defaultMaterial` `AssetId`.
- **Material slot precedence**: `InstanceOverride` (`SetMaterialOverride` / `PlayModelDesc::overrides`) > `ModelNode` (`[nodes.materials]` in `.jetmodel` or `[objects.components.nodeOverrides]` in Level v4) > `MeshDefault` (`JETMESH2`). Resetting an instance override falls back to `ModelNode` or `MeshDefault`. Any `Loading`/`Failed` slot suppresses rendering for the entire component (no wrong-material fallback).
- **Models (`.jetmodel` + `.jetmodel.meta`)**: source/sidecar pair (`format = 'jetmodel'`, `version = 1`, `kind = 'model'`) declaring `[[nodes]]` (`kind = 'scene'` or `'mesh'`, `parent`, optional `[nodes.transform]` and `[nodes.materials]`). Every spawned model owns one `PlayObject` + up to `63` child components (`64` total including `@root`). Spawn at runtime via `PlayLevel::FindPreparedModel` + `PlayLevel::CreateModel` (`Framework/Source/GameFramework/Public/PlayLevel.h`, `Framework/Source/GameFramework/Public/PreparedModel.h`).

## 3. Level Authoring (`.jetlevel` Schemas 2, 3, 4)

Author `.jetlevel` TOML 1.0 with a sibling `.meta` file (`format = 'jetasset'`, `version = 1`, stable `assetId`):

- **Schema 2** (default): `[[objects]]`, optional `viewpoint`, and `0..3` distinct `initialStreamingLevels`.
- **Schema 3** (`--schema 3`): explicit `[[objects.components]]` (`key`, `type`, `dataVersion`, optional `updateEnabled`/`data`/`scene`) with built-ins `jet.scene`, `jet.mesh`, `jet.camera`; viewpoints reference `(object, componentKey)`. Declare all asset IDs in `dependencies`.
- **Schema 4** (`--schema 4`, opt-in): adds `preparedModels`, `runtimeMaterials` (included in cooked package closure with zero initial residency demand until instantiated/selected), placed model components, and `[objects.components.nodeOverrides]`.

Project entry levels are configured in `Config/DefaultEngine.ini` (`[Levels] GameDefaultLevel`) and `Project.psd1` (`AdditionalLevelRoots`).

## 4. `WorldLevelTool` & Cooking CLI

```powershell
# Build host authoring tool
$wlt = powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildWorldLevelTool.ps1 -RepositoryRoot .

# Create and validate models and levels
& $wlt new-model --project-root Projects/Sandbox --path Content/Models/MyModel.jetmodel --name "My Model"
& $wlt new-level --project-root Projects/Sandbox --path Content/Levels/MyLevel.jetlevel --name "My Level" --schema 4
& $wlt validate --project-root Projects/Sandbox

# Safe AssetId-preserving edits: canonicalize, duplicate, move
& $wlt canonicalize --project-root Projects/Sandbox --path Content/Models/MyModel.jetmodel

# Two-pass cook with zero-constructor codec preflight
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot . -Project Sandbox -Platform Windows -OutputDirectory Saved/Validation/authoring-cook -IncludeOptInModels -VerifyCodec -CodecReceiptPath Saved/Validation/authoring-receipt.json
```

See [resource-budgets.md](../Validation/resource-budgets.md) for object/component/model ceilings (`8192` components/World, `64`/owner, `64` retained models in the `4 MiB` `PlanPool`).
