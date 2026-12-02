# JetEngine Authoring Guide

Concise reference for C++ gameplay components, self-contained 3D assets (`.jetmesh`, `.jettex`, `.jetmat`, `.jetmodel`, `.jetlevel`, `.jetworld` with zero `.meta` sidecars), glTF 2.0 importing (`AssetCooker`), `Content/...` path-based authoring, Filament `.mat -> .filamat` materials, and `WorldLevelTool` CLI workflows. Governing contracts: [components.md](../Architecture/Contracts/components.md), [level-management.md](../Architecture/Contracts/level-management.md), [cooked-content.md](../Architecture/Contracts/cooked-content.md), [ADR-0033](../Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md).

## 1. Gameplay Components (`PlayComponent` & `SceneComponent`)

- Derive behavior components from `GameFramework::PlayComponent` and spatial components from `GameFramework::SceneComponent` (`Framework/Source/GameFramework/Public/PlayComponent.h`, `Framework/Source/GameFramework/Public/SceneComponent.h`).
- Declare `JET_OBJECT_BODY` in the header and `JET_OBJECT_IMPL_NO_FACTORY` (when settings are passed to the constructor) in the `.cpp`; register via `RegisterComponent<T>` in `PlayGame::OnConfigure`. Add every `.cpp` explicitly to `Scripts/Build/JetEngineModules.psd1`.
- Constructors only copy settings; perform setup/work in `OnPrepare`, `OnStart`, `OnUpdate`, `OnStop`, `OnRelease`. Component `updateEnabled` defaults to `false`.
- **Composition**: declare default child components inside owner `OnCompose(ComponentBuilder&)`. Every `PlayObject` has a reserved `@root` borrowing the owner's `Entity`; extra `SceneComponent` instances own separate entities.
- **Runtime access**: `AddComponent` on a `Ready` owner starts `Pending` and activates on a subsequent managed `OnTick` cohort. Reacquire borrows per callback via `FindComponent<T>(ref)` and check `PlayReferenceState::Ready`; never retain raw C++ references across callbacks. Call `RequestRemoveComponent(ref)` / `RequestRemove()` for deferred reaping.
- **Built-in adapters**:
  - `StaticMeshComponent` (`Framework/Source/GameFramework/Public/StaticMeshComponent.h`): binds a whole-mesh `PlayVisual` or a fixed-layout sectioned `JETCOOK3` mesh (`PlayMeshSectionsSettings`).
  - `CameraComponent` (`Framework/Source/GameFramework/Public/CameraComponent.h`): requires finite `0 < verticalFovRadians < pi` and `0 < nearPlane < farPlane`; activate explicitly via `GetWorld().SetCamera(ref)`.

## 2. Self-Contained 3D Assets, glTF 2.0 Import & `.jetmodel`

Every authored asset under `Content/` embeds its own stable `assetId` — **zero `.meta` sidecar files** are allowed (stray `.meta` files fail `WorldLevelTool validate`). All cross-asset references use portable `Content/...` paths.

- **Binary `.jetmesh` (`JETMESH1` v1)**: 48-byte interleaved vertices (`pos3 + normal3 + tangent4 + uv2`), AABB, `sourceMeshIndex`, `1..32` sorted material slots (`slotKey` + `Content/.../*.jetmat` default path), and `1..32` contiguous triangle sections. Cooks to `JETCOOK3` (48-byte PBR vertex stride; 32-byte legacy unlit fallback retained).
- **Binary `.jettex` (`JETTEX01` v1)**: embedded `assetId`, dimensions (`1..16384`), `colorSpace` (`Linear`/`sRGB`), mipmap/sampler settings, and original PNG/JPEG/RGBA8 payload. Cook decodes and generates sRGB-aware mipmap chains.
- **TOML `.jetmat` (v1 PBR schema)**: embedded `assetId`, `masterMaterial` (`StandardPbr` | `Unlit`), `alphaMode` (`OPAQUE` | `MASK` | `BLEND`), `[parameters]` (`baseColorFactor`, `metallicFactor`, `roughnessFactor`, `normalScale`, `occlusionStrength`, `emissiveFactor`), and `[textures]` (`Content/.../*.jettex` paths). Cooks to `JMAT` v2 with offline `matc`-compiled `.filamat` binaries (`ADR-0032`).
- **Binary `.jetenv` (`JETENV01` v1)**: embedded `assetId`, `importSource`, `sourceEncoding` (`Hdr`/`Exr`), per-profile IBL/skybox sizes (`128` IBL, `1024` Desktop / `512` Mobile skybox), and raw `.hdr`/`.exr` payload. `AssetCooker` runs `cmgen` in two passes per `-Profile Desktop|Mobile` (Desktop ~24.5 MiB skybox; Mobile ~6.5 MiB within the 16 MiB Android cap). Default environment ships at `Engine/Content/Environments/DefaultDaylight.jetenv`.
- **glTF 2.0 & Image Import (`AssetCooker`)**:
  - Single-mesh `.glb`/`.gltf` (even with a linear parent chain) bakes transforms and emits `<Stem>.jetmesh` + `M_*.jetmat` + `T_*.jettex` (no `.jetmodel`; place via `jet.mesh`).
  - Multi-node or instanced `.glb`/`.gltf` emits `<Stem>.jetmodel` + `<Stem>_<Mesh>.jetmesh` + `M_*.jetmat` + `T_*.jettex`.
  - `reimport` preserves `assetId`, `.jetmat` edits, `.jetmesh` slot bindings, `.jettex` settings, and `.jetmodel` (unless `--update-model` is passed).
  - Keep raw `.glb`/`.gltf`/`.png`/`.jpg` outside `Content/` (e.g. `SourceAssets/`); raw files inside `Content/` trigger a `validate` warning and are ignored by `cook`.
- **Material slot precedence**: `InstanceOverride` (`SetMaterialOverride` / `PlayModelDesc::overrides`) > `ModelNode` (`[nodes.materials]` in `.jetmodel` or `[objects.model.nodeOverrides]` in Level v4) > `MeshDefault` (`.jetmesh` slot default). Any `Loading`/`Failed` slot suppresses rendering for the entire component.
- **Models (`.jetmodel`)**: TOML (`format = 'jetmodel'`, `version = 1`, embedded `assetId`) declaring `[[nodes]]` (`key` lowercase `[a-z][a-z0-9_]*`, `kind = 'scene'|'mesh'`, `parent`, `mesh = 'Content/.../*.jetmesh'`, optional `[nodes.transform]` and `[nodes.materials]`). Every spawned model owns one `PlayObject` + up to `63` child components (`64` total including `@root`). Spawn via `PlayLevel::FindPreparedModel` + `PlayLevel::CreateModel`.

## 3. Level Authoring (`.jetlevel` Schemas 2, 3, 4, 5)

Author `.jetlevel` TOML 1.0 with an embedded top-level `assetId = '<uuid>'` and `Content/...` paths (`dependencies` and `preparedModels` are auto-inferred during `WorldLevelTool cook` when referenced by objects/components):

- **Schema 2** (default): `[[objects]]`, optional `viewpoint`, and `0..3` distinct `initialStreamingLevels`.
- **Schema 3** (`--schema 3`): explicit `[[objects.components]]` (`key`, `type`, `dataVersion`, optional `updateEnabled`/`data`/`scene`) with built-ins `jet.scene`, `jet.mesh`, `jet.camera`; viewpoints reference `(object, componentKey)`.
- **Schema 4** (`--schema 4`, opt-in): adds `preparedModels`, `runtimeMaterials` (`Content/.../*.jetmat`, packaged with zero eager residency demand), `[objects.model]`, and `[[objects.model.nodeOverrides]]`.
- **Schema 5** (`--schema 5`): backward-compatible with Schemas 3 & 4; adds optional `exposureEv100` (default `13.5`) on `jet.camera` and four lighting components registered via `WorldTypeRegistry`:
  - `jet.directionalLight`: `color[3]`, `intensityLux`, `priority`, `castShadows`, `shadowDistance` (clamped by profile CSM ceiling: `60m` Desktop / `45m` Mobile)
  - `jet.pointLight`: `color[3]`, `intensityLumens`, `falloffRadius`, `priority`, `castShadows` (reserved `false`)
  - `jet.spotLight`: `color[3]`, `intensityLumens`, `falloffRadius`, `innerConeRadians`, `outerConeRadians`, `priority`, `castShadows` (reserved `false`)
  - `jet.skyLight`: `environment` (`Content/.../*.jetenv`, auto-inferred into level `dependencies` within the 64-dep cap and rewritten on `WorldLevelTool move`), `intensityLux`, `yawRadians`, `showSkybox`, `solidColor[4]` (linear RGBA; opaque skybox pins alpha to `1.0`), `priority`. Levels without `jet.skyLight` never implicitly load `DefaultDaylight.jetenv`.
  - See PBR showcase example at `Projects/Sandbox/Content/Levels/PbrShowcaseEntry.jetlevel`.

Project entry levels are configured in `Config/DefaultEngine.ini` (`[Levels] GameDefaultLevel`) and `Project.psd1` (`AdditionalLevelRoots`, `OptInSectionedLevelRoots`, `OptInModelLevelRoots` — no manual cook source lists required).

## 4. `AssetCooker`, `WorldLevelTool` & Cooking CLI

```powershell
# Build host tools
$ac  = powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildAssetCooker.ps1 -RepositoryRoot (Get-Location).Path
$wlt = powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildWorldLevelTool.ps1 -RepositoryRoot (Get-Location).Path

# Import and reimport glTF 2.0 / standalone images
& $ac import --source Projects/Sandbox/SourceAssets/SingleCrate.glb --dest Content/Gltf/SingleCrate --project-root Projects/Sandbox
& $ac reimport --asset Content/Gltf/SingleCrate/SingleCrate.jetmesh --project-root Projects/Sandbox
& $ac reimport --asset Content/Gltf/MultiNodeTower/MultiNodeTower.jetmodel --project-root Projects/Sandbox --update-model

# Create, validate, and safely refactor models and levels (rewrites TOML + binary .jetmesh slot paths on move)
& $wlt new-model --project-root Projects/Sandbox --path Content/Models/MyModel.jetmodel --name "My Model"
& $wlt new-level --project-root Projects/Sandbox --path Content/Levels/MyLevel.jetlevel --name "My Level" --schema 4
& $wlt validate --project-root Projects/Sandbox
& $wlt canonicalize --project-root Projects/Sandbox --path Content/Models/MyModel.jetmodel
& $wlt move --project-root Projects/Sandbox --from Content/Materials/M_Old.jetmat --to Content/Materials/M_New.jetmat

# Auto-discovered two-stage cook (AssetCooker cook-content -> WorldLevelTool cook) with per-profile .jetenv & codec preflight
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot (Get-Location).Path -Project Sandbox -Platform Windows -Profile Desktop -OutputDirectory Saved/Validation/authoring-cook -IncludeOptInModels -VerifyCodec -CodecReceiptPath Saved/Validation/authoring-receipt.json
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CookProjectContent.ps1 -Platform Windows -Profile Mobile -OutputDirectory Intermediate/Cooked/Mobile -IncludeOptInModels -VerifyCodec
```

See [ADR-0033](../Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md) (`16,384` assets/project catalog) and [resource-budgets.md](../Validation/resource-budgets.md) for runtime pool and object/component/model ceilings (`8192` components/World, `64`/owner, `64` retained models in the `4 MiB` `PlanPool`).
