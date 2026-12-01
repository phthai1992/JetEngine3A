# JetEngine Capability Map

Machine-queryable (`python Tools/Agent/je-query.py cap <keyword>`) and human-readable index of JetEngine subsystems, status, entry headers, contracts, ADRs, and planned extension points.

## 1. Core, Math & Diagnostics
- **Status**: `[Implemented]` — Layer `L1` (`Core`)
- **Public Entry**: `Engine/Source/Runtime/Core/Public/Math.h`, `Engine/Source/Runtime/Core/Public/RuntimeResult.h`, `Engine/Source/Runtime/Core/Public/RuntimeDiagnostic.h`, `Engine/Source/Runtime/Core/Public/BuildConfig.h`
- **Governing Docs**: [errors-and-numerics.md](Contracts/errors-and-numerics.md), [ADR-0018](Decisions/0018-reject-invalid-runtime-time-and-view-values.md), [ADR-0023](Decisions/0023-bound-diagnostic-retention-and-export.md), [ADR-0030](Decisions/0030-engine-owned-core-math-and-right-handed-convention.md)
- **Capabilities**: Pure C++ STL-only `JetEngine::Math` (Right-Handed, column-major, OpenGL NDC `z in [-1, 1]`, 64-byte `Mat4`), typed `RuntimeResult`, bounded ring diagnostics.
- **Extension Points**: SIMD fast paths behind `Math.h` value API; deterministic PRNG/hashing helpers if needed by two consumers.

## 2. Platform, Windowing, Native Input & Packaged I/O
- **Status**: `[Implemented]` — Layers `L1` (`Application`, `Platform`) + `L4` (`Launcher`)
- **Public Entry**: `Engine/Source/Runtime/Platform/Public/IPlatformApplication.h`, `Engine/Source/Runtime/Platform/Public/IPlatformWindow.h`, `Engine/Source/Runtime/Platform/Public/PlatformPackagedBytes.h`, `Engine/Source/Runtime/Application/Public/InputSnapshot.h`, `Engine/Source/Runtime/Application/Public/FrameTime.h`
- **Governing Docs**: [input.md](Contracts/input.md), [ADR-0014](Decisions/0014-normalize-input-events-for-pc-and-android.md), [ADR-0019](Decisions/0019-use-private-native-input-adapters.md), [ADR-0020](Decisions/0020-acquire-native-physical-keyboard-input.md), [ADR-0029](Decisions/0029-platform-runtime-module-and-composition-launcher.md)
- **Capabilities**: Win32 window/RawInput/Win32 file I/O (`Platform/Private/Windows`), Android NDK `android_main`/`NativeActivity`/`AInputEvent`/`AAssetManager` (`Platform/Private/Android`), normalized per-frame `InputSnapshot`, `Launcher` Composition Root bridging `PlatformPackagedBytes` to `IAssetByteSource`.
- **Extension Points**: Gamepad/controller input events (L1 `Application` + `Platform/Private`), high-DPI / display-mode queries, multi-touch gesture normalization.

## 3. Object Runtime & Ownership
- **Status**: `[Implemented]` — Layer `L2` (`ObjectRuntime`)
- **Public Entry**: `Engine/Source/Runtime/ObjectRuntime/Public/Object.h`, `Engine/Source/Runtime/ObjectRuntime/Public/ObjectId.h`, `Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h`, `Engine/Source/Runtime/ObjectRuntime/Public/ClassRegistry.h`
- **Governing Docs**: [object-runtime.md](Contracts/object-runtime.md), [ADR-0011](Decisions/0011-object-runtime-and-owned-object-model.md), [ADR-0012](Decisions/0012-restrict-object-mutation-authority.md), [ADR-0013](Decisions/0013-scope-object-identities-to-registry-domains.md)
- **Capabilities**: Explicit domain-scoped `ObjectId` handles, checked `ObjectTable` ownership, explicit `ClassInfo`/`ClassRegistry`, sequencer-restricted mutation authority (no GC/RC/reflection).
- **Extension Points**: World:Object stage 3 remains gated on a real consumer ADR.

## 4. Assets, Cooking & Material Pipeline
- **Status**: `[Implemented]` — Layer `L3` (`Asset`) + Host Tools (`HostAssetFormat`, `AssetCooker`, `matc`)
- **Public Entry**: `Engine/Source/Runtime/Asset/Public/AssetId.h`, `Engine/Source/Runtime/Asset/Public/AssetSessionService.h`, `Engine/Source/Runtime/Asset/Public/CookedPayload.h`, `Engine/Source/Runtime/Asset/Public/MeshSections.h`, `Engine/Source/Runtime/Asset/Public/ProjectContent.h`, `Engine/Source/Programs/HostAssetFormat/Public/JetMeshCodec.h`, `Engine/Source/Programs/HostAssetFormat/Public/JetTexCodec.h`, `Engine/Source/Programs/HostAssetFormat/Public/JetMaterialFormat.h`
- **Governing Docs**: [assets-and-resources.md](Contracts/assets-and-resources.md), [cooked-content.md](Contracts/cooked-content.md), [ADR-0016](Decisions/0016-versioned-cooked-assets-and-async-residency.md), [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md), [ADR-0032](Decisions/0032-filament-material-pipeline-and-derived-build-cache.md), [ADR-0033](Decisions/0033-self-contained-assets-and-gltf-pipeline.md)
- **Capabilities**: Self-contained authored assets (zero `.meta`: binary `.jetmesh` `JETMESH1` 48B vertices + slots/sections, `.jettex` `JETTEX01`, TOML `.jetmat` PBR schema) via pure-C++ `HostAssetFormat`; glTF 2.0 (`.glb`/`.gltf`) & image (`.png`/`.jpg`) `import`/`reimport`/`cook-content` in `AssetCooker` (`cgltf`, `stb_image`, `mikktspace`); dynamic `16,384`-asset project catalog; versioned `JETCOOK3` cooked payloads with sRGB-aware mipmaps, async bounded CPU residency, offline Filament `.mat -> .filamat` compilation via `matc`, and prebuilt Filament `DerivedData` cache.
- **Extension Points**: PBR cooked mesh/material upgrade (`48B` vertices & PBR `.filamat` in M8), KTX2/BC7/ASTC texture cooking (M12), hot-reload watcher for host dev loops.

## 5. Rendering, Scene Sync & Filament Backend
- **Status**: `[Implemented]` — Layer `L3` (`RenderBackend`, `FilamentBackend`, `RenderCore`, `Renderer`)
- **Public Entry**: `Engine/Source/Runtime/RenderBackend/Public/IRenderBackend.h`, `Engine/Source/Runtime/RenderBackend/Public/IRenderDevice.h`, `Engine/Source/Runtime/RenderBackend/Public/IRenderResourceService.h`, `Engine/Source/Runtime/RenderBackend/Public/ISceneSubmitter.h`, `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h`, `Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h`, `Engine/Source/Runtime/RenderCore/Public/RenderScene.h`, `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h`
- **Governing Docs**: [rendering.md](Contracts/rendering.md), [ADR-0009](Decisions/0009-render-scene-boundary.md), [ADR-0015](Decisions/0015-gpu-resource-retirement-and-binding-contracts.md), [ADR-0022](Decisions/0022-publish-bounded-frame-packets-with-leases.md), [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md)
- **Capabilities**: ISP `RenderBackend` (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`), Vulkan-only + headless `NOOP` `FilamentBackend`, async `BufferDescriptor` uploads, `filament::Fence` GPU retirement, bounded leased `RenderScene` packets, `readPixels` automation capture.
- **Extension Points**: PBR material parameter blocks (albedo/metallic/roughness/normal), directional/point/spot lights & shadow maps (via `RenderScene` light list -> `FilamentSceneSync`), IBL/skybox indirect lighting, tonemapping/bloom/anti-aliasing post-processing settings.

## 6. World, Entities & Extraction
- **Status**: `[Implemented]` — Layer `L5` (`World`)
- **Public Entry**: `Engine/Source/Runtime/World/Public/World.h`, `Engine/Source/Runtime/World/Public/IWorldStorage.h`, `Engine/Source/Runtime/World/Public/DrawableStorage.h`, `Engine/Source/Runtime/World/Public/EntityId.h`, `Engine/Source/Runtime/World/Public/EntityTransform.h`, `Engine/Source/Runtime/World/Public/LevelId.h`
- **Governing Docs**: [rendering.md](Contracts/rendering.md), [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md), [ADR-0008](Decisions/0008-handle-based-entity-core.md), [ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md), [ADR-0035](Decisions/0035-horizontal-component-domains-and-world-storages.md)
- **Capabilities**: 12-byte generational `EntityId` slots, parent-child transform hierarchy (`SetParent` + checked `KeepWorld`), technical `LevelId` population groups, fixed-slot O(1) `IWorldStorage` channels (`DrawableStorage` at slot 0) with reverse-slot teardown and extraction to `RenderSceneBuilder`.
- **Extension Points**: Spatial bounding volumes / frustum culling index, additional `IWorldStorage` channels (`LightStorage`, `SkyLightStorage`, `PhysicsBodyStorage`, `AudioEmitterStorage`), visibility layers.

## 7. Engine Runtime & Session Lifecycle
- **Status**: `[Implemented]` — Layer `L4` (`EngineRuntime`)
- **Public Entry**: `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h`, `Engine/Source/Runtime/EngineRuntime/Public/FramePhase.h`, `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h`, `Engine/Source/Runtime/EngineRuntime/Public/RuntimeLifecycleTypes.h`
- **Governing Docs**: [ARCHITECTURE.md](ARCHITECTURE.md), [ADR-0021](Decisions/0021-schedule-private-work-with-owner-thread-apply.md), [ADR-0023](Decisions/0023-bound-diagnostic-retention-and-export.md)
- **Capabilities**: 9-phase frame loop, one `WorldContext`, bounded private worker pool with owner-thread apply, deterministic startup-failure unwind, surface reload resilience, JSON lifecycle telemetry.
- **Extension Points**: Fixed-timestep accumulator sub-stepping (when `PhysicsCore` activates), frame-profiler spans / Tracy hooks.

## 8. Gameplay, Components, Models & Level Streaming
- **Status**: `[Implemented]` — Layer `L6` (`GameFramework`, `SceneFramework`) + `WorldLevelTool`
- **Public Entry**: `Framework/Source/GameFramework/Public/PlayGame.h`, `Framework/Source/GameFramework/Public/PlayLevelManager.h`, `Framework/Source/GameFramework/Public/PlayObject.h`, `Framework/Source/GameFramework/Public/PlayComponent.h`, `Framework/Source/GameFramework/Public/StaticMeshComponent.h`, `Framework/Source/GameFramework/Public/CameraComponent.h`, `Framework/Source/GameFramework/Public/PreparedModel.h`, `Framework/Source/SceneFramework/Public/LevelDocument.h`, `Framework/Source/SceneFramework/Public/ModelDocument.h`
- **Governing Docs**: [gameplay-lifecycle.md](Contracts/gameplay-lifecycle.md), [level-management.md](Contracts/level-management.md), [components.md](Contracts/components.md), [ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md), [ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md), [ADR-0026](Decisions/0026-level-centric-management.md), [ADR-0027](Decisions/0027-extensible-playobject-components.md), [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md)
- **Capabilities**: Checked `PlayObject`/`PlayComponent` borrows, `@root` + `SceneComponent` + `StaticMeshComponent` (whole-mesh & sectioned `JETMESH2` slot overrides) + `CameraComponent`, single-owner `.jetmodel` (`CreateModel`), direct `.jetlevel` (v2/v3/v4) streaming/preloading via `PlayLevelManager`, host authoring & validation via `WorldLevelTool`.
- **Component Domains**: Fixed-slot `IComponentDomain` registry in `PlayWorldState` (`kStaticMeshDomainSlot=0`, `kCameraDomainSlot=1`); `StaticMeshDomain` owns visual/material-slot selection + tuple accounting (migrated from `PlayVisuals.cpp`), `CameraDomain` owns camera/viewpoint state; internal cross-class access consolidated through `PlayInternalAccess` (ADR-0035).
- **Extension Points**: Light components (`DirectionalLightComponent`, `PointLightComponent`), prefab/archetype serialization extensions, spatial streaming volumes, new component domains via `IComponentDomain` + fixed slot registration.

## 9. Planned Unscheduled Subsystems
- **Status**: `[Planned]` — Reserved boundaries awaiting ADR before implementation
- **PhysicsCore** (`L3`, `Engine/Source/Runtime/PhysicsCore/`): rigid-body simulation & queries; L3 technical service behind handle/value contracts; never depends on `World` or `GameFramework`.
- **AudioCore** (`L3`, `Engine/Source/Runtime/AudioCore/`): mixer, voices, and cooked audio assets; L3 service with explicit fence/stream lifetimes.
- **Animation** (`L3`/`L6`): skeleton/clip cooked assets (`Asset`), pose evaluation (L3 service), and skeletal mesh adapter (`GameFramework`).
- **CharacterFramework & ScriptingFramework** (`L6`, `Framework/Source/`): reusable character locomotion/controllers and sandboxed gameplay scripting consuming L6 public contracts.
