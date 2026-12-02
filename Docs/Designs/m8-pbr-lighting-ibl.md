# Design Note: M8 — 3D PBR Rendering, Lights/CSM Shadows & SkyLight/IBL

- **Status**: Shipped *(Slices 1–4 Done — Verified)*
- **Date**: 2026-12-02
- **Owning Module(s) & Layer**: `Asset` (L3), `RenderBackend` (L1), `RenderCore` (L4), `World` (L4), `Renderer` (L5), `EngineRuntime` (L5), `FilamentBackend` (L3/Private), `GameFramework` (L6), `SceneFramework` (L6), `HostAssetFormat` (Engine Host), `AssetCooker` (Engine Host), `WorldLevelTool` (Framework Host), `Sandbox` (Project)
- **Related ADRs / Contracts**: [ADR-0034](../Architecture/Decisions/0034-pbr-lighting-and-environment-pipeline.md) *(Accepted)*, [ADR-0031](../Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), [ADR-0032](../Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md), [ADR-0033](../Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md), [ADR-0035](../Architecture/Decisions/0035-horizontal-component-domains-and-world-storages.md), [ADR-0036](../Architecture/Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md), [ADR-0037](../Architecture/Decisions/0037-open-asset-type-registration-and-typed-gpu-pools.md), [rendering.md](../Architecture/Contracts/rendering.md), [assets-and-resources.md](../Architecture/Contracts/assets-and-resources.md), [resource-budgets.md](../Validation/resource-budgets.md)

---

## 1. Goal & Non-Goals

- **Goal**:
  - Upgrade the runtime rendering pipeline from unlit flat shading to full glTF 2.0 Metallic-Roughness PBR (`StandardPbr`, `StandardPbrMasked`, `StandardPbrTransparent`) with 48B tangent-space cooked meshes, `1×1` fallback PBR textures, ACES Filmic tone mapping, and camera `exposureEv100`.
  - Deliver physically based dynamic lighting (`DirectionalLight` with CSM shadows in Lux; `PointLight` and `SpotLight` in Lumens + falloff/cones) and `SkyLight` / `.jetenv` (`cmgen`-cooked prefiltered IBL + Skybox + SH3), authored uniformly as components in `.jetlevel` Schema 5.
  - Implement a generalized Multi-Frame GPU Upload Scheduler (`FilamentUploadScheduler`) and explicit `RenderQualityProfile` (Windows Desktop default + Android Mobile auto-profile) staying strictly inside existing `resource-budgets.md` pools.
- **Non-Goals**:
  - Baked Lightmaps / Lumen GI, Material Node Graph, Procedural `SkyAtmosphere`, Volumetric Fog, heavy Post-Processing (Bloom/SSAO/SSR).
  - GPU block-compressed textures (KTX2/BC6H/BC7/ASTC — deferred to M12 without re-importing `.jettex`/`.jetenv`).
  - Punctual light shadows (`maxSpotLightShadows = 0` in M8, `castShadows` field reserved on schema/contracts).

---

## 2. Boundaries, Ownership & Teardown (Priority 1 & 2)

- **DAG**: **Zero new module dependencies** in `Scripts/Build/JetEngineModules.psd1`. Only new `.cpp`/test files are registered under existing targets (`World`, `GameFramework`, `SceneFramework`, `WorldLevelTool`, and their test targets). Filament/Vulkan headers stay strictly inside `FilamentBackend/Private/**`; `cmgen.exe` stays Windows host-only.
- **Ownership**:
  - `EnvironmentHandle` (`filament::IndirectLight` + `filament::Skybox` + 2 `filament::Texture` cubemaps): owned by `FilamentEnvironmentPool` behind `FilamentResourceManager` (accounted via `FilamentBudgetGuard`, retired via `FilamentFenceRetirer`) and residency/pin-managed by `GpuEnvironmentPool` + `GpuResidencyLedger` inside `GpuContentStore` (`ADR-0037`).
  - Dynamic Lights (`filament::LightManager` entities), transient CSM shadow maps (render-target memory outside the asset pool per `Docs/Validation/resource-budgets.md`), and pre-allocated fallback `solidSkybox_`: owned exclusively by `FilamentSceneSync` (reconciled per frame by stable `objectId`; CSM shadow maps released immediately when the directional light is removed/disabled, level closes, or `deviceEpoch` changes).
  - Master PBR `.filamat` templates + `1×1` fallback PBR textures: owned by `FilamentTextureMaterialPool`.
  - ACES `filament::ColorGrading`: owned by `FilamentDevice`.
  - Light/SkyLight technical storages: owned by `World` via fixed-slot `IWorldStorage` channels (`LightStorage` at `kLightStorageSlot = 1`, `SkyLightStorage` at `kSkyLightStorageSlot = 2`, `ADR-0035`) with automatic `OnEntityDestroyed` / `OnLevelClosing` cleanup and zero hardcoded light methods on `World` core.
  - Light/SkyLight gameplay domains: owned by `PlayWorldState` via fixed-slot `IComponentDomain` (`LightDomain` at `kLightDomainSlot = 2`, `SkyLightDomain` at `kSkyLightDomainSlot = 3`, `ADR-0035`) with zero concrete light references in `PlayWorldState` or `PlayComponentDispatcher`. `DirectionalLightComponent`, `PointLightComponent`, and `SpotLightComponent` share a lightweight `LightComponent : public SceneComponent` base class so `LightDomain::HandledClass()` (`&LightComponent::StaticClass()`) matches all three via `PlayWorldState::ResolveDomainSlot` (`ClassDescendsFrom`).
- **Extension Seam & Blast-Radius Audit (Slices 3–4 under `ADR-0035` / `ADR-0036` / `ADR-0037`)**:
  - **Extension Axes**:
    - `World` + `GameFramework` (`ADR-0035`): `LightStorage`/`SkyLightStorage` (`IWorldStorage` slots 1–2) and `LightDomain`/`SkyLightDomain` (`IComponentDomain` slots 2–3).
    - `RenderBackend` (Immutable Descriptor): `ISceneSubmitter::SubmitScene(const RenderSceneSubmission&, std::uint64_t&)` packages `view`, `items/itemCount`, and `lights/lightCount` into a single descriptor struct (clean pre-1.0 break, zero future signature churn for M9/M10).
    - `SceneFramework` (Slice 4): register the 4 lighting component codecs via `WorldTypeRegistry::RegisterComponent` and declare `.jetenv` `AssetId` inside the `jet.skyLight` codec's `dependencies` callback — **zero edits to `PreparedLevel.cpp`** (respecting the hard 64-dependency-per-level ceiling in `LevelDocument.h`).
  - **Coordinator Coupling Check**: **0** concrete light/skylight methods or fields added to `World`, `PlayWorldState`, `PlayComponentDispatcher`, `EngineRuntime`, or `PreparedLevel`; each light component friends only its owning domain (`LightDomain` / `SkyLightDomain`, `friend <= 1`).
- **Teardown & Atomic Rollback**:
  - **Shutdown order**: `engine_->flushAndWait()` (shutdown only) -> `FilamentSceneSync::Shutdown()` (detach `IndirectLight`/`Skybox`, destroy lights + CSM shadow maps, renderables, `solidSkybox_`) -> `FilamentResourceManager::DestroyAllForShutdown()` (`instances -> environments -> meshes -> textures -> templates -> fallbacks`) -> `FilamentDevice::Shutdown()` (`view_->setColorGrading(nullptr)`, destroy `colorGrading_`, `swapChain_`, `view_`, `scene_`, `camera_`, `renderer_`, `Engine::destroy`).
  - **Cook rollback**: `cmgen` runs in a unique RAII-cleaned temp dir; final `.jetenv`/`.jec` emitted via temp + atomic rename (`WriteChanged`); any error leaves zero partial files.
  - **Runtime rollback**: Validate payload + reserve total GPU pool bytes atomically before creating native Filament objects; on failure destroy partial objects, refund budget counters, and retain previous `SkyLight` / `solidColor` fallback.

---

## 3. Public API & Format Changes (Priority 4 & 5)

### 3.1 Wire Formats (Little-Endian, Engine-Neutral)
- **Cooked Mesh (`JETCOOK3`, `AssetKind::Mesh = 1`)** *(Implemented in Slice 1)*: Vertex chunk tag `1` uses `stride = 48` (`pos3 + normal3 + tangent4 + uv2`), keeping `stride = 32` decode fallback for legacy unlit tests. `FilamentMeshPool` packs `(N, T)` into `VertexAttribute::TANGENTS` (`SHORT4` normalized quaternion via `packSnorm16`) -> compact 28B GPU vertex.
- **Cooked Material v2 (`AssetKind::Material = 3`)** *(Implemented in Slice 1)*: Chunk tag `5` begins with `magic[4]="JMAT"`, `version=2`, `templateKind` (`1=UnlitColor, 2=UnlitTextured, 3=StandardPbrOpaque, 4=StandardPbrMasked, 5=StandardPbrTransparent`), `doubleSided`, PBR factors, `textureMask` (5 bits), `AssetId textures[5]` (176B fixed, finite-checked), plus `kChunkTagDeps` (`0x53504544`) for all referenced textures; legacy v1 fallback retained.
- **Master `.mat` Shaders (`Engine/Content/Materials/`)** *(Implemented in Slice 1)*: `StandardPbr.mat`, `StandardPbrMasked.mat`, `StandardPbrTransparent.mat` compiled via `matc`, binding 5 PBR samplers with `1×1` fallbacks (`whiteSrgb`, `whiteLinear`, `flatNormal`, `blackSrgb`).
- **Authored `.jetenv` (`JETENV01` v1) & Per-Profile Cooked Environment (`AssetKind::Environment = 7`, FourCC `'ENV1'`)** *(Base implemented in Slice 2; per-profile cook profile flag completed in Slice 4)*:
  - `JETENV01` (`JetEnvCodec.h`): `magic[8]="JETENV01"`, `version=1`, `assetId[16]`, `sourceEncoding` (`1=HDR|2=EXR`), `iblSizeDesktop=128`, `iblSizeMobile=128`, `skyboxSizeDesktop=1024`, `skyboxSizeMobile=512`, `defaultIntensityLux=30000`, `payloadBytes` (`<=128 MiB`), `importSource` (`<=1024B`), raw `.hdr`/`.exr` bytes.
  - `AssetCooker` runs `cmgen.exe` in 2 passes (IBL `128` + SH3; Skybox `1024` for `Desktop` or `512` for `Mobile`) and emits `JETCOOK3` chunks (`kChunkTagEnvInfo=8`, `kChunkTagEnvSh3=9`, `kChunkTagEnvIblMips=10`, `kChunkTagEnvSkybox=11`). **Per-profile cooking (`-Profile Desktop|Mobile`)** guarantees Desktop builds receive `1024` skyboxes (`~24.5 MiB`) while Android builds receive `512` skyboxes (`~6.5 MiB`), strictly obeying the `16 MiB` Android single-cooked-payload cap. Deterministic `Engine/Content/Environments/DefaultDaylight.jetenv` ships in repo.
- **`.jetlevel` Schema 5** *(Slice 4)*:
  - Accept `version ∈ {3, 4, 5}`. Keep Schema 3/4 backward-compatible.
  - Add optional `exposureEv100` (float, default `13.5`, finite) to `jet.camera` / `viewpoint` codec.
  - Register 4 component codecs via `WorldTypeRegistry::RegisterComponent`:
    - `jet.directionalLight`: `color[3]` (linear RGB, default `[1,1,1]`), `intensityLux` (float, default `100000`), `priority` (int32, default `0`), `castShadows` (bool, default `true`), `shadowDistance` (float, default `60.0`, clamped by profile).
    - `jet.pointLight`: `color[3]`, `intensityLumens` (float, default `1000`), `falloffRadius` (float, default `10.0`), `priority` (int32, default `0`), `castShadows` (bool, default `false`, reserved in M8).
    - `jet.spotLight`: `color[3]`, `intensityLumens` (float, default `1500`), `falloffRadius` (float, default `15.0`), `innerConeRadians` (float, default `0.35`), `outerConeRadians` (float, default `0.65`), `priority` (int32, default `0`), `castShadows` (bool, default `false`, reserved in M8).
    - `jet.skyLight`: `environment` (`"Content/.../*.jetenv"` asset path, resolved & rewritten on `move`, declared in codec `dependencies` callback), `intensityLux` (float, default `30000`), `yawRadians` (float, default `0`), `showSkybox` (bool, default `true`), `solidColor[4]` (linear RGBA validated `>= 0`; runtime opaque skybox pins alpha to `1.0`), `priority` (int32, default `0`).

### 3.2 Public Header Extensions (Slice 3 Contract Lock)
- **`RenderBackend/Public/RenderBackendTypes.h` & `ISceneSubmitter.h`**:
  - Already present from Slices 1–2: `EnvironmentHandle`, `MaterialInstanceOptions`, `CubemapPixelFormat`, `CubemapFaceMipData`, `EnvironmentUploadDesc`, `RenderQualityProfile`, `ToneMappingMode`, `RenderSkyLightState`, `RenderFrameView::{exposureEv100, toneMapping, skyLight}`.
  - Add in Slice 3:
    - `enum class RenderLightType : std::uint8_t { Directional = 0, Point = 1, Spot = 2 };`
    - `kMaxScenePunctualLights = 32`, `kMaxSceneLights = 33` (1 directional + up to 32 punctual).
    - `struct RenderLightItem final { std::uint64_t objectId = 0; RenderLightType type = RenderLightType::Point; Math::Vec3 position{}; Math::Vec3 direction{0.0F, 0.0F, -1.0F}; Math::Vec3 color{1.0F, 1.0F, 1.0F}; float intensity = 1000.0F; float falloffRadius = 10.0F; float innerConeRadians = 0.35F; float outerConeRadians = 0.65F; std::int32_t priority = 0; bool castShadows = false; };`
    - `struct RenderSceneSubmission final { RenderFrameView view{}; const RenderDrawItem* items = nullptr; std::size_t itemCount = 0; const RenderLightItem* lights = nullptr; std::size_t lightCount = 0; };`
    - Update `ISceneSubmitter::SubmitScene(const RenderSceneSubmission& submission, std::uint64_t& outSubmissionSerial) = 0;` (clean pre-1.0 break across `SceneRenderer`, `FilamentSceneSync`, and test backends — zero legacy positional overload).
- **`RenderCore/Public/RenderScene.h` & `RenderSceneBuilder.h`**:
  - Extend `RenderView` with `float exposureEv100 = 13.5F;` and `RenderBackend::ToneMappingMode toneMapping = RenderBackend::ToneMappingMode::AcesFilmic;`.
  - Add L4 asset-facing `RenderSceneLight` (matching `RenderLightItem` fields) and `RenderSceneSkyLight` (`Asset::AssetId environmentAsset{}`, `float intensityLux = 30000.0F`, `float yawRadians = 0.0F`, `RenderBackend::Color solidColor{}`, `bool showSkybox = true`, `std::int32_t priority = 0`, `std::uint64_t objectId = 0`, `bool enabled = false`).
  - Store inline fixed-capacity `std::array<RenderSceneLight, RenderBackend::kMaxSceneLights> lights{}` + `std::size_t lightCount = 0` and `RenderSceneSkyLight skyLight{}` on `RenderScene` (zero heap allocation); expose `AddLight(const RenderSceneLight&)` and `SetSkyLight(const RenderSceneSkyLight&)` on `RenderSceneBuilder` (deterministic highest-priority/lowest-objectId selection when multiple directional or sky lights exist).
- **`EngineRuntime` Exposure Bridge**:
  - Add `float exposureEv100 = 13.5F;` to `ViewpointDesc` in `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h`.
  - Copy `view.exposureEv100 = viewpoint.exposureEv100;` inside `RuntimeFramePipeline::RunExtractPhase` (`Engine/Source/Runtime/EngineRuntime/Private/RuntimeFramePipeline.cpp`) when building `RenderCore::RenderView`.
- **`World/Public/` (`ADR-0035`)**:
  - Define `kLightStorageSlot = 1` and `kSkyLightStorageSlot = 2` in `Engine/Source/Runtime/World/Public/IWorldStorage.h`.
  - Add `LightStorage` (`WorldLightDesc`, `SetLight`, `ClearLight`) and `SkyLightStorage` (`WorldSkyLightDesc`, `SetSkyLight`, `ClearSkyLight`) implementing `IWorldStorage`, registered in `World::World` ctor only (zero concrete light methods on `World`). Each storage extracts via `IWorldStorage::ExtractRenderScene` gated by `LevelSlot::published && !closing && visible`, extracting world position & RH `-Z` forward direction from `worldMatrix`.
- **`Renderer` (`SceneRenderer`) SkyLight L4→L1 Pinning & Fence-Safe Fallback**:
  - `SceneRenderer::PinFrame` reads `scene.skyLight`: if `!scene.skyLight.enabled`, clears active skyLight (no implicit `DefaultDaylight`); if `environmentAsset.IsValid()`, calls `GpuContentStore::EnsureEnvironment` + `PinEnvironment`.
  - **Fence-safe dynamic swap fallback**: while a newly requested environment is uploading across frames, `SceneRenderer` keeps the previous ready `EnvironmentHandle` pinned until the new environment resolves cleanly; if no ready environment exists or admission fails, falls back non-blockingly to `solidColor` (`environment = {}`) without stalling.
  - `SceneRenderer::SubmitFrame` populates `RenderSceneSubmission` (`frameView.exposureEv100`, `frameView.toneMapping`, `frameView.skyLight`, `drawItems_`, and fixed-capacity `lightItems_`) with zero steady-state heap allocations.
- **`GameFramework` (`ADR-0035`)**:
  - Add `float exposureEv100 = 13.5F;` to `CameraSettings` (`Framework/Source/GameFramework/Public/CameraComponent.h`) and validate finiteness in `CameraDomain::CheckPerspective`; forward it in `CameraDomain::NativeViewpoint()` into `EngineRuntime::ViewpointDesc`.
  - Add lightweight base `LightComponent : public SceneComponent` plus subclasses `DirectionalLightComponent`, `PointLightComponent`, `SpotLightComponent`, and standalone `SkyLightComponent : public SceneComponent` (all within `ComponentRecord <= 160 B`).
  - Back them with `LightDomain` (`kLightDomainSlot = 2`, `HandledClass() == &LightComponent::StaticClass()`) and `SkyLightDomain` (`kSkyLightDomainSlot = 3`, `HandledClass() == &SkyLightComponent::StaticClass()`), registered in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp` (zero edits to `PlayWorldState` or `PlayComponentDispatcher`).
- **Filament Pitfall Guards (`FilamentBackend/Private/**`)**:
  - `Camera::setExposure(float)` takes **linear exposure**, NOT raw EV100 -> convert via `1.0f / (1.2f * std::pow(2.0f, ev100))` *(already verified in `FilamentSceneSync.cpp`)*.
  - `IndirectLight::setRotation(mat3f)` rotates IBL natively; `Skybox` has no rotation API and inherits `IndirectLight` intensity when IBL is active. Solid fallback reuses one pre-allocated `solidSkybox_` via `setColor()`.

---

## 4. Memory, Threading, Hot-Path & Budgets (Priority 2 & 3)

| Profile / Cap | Windows (`DesktopDefault`) | Android (`MobileDefault`) | On Cap Exceeded / Accounting |
| :--- | ---: | ---: | :--- |
| GPU Asset Pool / Retiring | `256 MiB` / `64 MiB` *(unchanged)* | `128 MiB` / `32 MiB` *(unchanged)* | `CapacityExceeded` (atomic, zero partial) |
| Per-Frame GPU Upload Allowance | `8 MiB/frame` *(unchanged)* | `4 MiB/frame` *(unchanged)* | Multi-frame split via `FilamentUploadScheduler` |
| Max Single Cooked Payload | `64 MiB` *(unchanged)* | `16 MiB` *(unchanged)* | `CapacityExceeded` before upload |
| `.jetenv` Cooked Cubemap (per-profile) | Skybox `1024` + IBL `128` (`~24.5 MiB`, 3–4f) | Skybox `512` + IBL `128` (`~6.5 MiB`, 2f) | Cooked per `-Profile Desktop|Mobile` & validated at admission |
| CSM Shadow Map (Transient RT) | `1` dir, `3×2048` (`~24 MiB`, `<= 60m`) | `1` dir, `2×1024` (`~4 MiB`, `<= 45m`) | `shadowDistance` clamped to profile max; transient RT outside asset pool (`resource-budgets.md`); destroyed on dir-light removal / level close / epoch reset |
| Punctual Lights (Point + Spot) | `32` (`maxSpotLightShadows = 0`) | `16` (`maxSpotLightShadows = 0`) | Two-stage deterministic cap: `RenderSceneBuilder` keeps top-32 by `(priority desc, objectId asc)`, then `FilamentSceneSync` ranks by `(priority desc, distSq asc, objectId asc)` and clamps to `32`/`16` from `QualityProfile()` + diag |
| Active `SkyLight` | `1` | `1` | Deterministic pick `(priority desc, objectId asc)` + diag |

- **Generalized Multi-Frame GPU Upload Scheduler (`FilamentUploadScheduler`)**: Bounded queue (`kMaxPendingUploads = 64`), atomic total-byte reservation via `FilamentBudgetGuard`, multi-frame `Texture2D`/`Cubemap` step uploads `<= maxPerFrameUploadBytes_`, fence-safe retirement via `FilamentFenceRetirer` *(implemented & verified in Slices 1–2 + `ADR-0037`)*.
- **Threading & Hot-Path**: Disk IO & decode stay on `AssetSessionService` worker; `LevelContentSession` preloads `.jetenv` from the level dependency closure during initial level opening (zero frame-1 pop-in) with non-blocking previous-IBL/`solidColor` fallback on dynamic swaps or errors. `World::ExtractRenderScene` -> `RenderScene` -> `SceneRenderer` -> `FilamentSceneSync` runs on main thread with **zero per-frame heap allocations** and no `virtual` per-item dispatch.

---

## 5. Vertical Slices & Verification

### Slice 1 — Stage `cmgen`, Multi-Frame GPU Upload Scheduler & PBR Material/Mesh Pipeline *(Done — Verified)*
- **Implemented**: `cmgen.exe` staged via `Scripts/Build/BuildFilamentFoundation.ps1`; 3 PBR master shaders (`Engine/Content/Materials/StandardPbr.mat`, `StandardPbrMasked.mat`, `StandardPbrTransparent.mat`); 48B `JETCOOK3` mesh stride + `TANGENTS` quaternion packing (`FilamentMeshPool`); `CookedMaterialV2` (`JMAT`, 5 texture slots, `kChunkTagDeps`) + legacy v1 fallback; `1×1` fallback PBR textures (`FilamentTextureMaterialPool`); multi-frame `FilamentUploadScheduler` (`kMaxPendingUploads = 64`) + `FilamentFenceRetirer` (`ADR-0037`).

### Slice 2 — `.jetenv` Asset Pipeline (`cmgen`), `SkyLight`/IBL GPU Pools & ACES Tone Mapping *(Done — Verified; runtime scene consumer wired in Slice 3)*
- **Implemented**: `AssetKind::Environment = 7` / FourCC `'ENV1'` + chunk tags `8–11` (`Engine/Source/Runtime/Asset/Public/CookedPayload.h`, `AssetTypeId.h`); `JETENV01` codec (`HostAssetFormat`); `EnvImporter`/`EnvCooker` registered via `IAssetCookerRegistry` (`AssetCooker`); deterministic `Engine/Content/Environments/DefaultDaylight.jetenv`; `EnvironmentHandle` + `RenderQualityProfile` + `RenderSkyLightState` + `RenderFrameView::{exposureEv100, toneMapping, skyLight}` (`RenderBackend`); `GpuEnvironmentPool` + `GpuContentStore::{Ensure,Resolve,Pin}Environment` (`RenderCore`); `FilamentEnvironmentPool`, ACES `ColorGrading` (`FilamentDevice`), and `exposureEv100 -> linear` + `solidSkybox_` (`FilamentSceneSync`).

### Slice 3 — Dynamic Lights, CSM Shadows & `World` / `GameFramework` Components (`ADR-0035` Seam Proof) *(Done — Verified)*
- **Files**:
  - `Engine/Source/Runtime/RenderBackend/Public/RenderBackendTypes.h` (`RenderLightType`, `kMaxScenePunctualLights = 32`, `kMaxSceneLights = 33`, `RenderLightItem`, `RenderSceneSubmission`) & `Engine/Source/Runtime/RenderBackend/Public/ISceneSubmitter.h` (`SubmitScene(const RenderSceneSubmission&, std::uint64_t&)`) + update existing test backends/callers (`NullRenderBackend.h`, `ResidencyTestBackend.h`, `HeadlessHostSmokeTests.cpp`, `MeshSelectionMutationTests.cpp`, etc.)
  - `Engine/Source/Runtime/RenderCore/Public/RenderScene.h`, `Engine/Source/Runtime/RenderCore/Public/RenderSceneBuilder.h`, `Engine/Source/Runtime/RenderCore/Private/RenderSceneBuilder.cpp`, and RenderCore tests (`RenderView::{exposureEv100, toneMapping}`, `RenderSceneLight`, `RenderSceneSkyLight`, fixed `std::array<RenderSceneLight, 33>`, `AddLight`/`SetSkyLight`)
  - `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` (`ViewpointDesc::exposureEv100`) & `Engine/Source/Runtime/EngineRuntime/Private/RuntimeFramePipeline.cpp` (forward `viewpoint.exposureEv100` to `RenderView`)
  - `Engine/Source/Runtime/World/Public/IWorldStorage.h` (`kLightStorageSlot = 1`, `kSkyLightStorageSlot = 2`), new `LightStorage.{h,cpp}` & `SkyLightStorage.{h,cpp}` under `World`, `Engine/Source/Runtime/World/Private/World.cpp` *(register the 2 storages in ctor only — zero hardcoded light methods on `World`)*, and World tests
  - `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h`, `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`, and Renderer tests (`PinFrame` env pinning + fence-safe previous-env swap fallback + no-SkyLight rule + `RenderSceneSubmission` assembly)
  - `Engine/Source/Runtime/FilamentBackend/Private/FilamentSceneSync.h`, `Engine/Source/Runtime/FilamentBackend/Private/FilamentSceneSync.cpp`, and FilamentBackend tests (`RenderSceneSubmission`, Directional CSM `3×2048`/`2×1024`, Point, Spot reconcile by `objectId`, profile-aware 32/16 deterministic clamp `(priority desc, distSq asc, objectId asc)`, CSM teardown on light removal / level close / `deviceEpoch` change)
  - `Framework/Source/GameFramework/Public/CameraComponent.h` (`exposureEv100`), `Framework/Source/GameFramework/Private/CameraDomain.cpp` (validate & forward `exposureEv100` in `NativeViewpoint`), new `LightComponent.{h,cpp}`, `DirectionalLightComponent.{h,cpp}`, `PointLightComponent.{h,cpp}`, `SpotLightComponent.{h,cpp}`, `SkyLightComponent.{h,cpp}`, new `LightDomain.{h,cpp}` (`kLightDomainSlot = 2`, `HandledClass() == &LightComponent::StaticClass()`) & `SkyLightDomain.{h,cpp}` (`kSkyLightDomainSlot = 3`), `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp` *(register domains only — zero edits to `PlayWorldState` or `PlayComponentDispatcher`)*, and GameFramework tests
  - `Scripts/Build/JetEngineModules.psd1` *(register new `.cpp`/test files in existing `World`/`GameFramework` targets — 0 new DAG edges)*
- **Tests**:
  - `LightStorage`/`SkyLightStorage` level visibility/closing/destroy gating & RH `-Z` forward extraction (0 alloc/frame, 0 per-entity virtual).
  - `CameraComponent::exposureEv100` → `ViewpointDesc` → `RuntimeFramePipeline` → `RenderView` → `RenderFrameView` end-to-end flow.
  - `SceneRenderer` env pinning, fence-safe dynamic SkyLight swap fallback (previous IBL retained while uploading), error fallback to `solidColor`, and no-SkyLight rule (no implicit `DefaultDaylight`).
  - `FilamentSceneSync` `RenderSceneSubmission`, Directional CSM (`3×2048` PC / `2×1024` Mobile), Point/Spot reconcile, >cap deterministic clamping (`32` PC / `16` Mobile), and `deviceEpoch` recovery + clean CSM teardown.
  - `GameFramework` `LightComponent` hierarchy routing to `LightDomain`, `SkyLightDomain` validation, `ComponentRecord <= 160 B` sizeof guards, `GameFrameworkPublicContractCompile`, and `Tests/Architecture/verify-structural-health.ps1` (**0** new coupling warnings).
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module RenderCore
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module World
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module Renderer
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module EngineRuntime
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module GameFramework
  powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-architecture.ps1
  ```

### Slice 4 — `.jetlevel` Schema 5, Per-Profile `.jetenv` Cook, PBR Showcase Level & Win64/Android Vulkan Verification *(Done — Verified)*
- **Files**:
  - `Framework/Source/SceneFramework/Public/LevelDocument.h`, `Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp`, `Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp`, `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`, and SceneFramework tests *(register 4 light/skyLight codecs via `WorldTypeRegistry::RegisterComponent` + `dependencies` callback for `.jetenv` within the 64-dependency level cap; add optional `exposureEv100` to `jet.camera`; preload `.jetenv` in `LevelContentSession` from dependency closure; **zero edits to `PreparedLevel.cpp`**)*
  - `Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp`, `WorldLevelCooker.cpp`, `StartupConfigParser.cpp`, `AuthoringOperations.cpp`, and WorldLevelTool tests *(accept Schema `{3, 4, 5}`, resolve & rewrite `.jetenv` path on `move`)*
  - `Engine/Source/Programs/AssetCooker` + `Scripts/Build/CookLevelStreamingContent.ps1`, `Scripts/Build/CookProjectContent.ps1`, `Scripts/Build/VerifyCookedClosure.ps1` *(add `-Profile Desktop|Mobile` selection so Desktop cooks `1024` skybox and Mobile cooks `512` skybox under the `16 MiB` Android payload cap; include `AssetKind::Environment` in closure verification)*
  - `Projects/Sandbox/Content/Levels/` *(PBR Showcase `.jetlevel` Schema 5: floor + Opaque/Masked/Translucent glTF PBR models + Dir CSM + Point + Spot + `DefaultDaylight.jetenv`)*
  - `Docs/Architecture/CAPABILITY-MAP.md`, `Docs/Designs/m8-pbr-lighting-ibl.md` (`Shipped`), `Docs/Architecture/Decisions/0034-pbr-lighting-and-environment-pipeline.md` (`Accepted` + `README.md` lineage on owner approval), `Docs/ROADMAP.md`, `Docs/Guides/authoring.md`
- **Tests**: Schema 5 parse/validate/cook + Schema 3/4 backward compat; `environment` path resolution & `move` rewrite; `AssetKind::Environment` closure (within 64-dependency ceiling); per-profile `.jetenv` cook (`Desktop 1024` vs `Mobile 512 <= 16 MiB`); `LevelContentSession` preload (zero pop-in, zero implicit `DefaultDaylight` when omitted).
- **Final Gate**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module AssetCooker
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module SceneFramework
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module WorldLevelTool
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Release
  ```
  Plus Win64 Vulkan & Android Vulkan visual smoke check on the M8 PBR showcase level (ACES color, metallic/roughness/normal/emissive, Opaque/Mask/Blend sorting, CSM shadows, Point/Spot lights, Skybox/IBL reflections).
