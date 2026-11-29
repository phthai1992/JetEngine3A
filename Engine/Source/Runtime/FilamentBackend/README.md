# FilamentBackend

Scope: implemented module contract. Owner: FilamentBackend. Reviewed: 2026-11-29.

Status: implemented (active L3 Vulkan-only and NOOP render backend).

- **Current implemented behavior**: `FilamentBackend` is the active compiled L3 graphics backend registered in [JetEngineModules.psd1](../../../../Scripts/Build/JetEngineModules.psd1) alongside `FilamentBackendTests` (`Backend::NOOP`), wired into `LauncherApp.cpp` (`Backend::VULKAN`). Legacy `ForgeBackend` and The Forge have been completely removed.
- **Governing authority**: [Constitution 5.0.0](../../../../.specify/memory/constitution.md), [ADR-0031](../../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), and [ADR-0032](../../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md).

`FilamentBackend` sits at **Layer 3** (`Allowed dependencies: Core, RenderBackend`) and replaces `ForgeBackend`. It provides the private **Vulkan-only** (`Backend::VULKAN`) runtime translation of [RenderBackend](../../../../Engine/Source/Runtime/RenderBackend/README.md) on Windows and Android plus `Backend::NOOP` for headless `FilamentBackendTests`. `Launcher` (`LauncherApp.cpp` in M6.1) instantiates the backend and injects it into `EngineRuntime`.

Detailed behavior: [rendering contract](../../../../Docs/Architecture/Contracts/rendering.md) and [resource budgets](../../../../Docs/Validation/resource-budgets.md).

## Module ownership

`FilamentBackend` owns private translation to the pinned Google Filament foundation (`filament.psd1`, prebuilt and cached into disposable `DerivedData/Foundation/Filament/<CacheKey>/` by `BuildFilamentFoundation.ps1`):

- `Private/FilamentMathBridge.h`: zero-overhead `std::memcpy` between `JetEngine::Math::Mat4` (64-byte `alignas(16)` column-major) and `filament::math::mat4f` guarded by compile-time `static_assert`.
- `Private/FilamentDevice.h` / `.cpp`: owns `filament::Engine::create(VULKAN | NOOP)`, `Renderer`, `Scene`, `View`, `Camera`, `SwapChain` creation/destruction across `LoadRenderSurface`/`UnloadRenderSurface`, and `engine->flushAndWait()` drain barriers.
- `Private/FilamentResourceManager.h` / `.cpp`: manages generation- and epoch-checked slots for meshes, textures, `.filamat` `MaterialTemplate`s, and `MaterialInstance`s; copies upload inputs into `BufferDescriptor` async upload callbacks tracked by `UploadTicket`; retires destroyed native resources strictly behind `filament::Fence` completion; and maintains the explicit budget ledger (`residentBytes`, `uploadingBytes`, `retiringBytes`) for `QueryResourceStats`.
- `Private/FilamentSceneSync.h` / `.cpp`: implements **Retained-Sync** mapping `RenderItem::objectId -> utils::Entity`, reusing entities across frames, updating `TransformManager::setTransform` only on matrix changes, and building `RenderableManager::Builder(sectionCount)` with AABB bounds from `MeshUploadDesc`.
- `Private/FilamentDiagnostics.h` / `.cpp`: implements `readPixels` + `filament::Fence` automation screenshots (`RequestScreenshot`), resource statistics, and backend lifetime/upload probes.

## Module contract

The sole public entry point is [FilamentRenderBackend.h](Public/FilamentRenderBackend.h):

- `CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false)` returning `std::unique_ptr<RenderBackend::IRenderBackend>`.

All `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>` includes and prebuilt `DerivedData/Foundation/Filament/<CacheKey>/` links are strictly confined inside `Engine/Source/Runtime/FilamentBackend/Private/**`. No Filament, Vulkan, Win32, or Android NDK type may appear in `Public/FilamentRenderBackend.h` or cross into `RenderBackend`, `RenderCore`, `Renderer`, `EngineRuntime`, `Framework`, or `Projects`.

## Module errors

- Native failures never imply upload or fence completion; failed or skipped acquisitions return typed `RuntimeResult` outcomes without inventing submission serials.
- Internal `BufferDescriptor` release callbacks touch only their backend-owned staging buffer and atomic completion flag, never `GpuContentStore`, `World`, or non-atomic tables.
- Device loss transitions `DeviceHealth::Lost`, propagates typed failures, and performs API-safe teardown without hanging indefinitely on lost fences.

## Module compatibility

Pinned upstream revisions in `filament.psd1` and disposable prebuilt caches under `DerivedData/Foundation/Filament/<CacheKey>/` keep generated native libraries outside source control per Constitution VII. `FilamentBackend` delivers 100% **Parity-first (OCP-ready)** support (`UnlitColor.mat` model-space vertex-normal parity, `UnlitTextured.mat`, `JETMESH2` sectioned meshes, per-slot overrides, `.jetmodel`, resource budgets, and `readPixels` screenshots) and maintains strict LSP parity with `NullRenderBackend.h` and `ResidencyTestBackend.h`.

Authority: [ADR-0031](../../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), [ADR-0032](../../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md), [runtime layers](../../../../Docs/Architecture/09-runtime-layers.md), [module map](../../../../Docs/Architecture/02-module-map.md), and [dependency rules](../../../../Docs/Architecture/03-dependency-rules.md).
