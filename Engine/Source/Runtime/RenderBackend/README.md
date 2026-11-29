# RenderBackend

Scope: implemented module contract. Owner: RenderBackend. Reviewed: 2026-11-29.

Status: implemented (active L3 scene/resource render contract).

- **Current implemented behavior**: `RenderBackend` is the active L3 render contract registered in [JetEngineModules.psd1](../../../../Scripts/Build/JetEngineModules.psd1), consumed by `RenderCore`, `Renderer`, `EngineRuntime`, `FilamentBackend`, `Launcher`, and `TestSupport` (`NullRenderBackend.h`, `ResidencyTestBackend.h`). Legacy `GraphicsRHI` and `ForgeBackend` have been completely removed.
- **Governing authority**: [Constitution 5.0.0](../../../../.specify/memory/constitution.md), [ADR-0031](../../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), and [ADR-0032](../../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md).

`RenderBackend` sits at **Layer 3** (`Allowed dependencies: Core`) and replaces `GraphicsRHI`. It defines engine-owned scene- and resource-level ISP contracts, pure C++/`Core` descriptors, generation- and epoch-checked resource handles, async upload tickets, fence-backed retirement semantics, and diagnostic/capture interfaces. It never depends on `FilamentBackend`, Filament, Vulkan, Win32, Android NDK, `Asset`, `World`, `Framework`, or `Projects`.

Detailed behavior: [rendering contract](../../../../Docs/Architecture/Contracts/rendering.md) and [resource budgets](../../../../Docs/Validation/resource-budgets.md).

## Module ownership

`RenderBackend` owns the engine-facing graphics and scene-submission vocabulary across four narrow ISP interfaces and one composite facade:

1. `Public/IRenderDevice.h` (`IRenderDevice`): device initialization/wait/shutdown, `DeviceEpoch()`, `Health()`, opaque `AttachNativeSurface(std::uintptr_t)` / `DetachNativeSurface()`, and `LoadRenderSurface` / `UnloadRenderSurface`.
2. `Public/IRenderResourceService.h` (`IRenderResourceService`): `CreateMeshAsync` / `DestroyMesh`, `CreateTexture2DAsync` / `DestroyTexture2D`, `CreateMaterialTemplate` (from `.filamat` bytes) / `DestroyMaterialTemplate`, `CreateMaterialInstance` / `DestroyMaterialInstance`, `PollUpload` / `CancelUpload` / `ReleaseUpload`, and `CompletedSubmissionSerial()`.
3. `Public/ISceneSubmitter.h` (`ISceneSubmitter`): per-frame high-level `SubmitScene` accepting `RenderFrameView` and a caller-reused span of `RenderDrawItem` records, replacing `AcquireFrame`, `FrameContext`, `ICommandList`, and 128-instance UBO batching.
4. `Public/IRenderDiagnostics.h` (`IRenderDiagnostics`): `QueryResourceStats`, automation screenshot capture (`RequestScreenshot`), and lifetime/upload diagnostic probes.
5. `Public/IRenderBackend.h` (`IRenderBackend`): composite facade exposing `Device()`, `Resources()`, `Submitter()`, and `Diagnostics()` so `GpuContentStore`, `SceneRenderer`, `EngineRuntime`, and `Launcher` bind strictly to the narrow interface slice they consume.

## Module contract

Value and handle types live in [RenderBackendTypes.h](Public/RenderBackendTypes.h) and the composite facade in [IRenderBackend.h](Public/IRenderBackend.h) (pure C++ / `Core`-only types):

- Handles (`RenderHandle<Tag>`): `MeshHandle`, `TextureHandle`, `MaterialTemplateHandle`, `MaterialInstanceHandle`.
- Surface and geometry types: `RenderSurfaceDesc`, `MeshSectionRange`, `MeshUploadDesc` (carrying explicit AABB `boundsMin`/`boundsMax`).
- Material and texture types: `Texture2DDesc`, `SamplerDesc`, and OCP-ready `MaterialParamValue` (`UnlitColor.mat` and `UnlitTextured.mat` for parity; extensible to future PBR/lighting parameters without breaking contracts).
- Submission, upload, and health types: `RenderDrawItem`, `RenderFrameView`, `UploadTicket`, `RenderResourceStats`, and `DeviceHealth`.

## Module errors

- Unsupported capabilities return `Unsupported`.
- `CapacityExceeded` admits no partial resource or selection; CPU handle invalidation is immediate while native GPU destruction waits for real submission fence completion.
- Minimized or zero-extent surfaces skip submission cleanly without fabricating completion serials; device loss transitions `Health()` to `DeviceHealth::Lost` and surfaces typed failures without waiting indefinitely on lost fences.

## Module compatibility

Zero Filament, Vulkan, Win32, Android NDK, or The Forge headers or types may appear in `Engine/Source/Runtime/RenderBackend/Public/**`. [FilamentBackend](../../../../Engine/Source/Runtime/FilamentBackend/README.md) (`Backend::VULKAN` and `Backend::NOOP`) and `TestSupport` doubles (`NullRenderBackend.h` and `ResidencyTestBackend.h`) must maintain strict LSP parity across epoch, handle generation, upload ticket, and retirement invariants. Scope is strictly **Parity-first (OCP-ready)** until M6 parity and Forge removal gates pass.

Authority: [ADR-0031](../../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), [runtime layers](../../../../Docs/Architecture/09-runtime-layers.md), [module map](../../../../Docs/Architecture/02-module-map.md), and [dependency rules](../../../../Docs/Architecture/03-dependency-rules.md).
