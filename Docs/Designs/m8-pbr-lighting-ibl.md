# Design Note: M8 — 3D PBR Rendering, Lights/CSM Shadows & SkyLight/IBL

- **Status**: Draft
- **Date**: 2026-12-01
- **Owning Module(s) & Layer**: `Asset` (L3), `RenderBackend` (L1), `RenderCore` (L4), `World` (L4), `Renderer` (L5), `FilamentBackend` (L3/Private), `GameFramework` (L6), `SceneFramework` (L6), `HostAssetFormat` (Engine Host), `AssetCooker` (Engine Host), `WorldLevelTool` (Framework Host), `Sandbox` (Project)
- **Related ADRs / Contracts**: [ADR-0034](../Architecture/Decisions/0034-pbr-lighting-and-environment-pipeline.md) *(Proposed)*, [ADR-0031](../Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), [ADR-0032](../Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md), [ADR-0033](../Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md), [ADR-0035](../Architecture/Decisions/0035-horizontal-component-domains-and-world-storages.md), [ADR-0037](../Architecture/Decisions/0037-open-asset-type-registration-and-typed-gpu-pools.md), [rendering.md](../Architecture/Contracts/rendering.md), [assets-and-resources.md](../Architecture/Contracts/assets-and-resources.md), [resource-budgets.md](../Validation/resource-budgets.md)

---

## 1. Goal & Non-Goals

- **Goal**:
  - Upgrade the runtime rendering pipeline from unlit flat shading to full glTF 2.0 Metallic-Roughness PBR (`StandardPbr`, `StandardPbrMasked`, `StandardPbrTransparent`) with 48B tangent-space cooked meshes, `1×1` fallback PBR textures, ACES Filmic tone mapping, and camera `exposureEv100`.
  - Deliver physically based dynamic lighting (`DirectionalLight` with CSM shadows in Lux; `PointLight` and `SpotLight` in Lumens + falloff/cones) and `SkyLight` / `.jetenv` (`cmgen`-cooked prefiltered IBL + Skybox + SH3), authored uniformly as components in `.jetlevel` Schema 5.
  - Implement a generalized Multi-Frame GPU Upload Scheduler (`FilamentResourceManager`) and explicit `RenderQualityProfile` (Windows Desktop default + Android Mobile auto-profile) staying strictly inside existing `resource-budgets.md` pools.
- **Non-Goals**:
  - Baked Lightmaps / Lumen GI, Material Node Graph, Procedural `SkyAtmosphere`, Volumetric Fog, heavy Post-Processing (Bloom/SSAO/SSR).
  - GPU block-compressed textures (KTX2/BC6H/BC7/ASTC — deferred to M12 without re-importing `.jettex`/`.jetenv`).
  - Punctual light shadows (`maxSpotLightShadows = 0` in M8, `castShadows` field reserved on schema/contracts).

---

## 2. Boundaries, Ownership & Teardown (Priority 1 & 2)

- **DAG**: **Zero new module dependencies** in `Scripts/Build/JetEngineModules.psd1`. Only new `.cpp`/test files are registered under existing targets (`HostAssetFormat`, `AssetCooker`, `GameFramework`, and their test targets). Filament/Vulkan headers stay strictly inside `FilamentBackend/Private/**`; `cmgen.exe` stays Windows host-only.
- **Ownership**:
  - `EnvironmentHandle` (`filament::IndirectLight` + `filament::Skybox` + 2 `filament::Texture` cubemaps): owned by `FilamentEnvironmentPool` behind `FilamentResourceManager` (accounted via `FilamentBudgetGuard`, retired via `FilamentFenceRetirer`) and residency/pin-managed by `GpuEnvironmentPool` + `GpuResidencyLedger` inside `GpuContentStore` (`ADR-0037`).
  - Dynamic Lights (`filament::LightManager` entities) and pre-allocated fallback `solidSkybox_`: owned exclusively by `FilamentSceneSync` (reconciled per frame by stable `objectId`).
  - Master PBR `.filamat` templates + `1×1` fallback PBR textures: owned by `FilamentTextureMaterialPool`.
  - ACES `filament::ColorGrading`: owned by `FilamentDevice`.
  - Light/SkyLight technical storages: owned by `World` via fixed-slot `IWorldStorage` channels (`LightStorage` at `kLightStorageSlot = 1`, `SkyLightStorage` at `kSkyLightStorageSlot = 2`, `ADR-0035`) with automatic `OnEntityDestroyed` / `OnLevelClosing` cleanup and zero hardcoded light methods on `World` core.
  - Light/SkyLight gameplay domains: owned by `PlayWorldState` via fixed-slot `IComponentDomain` (`LightDomain` at `kLightDomainSlot = 2`, `SkyLightDomain` at `kSkyLightDomainSlot = 3`, `ADR-0035`) with zero concrete light references in `PlayWorldState` or `PlayComponentDispatcher`.
- **Extension Seam & Blast-Radius Audit (Slice 3+ under `ADR-0035` / `ADR-0037`)**:
  - **Extension Axis**: Component Domain & `WorldStorage` (`ADR-0035`) for `DirectionalLightComponent`, `PointLightComponent`, `SpotLightComponent`, `SkyLightComponent`; Typed GPU Pools (`ADR-0037`) already established for `Environment`.
  - **Coordinator Coupling Check**: **0** concrete light/skylight methods or fields added to `World`, `PlayWorldState`, `PlayComponentDispatcher`, or `EngineRuntime`; each component friends only its owning domain (`LightDomain` / `SkyLightDomain`, `friend <= 1`).
- **Teardown & Atomic Rollback**:
  - **Shutdown order**: `engine_->flushAndWait()` (shutdown only) -> `FilamentSceneSync::Shutdown()` (detach `IndirectLight`/`Skybox`, destroy lights, renderables, `solidSkybox_`) -> `FilamentResourceManager::DestroyAllForShutdown()` (`instances -> environments -> meshes -> textures -> templates -> fallbacks`) -> `FilamentDevice::Shutdown()` (`view_->setColorGrading(nullptr)`, destroy `colorGrading_`, `swapChain_`, `view_`, `scene_`, `camera_`, `renderer_`, `Engine::destroy`).
  - **Cook rollback**: `cmgen` runs in a unique RAII-cleaned temp dir; final `.jetenv`/`.jec` emitted via temp + atomic rename (`WriteChanged`); any error leaves zero partial files.
  - **Runtime rollback**: Validate payload + reserve total GPU pool bytes atomically before creating native Filament objects; on failure destroy partial objects, refund budget counters, and retain previous `SkyLight` / `solidColor` fallback.

---

## 3. Public API & Format Changes (Priority 4 & 5)

### 3.1 Wire Formats (Little-Endian, Engine-Neutral)
- **Cooked Mesh (`JETCOOK3`, `AssetKind::Mesh = 1`)**: Vertex chunk tag `1` uses `stride = 48` (`pos3 + normal3 + tangent4 + uv2`, exact copy of `JetMeshVertex`), keeping `stride = 32` decode fallback for legacy unlit tests. `FilamentResourceManager` packs `(N, T)` into `VertexAttribute::TANGENTS` (`SHORT4` normalized quaternion via `mat3f::packTangentFrame({T, cross(N,T.xyz)*T.w, N})` + `packSnorm16`) -> compact 28B GPU vertex.
- **Cooked Material v2 (`AssetKind::Material = 3`)**: Chunk tag `5` begins with `magic[4]="JMAT"`, `version=2`, `templateKind` (`1=UnlitColor, 2=UnlitTextured, 3=StandardPbrOpaque, 4=StandardPbrMasked, 5=StandardPbrTransparent`), `doubleSided`, `baseColorFactor[4]`, `emissiveFactor[3]`, `metallicFactor`, `roughnessFactor`, `normalScale`, `occlusionStrength`, `alphaCutoff`, `textureMask` (5 bits), `AssetId textures[5]` (144B fixed, finite-checked), plus `kChunkTagDeps` (`0x53504544`, 48B entries) for all referenced textures. Legacy v1 payloads remain decoded when magic != `"JMAT"`.
- **Master `.mat` Shaders (`Engine/Content/Materials/`)**: `StandardPbr.mat` (`opaque`), `StandardPbrMasked.mat` (`masked`, runtime `setMaskThreshold`), `StandardPbrTransparent.mat` (`transparent`), all with `shadingModel: lit`, `doubleSided: false` (allows runtime `setDoubleSided`), `requires: [uv0]`. Fragment binds `baseColorFactor`, `emissiveFactor`, `metallicFactor`, `roughnessFactor`, `normalScale`, `occlusionStrength` and 5 samplers (`baseColorMap`, `metallicRoughnessMap`, `normalMap`, `occlusionMap`, `emissiveMap`); normal is assigned **before** `prepareMaterial(material)`; `roughness = clamp(mr.g * roughnessFactor, 0.04, 1.0)`. Unbound maps bind `1×1` fallbacks (`whiteSrgb`, `whiteLinear`, `flatNormal (128,128,255)`, `blackSrgb`).
- **Authored `.jetenv` (`JETENV01` v1) & Cooked Environment (`AssetKind::Environment = 7`)**:
  - `JETENV01` (`HostAssetFormat/Public/JetEnvCodec.h`): `magic[8]="JETENV01"`, `version=1`, `assetId[16]`, `sourceEncoding` (`1=HDR|2=EXR`), `iblSizeDesktop=128`, `iblSizeMobile=128`, `skyboxSizeDesktop=1024`, `skyboxSizeMobile=512`, `defaultIntensityLux=30000`, `payloadBytes` (`<=128 MiB`), `importSource` (`<=1024B`), raw `.hdr`/`.exr` bytes.
  - `AssetCooker` runs `cmgen.exe` in 2 passes: (1) `-q --format=ktx --size=128 --ibl-samples=1024 --deploy=<tmpIbl>` (IBL mip chain + KTX1 `sh` metadata), (2) `-q --format=ktx --size=<1024|512> --extract=<tmpSky>` (mirrored skybox). Unpacks KTX1 (`GL_R11F_G11F_B10F = 0x8C3A`) into `JETCOOK3` chunks: `kChunkTagEnvInfo = 8` (24B), `kChunkTagEnvSh3 = 9` (`9×12B`), `kChunkTagEnvIblMips = 10` (mip-major, face-minor), `kChunkTagEnvSkybox = 11` (6 faces). Deterministic `Engine/Content/Environments/DefaultDaylight.jetenv` generated via `AssetCooker generate-default-env`.
- **`.jetlevel` Schema 5**: Accept `version ∈ {3, 4, 5}`. Adds `jet.directionalLight`, `jet.pointLight`, `jet.spotLight`, `jet.skyLight` (with `environment = "Content/.../*.jetenv"` path resolved & rewritten on `move`), and `exposureEv100` on `jet.camera`/`viewpoint`.

### 3.2 Public Header Extensions
- **`Asset/Public/CookedPayload.h`**: Add `AssetKind::Environment = 7`, chunk tags `kChunkTagEnvInfo = 8`, `kChunkTagEnvSh3 = 9`, `kChunkTagEnvIblMips = 10`, `kChunkTagEnvSkybox = 11`.
- **`RenderBackend/Public/RenderBackendTypes.h`**: Add `EnvironmentHandle`, `MaterialInstanceOptions { alphaCutoff, doubleSided }`, `CubemapPixelFormat::R11G11B10F`, `CubemapFaceMipData`, `EnvironmentUploadDesc`, `RenderQualityProfile` (`DesktopDefault` / `MobileDefault`), `ToneMappingMode { AcesFilmic, Linear }`, `RenderLightType { Directional, Point, Spot }`, `kMaxScenePunctualLights = 32`, `kMaxSceneLights = 33`, `RenderLightItem`, `RenderSkyLightState`; extend `MeshUploadDesc::IsValid()` (`32 || 48`) and `RenderFrameView` (`exposureEv100 = 13.5f`, `toneMapping`, `skyLight`).
- **`RenderBackend/Public/IRenderResourceService.h`, `IRenderUploadService.h` & `ISceneSubmitter.h`**: `CreateEnvironmentAsync`/`DestroyEnvironment`, `MaterialInstanceOptions` overload on `CreateMaterialInstance` (`IRenderResourceService`), `SetQualityProfile`/`QualityProfile` (`IRenderUploadService`, `ADR-0037`), and `SubmitScene(view, items, itemCount, lights, lightCount, outSubmissionSerial)` on `ISceneSubmitter` (keeping 4-arg inline forwarding for existing callers).
- **`RenderCore/Public/RenderScene.h`, `RenderSceneBuilder.h`, `GpuContentStore.h`**: Add `exposureEv100`/`toneMapping` on `RenderView`; inline fixed-cap `std::array<RenderSceneLight, 33> lights` + `RenderSceneSkyLight skyLight` on `RenderScene`; `AddLight`/`SetSkyLight` on `RenderSceneBuilder`; `EnsureEnvironment`/`ResolveEnvironment`/`PinEnvironment` on `GpuContentStore` (backed by `GpuEnvironmentPool`).
- **`World/Public/` (`ADR-0035`)**: Define `kLightStorageSlot = 1` and `kSkyLightStorageSlot = 2` in `IWorldStorage.h`; add new `LightStorage.h` (`WorldLightDesc`, `SetLight`, `ClearLight`) and `SkyLightStorage.h` (`WorldSkyLightDesc`, `SetSkyLight`, `ClearSkyLight`) implementing `IWorldStorage` (registered on `World` without adding concrete light methods to `World.h`). Each storage extracts via `WorldExtractContext` gated by `LevelSlot::published && !closing && visible` and computes RH `-Z` forward direction from `worldMatrix`.
- **`GameFramework/Public/` & `Private/` (`ADR-0035`)**: Add `CameraSettings::exposureEv100 = 13.5f`; add `DirectionalLightComponent`, `PointLightComponent`, `SpotLightComponent`, `SkyLightComponent` (all `SceneComponent` subclasses within `ComponentRecord <= 160 B`) backed by new `LightDomain` (`kLightDomainSlot = 2`) and `SkyLightDomain` (`kSkyLightDomainSlot = 3`) registered in `PlaySessionAdapter` (zero edits to `PlayWorldState` or `PlayComponentDispatcher`).
- **Filament Pitfall Guards (`FilamentBackend/Private/**`)**:
  - `Camera::setExposure(float)` takes **linear exposure**, NOT raw EV100 -> convert via `1.0f / (1.2f * std::pow(2.0f, ev100))`.
  - `IndirectLight::setRotation(mat3f)` rotates IBL natively; `Skybox` has no rotation API and inherits `IndirectLight` intensity when IBL is active. Solid fallback reuses one pre-allocated `solidSkybox_` via `setColor()` (zero per-frame alloc/destroy).

---

## 4. Memory, Threading, Hot-Path & Budgets (Priority 2 & 3)

| Profile / Cap | Windows (`DesktopDefault`) | Android (`MobileDefault`) | On Cap Exceeded |
| :--- | ---: | ---: | :--- |
| GPU Asset Pool / Retiring | `256 MiB` / `64 MiB` *(unchanged)* | `128 MiB` / `32 MiB` *(unchanged)* | `CapacityExceeded` (atomic, zero partial) |
| Per-Frame GPU Upload Allowance | `8 MiB/frame` *(unchanged)* | `4 MiB/frame` *(unchanged)* | Multi-frame split via Upload Scheduler |
| Max Single Cooked Payload | `64 MiB` *(unchanged)* | `16 MiB` *(unchanged)* | `CapacityExceeded` before upload |
| `.jetenv` Cooked Cubemap | Skybox `1024` + IBL `128` (`~24.5 MiB`, 3–4f) | Skybox `512` + IBL `128` (`~6.5 MiB`, 2f) | Validated at cook & admission |
| DirectionalLight + CSM | `1` light, `3×2048`, `60m` | `1` light, `2×1024`, `45m` | Deterministic pick `(priority, objectId)` |
| Punctual Lights (Point + Spot) | `32` (`maxSpotLightShadows = 0`) | `16` (`maxSpotLightShadows = 0`) | Deterministic clamp `(priority/dist, objectId)` + diag |
| Active `SkyLight` | `1` | `1` | Deterministic pick `(priority, objectId)` + diag |

- **Generalized Multi-Frame GPU Upload Scheduler (`FilamentResourceManager`)**: Bounded queue (`kMaxPendingUploads = 64`). Reserves full `totalGpuBytes` atomically on admission; splits `Texture2D` (mip or row-band `setImage`) and `Cubemap` (face/mip `setImage(..., zoffset=face, depth=1)`) into steps `<= maxPerFrameUploadBytes_`; advances FIFO on `BeginFrameBudget()` / `PollUpload()`; `CancelUpload`/`Destroy*` immediately drops pending CPU steps and retires native Filament handles via `TrackSubmissionFence` (zero steady-state `WaitIdle`).
- **Threading & Hot-Path**: Disk IO & decode stay on `AssetSessionService` worker; `LevelContentSession` preloads `.jetenv` during initial level opening (zero frame-1 pop-in) with non-blocking `solidColor`/previous-IBL fallback on dynamic swaps or errors. `World::ExtractRenderScene` -> `RenderScene` -> `SceneRenderer` -> `FilamentSceneSync` runs on main thread with **zero per-frame heap allocations** and no `virtual` per-item dispatch.

---

## 5. Vertical Slices & Verification

### Slice 1 — Stage `cmgen`, Multi-Frame GPU Upload Scheduler & PBR Material/Mesh Pipeline
- **Files**:
  - `Scripts/Build/BuildFilamentFoundation.ps1` (stage `bin/cmgen.exe`, expose `CmgenPath`)
  - `Engine/Content/Materials/{StandardPbr,StandardPbrMasked,StandardPbrTransparent}.mat` *(new)*
  - `Engine/Source/Runtime/Asset/Public/CookedPayload.h`, `Private/CookedPayload.cpp`, `Tests/{CookedPayloadTests,MaterialPackageTests}.cpp`
  - `Engine/Source/Programs/AssetCooker/Private/{ContentCooker,Main}.cpp`, `Engine/Source/Programs/AssetCooker/Tests/AssetCookerTests.cpp`
  - `Engine/Source/Runtime/RenderBackend/Public/{RenderBackendTypes,IRenderResourceService}.h`
  - `Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h`, `Private/GpuContentStore.cpp`, `Engine/Source/Runtime/RenderCore/Tests/*`
  - `Engine/Source/Runtime/FilamentBackend/Private/FilamentResourceManager.{h,cpp}`, `Engine/Source/Runtime/FilamentBackend/Tests/FilamentResourceManagerTests.cpp`
- **Tests**: 48B & legacy 32B `JETCOOK3` mesh validate/upload (`TANGENTS` quaternion); Material v2 (5 maps + `DEPS` + `alphaCutoff`/`doubleSided`) & legacy v1 fallback; `1×1` fallback PBR textures; Multi-Frame Upload Scheduler splits `> maxPerFrameUploadBytes` `Texture2D` within cap, `CancelUpload` mid-flight leaks 0 bytes, `CapacityExceeded` atomic rollback.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CompileFilamentMaterials.ps1 -Platform All
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module Asset
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module AssetCooker
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module RenderCore
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend
  ```

### Slice 2 — `.jetenv` Asset Pipeline (`cmgen`), `SkyLight`/IBL & ACES Tone Mapping
- **Files**:
  - `Engine/Source/Runtime/Asset/Public/CookedPayload.h`, `Private/CookedPayload.cpp`, `Engine/Source/Runtime/Asset/Tests/CookedPayloadTests.cpp`
  - `Engine/Source/Programs/HostAssetFormat/{Public/JetEnvCodec.h,Private/JetEnvCodec.cpp,Tests/JetEnvCodecTests.cpp}` *(new)*
  - `Engine/Source/Programs/AssetCooker/Private/{EnvImporter,EnvCooker}.{h,cpp}` *(new)*, `Private/{ContentCooker,Main}.cpp`, `Engine/Source/Programs/AssetCooker/Tests/AssetCookerTests.cpp`
  - `Engine/Content/Environments/DefaultDaylight.jetenv` *(new, deterministic)*
  - `Engine/Source/Runtime/RenderBackend/Public/{RenderBackendTypes,IRenderResourceService}.h`
  - `Engine/Source/Runtime/RenderCore/Public/{RenderScene,GpuContentStore}.h`, `Private/GpuContentStore.cpp`, `Tests/*`
  - `Engine/Source/Runtime/FilamentBackend/Private/{FilamentDevice,FilamentResourceManager,FilamentSceneSync}.{h,cpp}`, `Tests/*`
  - `Scripts/Build/JetEngineModules.psd1` *(register new `.cpp`/test files only — 0 new module deps)*
- **Tests**: `JETENV01` roundtrip & corruption reject; `AssetCooker` `generate-default-env`, `.hdr` import/reimport, two-pass `cmgen` cook (Win `1024`/`128`, Android `512`/`128`) & `cmgen`-fail atomic rollback; `EnvironmentHandle` face-by-face multi-frame upload, `GpuContentStore` pinning/scope release, ACES `ColorGrading` & `exposureEv100 -> linear` conversion, `solidSkybox_` fallback & clean teardown.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module Asset
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module HostAssetFormat
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module AssetCooker
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module RenderCore
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend
  ```

### Slice 3 — Dynamic Lights, CSM Shadows & `World` / `GameFramework` Components (`ADR-0035` Seam Proof)
- **Files**:
  - `Engine/Source/Runtime/RenderBackend/Public/{RenderBackendTypes,IRenderResourceService,IRenderUploadService,ISceneSubmitter}.h`
  - `Engine/Source/Runtime/RenderCore/Public/{RenderScene,RenderSceneBuilder}.h`, `Private/RenderSceneBuilder.cpp`, `Tests/*`
  - `Engine/Source/Runtime/World/Public/IWorldStorage.h` (slot constants `kLightStorageSlot = 1`, `kSkyLightStorageSlot = 2`), new `LightStorage.{h,cpp}` & `SkyLightStorage.{h,cpp}` *(new)*, `Engine/Source/Runtime/World/Private/World.cpp` *(register the 2 storages in ctor only — zero hardcoded light methods on `World`)*, `Tests/*`
  - `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h`, `Private/SceneRenderer.cpp`, `Tests/*`
  - `Engine/Source/Runtime/FilamentBackend/Private/FilamentSceneSync.{h,cpp}`, `Tests/*`
  - `Framework/Source/GameFramework/Public/CameraComponent.h` (`exposureEv100`), new `DirectionalLightComponent.{h,cpp}`, `PointLightComponent.{h,cpp}`, `SpotLightComponent.{h,cpp}`, `SkyLightComponent.{h,cpp}`, new `LightDomain.{h,cpp}` & `SkyLightDomain.{h,cpp}` *(new `IComponentDomain` slots 2–3)*, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp` *(register domains only — zero edits to `PlayWorldState` or `PlayComponentDispatcher`)*, `Tests/*`
  - `Scripts/Build/JetEngineModules.psd1` *(register new `.cpp`/test files in existing `World`/`GameFramework` targets — 0 new DAG edges)*
- **Tests**: `LightStorage`/`SkyLightStorage` level visibility/closing/destroy gating & RH `-Z` forward extraction (0 alloc/frame, 0 per-entity virtual); `SceneRenderer` env pinning + fallback; `FilamentSceneSync` Directional CSM (`3×2048` / `2×1024`), Point, Spot reconcile + >cap deterministic clamping + device-epoch recovery; `GameFramework` `LightDomain`/`SkyLightDomain` component validation, record-size budget guards, `GameFrameworkPublicContractCompile`, and `Tests/Architecture/verify-structural-health.ps1` (confirm **0** new coupling warnings).
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module RenderCore
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module World
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module Renderer
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module GameFramework
  ```

### Slice 4 — `.jetlevel` Schema 5, PBR Showcase Level & Win64/Android Vulkan Verification
- **Files**:
  - `Framework/Source/SceneFramework/Public/LevelDocument.h`, `Private/{CookedLevelDocument,PreparedLevel,LevelContentSession}.cpp`, `Tests/*`
  - `Framework/Source/Programs/WorldLevelTool/Private/{SourceDocumentParser,WorldLevelCooker,StartupConfigParser,AuthoringOperations}.cpp`, `Tests/*`
  - `Scripts/Build/{CookLevelStreamingContent,CookProjectContent,VerifyCookedClosure}.ps1`
  - `Projects/Sandbox/Content/Levels/*` *(PBR Showcase `.jetlevel` Schema 5: floor + Opaque/Masked/Translucent glTF PBR models + Dir CSM + Point + Spot + `DefaultDaylight.jetenv`)*
  - `Docs/Architecture/CAPABILITY-MAP.md`, `Docs/Designs/m8-pbr-lighting-ibl.md` (`Shipped`), `Docs/Architecture/Decisions/0034-pbr-lighting-and-environment-pipeline.md` (`Accepted` + `README.md` lineage on owner approval), `Docs/ROADMAP.md`, `Docs/Guides/authoring.md`
- **Tests**: Schema 5 parse/validate/cook + Schema 3/4 backward compat; `environment` path resolution & `move` rewrite; `AssetKind::Environment` closure; `LevelContentSession` preload (zero pop-in, zero implicit `DefaultDaylight` when omitted).
- **Final Gate**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module SceneFramework
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module WorldLevelTool
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Release
  ```
  Plus Win64 Vulkan & Android Vulkan visual smoke check on the M8 PBR showcase level (ACES color, metallic/roughness/normal/emissive, Opaque/Mask/Blend sorting, CSM shadows, Point/Spot lights, Skybox/IBL reflections).
