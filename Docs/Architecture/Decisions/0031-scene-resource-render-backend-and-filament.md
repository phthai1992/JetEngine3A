# 0031: Replace GraphicsRHI and ForgeBackend with scene/resource RenderBackend (ISP) and Vulkan-only FilamentBackend

- Status: Accepted
- Accepted: 2026-11-20 by the repository owner / task requester for all listed affected scopes
- Date: 2026-11-20
- Decision owners: Repository owner; RenderBackend, FilamentBackend, RenderCore, Renderer, EngineRuntime, Launcher composition, TestSupport, Windows/Android build, validation and architecture owners
- Scope: Scene/resource-level RenderBackend ISP contract (replacing GraphicsRHI), private Vulkan-only and NOOP FilamentBackend (replacing ForgeBackend), Retained-Sync scene submission, async BufferDescriptor uploads, fence-backed deferred GPU retirement, resource budget ledger, IRenderDiagnostics captures, RenderCore/Renderer refactoring, and TestSupport LSP doubles
- Partially supersedes: ADR-0002, ADR-0009, ADR-0015 — see exact scopes below
- Superseded by: none
- Acceptance prerequisite: Satisfied on 2026-11-20 by the accepted [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md), authoritative in [Constitution 5.0.0](../../../.specify/memory/constitution.md). Implementation and Windows/Android Vulkan device evidence remain separate gates.

## Approval and authority

The repository owner / task requester recorded explicit full-scope acceptance on `2026-11-20` for all listed affected owner scopes alongside Constitution `5.0.0` and companion ADRs `0029`–`0032`:

> Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.

Acceptance authorizes the target contracts below; current source still implements predecessor `GraphicsRHI` and `ForgeBackend` behavior until Milestones M5–M6 land, and Windows/Android Vulkan build, native suite, and device evidence remain separate gates.

| Affected owner scope | Approver | Approval state | Evidence |
| --- | --- | --- | --- |
| `RenderBackend` L3 contract (replaces `GraphicsRHI`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `FilamentBackend` L3 private Vulkan/NOOP adapter (replaces `ForgeBackend`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `RenderCore` (`GpuContentStore`, `RenderScene`, `ContentPin`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Renderer` (`SceneRenderer` retained submission) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `EngineRuntime` and `Launcher` composition root wiring | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `TestSupport` (`NullRenderBackend`, `ResidencyTestBackend`, `FilamentBackendTests`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Windows / Android build, validation, and architecture governance | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |

### Exact accepted partial supersessions

- [ADR-0002](0002-isolate-the-forge-behind-a-backend.md): replaces The Forge (`Engine/Foundation/TheForge`), `GraphicsRHI`, and `ForgeBackend` with `RenderBackend` (L3) and `FilamentBackend` (L3, Vulkan-only on Windows and Android plus `Backend::NOOP` for headless tests), retaining strict private-only backend containment (all Filament and Vulkan headers strictly confined to `Engine/Source/Runtime/FilamentBackend/Private/**`) and engine-owned public handles, descriptors, and errors. Complements companion Phase-1A decisions `ADR-0029` (replacing `FoundationHost` with `Platform` and `Launcher` Composition Root) and `ADR-0030` (withdrawing the `FoundationMath` Core gateway exception).
- [ADR-0009](0009-render-scene-boundary.md): preserves `World` -> `RenderCore` extraction (`World::ExtractRenderScene`), the `RenderScene` immutable same-frame value snapshot, `ViewpointDesc`, `SceneRenderer` lifecycle shape (`Initialize`/`LoadSurface`/`UnloadSurface`/`Render`/`Shutdown`), no camera record in `World`/`RenderCore`/`Renderer`, and zero gameplay traversal; supersedes the low-level `GraphicsRHI` RHI boundary, the D3D12/The Forge negative-height `cmdSetViewport` Y-flip note (normalized inside `FilamentBackend` and Filament's Vulkan backend under Right-Handed projection per `ADR-0030`), and low-level `ICommandList` command recording (replaced by `ISceneSubmitter::SubmitScene`).
- [ADR-0015](0015-gpu-resource-retirement-and-binding-contracts.md): preserves device-epoch checking, generation-checked handles, upload tickets, deferred GPU retirement behind real fence completion, and `QueryResourceStats` budget visibility; supersedes low-level RHI `AcquireFrame`/`FrameContext`/`ICommandList`/binding-layout/binding-set/graphics-pipeline creation and 128-item `ContentBatch`/`SceneConstants` UBO batching, replacing them with scene/resource-level `RenderBackend` ISP interfaces, Filament `BufferDescriptor` async upload callbacks with upload tickets, `filament::Fence` deferred retirement, and `MaterialTemplate`/`MaterialInstance`.

### Explicitly preserved decisions

- [ADR-0022](0022-publish-bounded-frame-packets-with-leases.md): preserves three-slot leased frame packets (`8 MiB`/packet, `24 MiB` total CPU packet pool), `CapacityExceeded`/backpressure semantics, and decoupling of CPU packet lease release from GPU fence retirement.
- [ADR-0028](0028-mesh-sections-and-model-composition.md): preserves `GpuContentStore`, `GpuContentStorePool`, `ContentPin`, `RenderSelectionId`, `JETMESH2`/`JETCOOK3` complete selections, per-slot material overrides, `.jetmodel` prepared graphs, and the `4 MiB` `PlanPool` and `32`-section/slot ceilings; only the underlying resource upload/binding sink changes from `GraphicsRHI` to `RenderBackend::IRenderResourceService` (with mesh AABB bounds computed and supplied on `MeshUploadDesc`).

No unnamed predecessor clause changes. Accepted predecessor bodies remain historical and unchanged.

## Context

JetEngine currently isolates The Forge (`Engine/Foundation/TheForge`) behind `GraphicsRHI` and `ForgeBackend` (`Engine/Source/Runtime/GraphicsRHI/`, `Engine/Source/Runtime/ForgeBackend/`). As documented in [GpuContentStore.h](../../../Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h), [RenderScene.h](../../../Engine/Source/Runtime/RenderCore/Public/RenderScene.h), and [SceneRenderer.h](../../../Engine/Source/Runtime/Renderer/Public/SceneRenderer.h), that predecessor RHI models low-level command-buffer submission:

- `IGraphicsDevice` combines device/surface lifecycle, buffer/texture/sampler/binding-layout/binding-set/pipeline creation, async uploads, resource statistics, and swapchain `AcquireFrame`/`SubmitFrame`/`DiscardFrame` in one monolithic interface.
- `SceneRenderer` builds per-section `PipelineHandle` and `BindingSetHandle` objects, batches drawables into 128-instance `SceneConstants` uniform buffers (`ContentBatch`), and records explicit `ICommandList` calls (`BindVertexBuffer`, `BindIndexBuffer`, `BindGraphicsPipeline`, `BindBindingSet`, `DrawIndexed`).
- `ForgeBackend` couples automation screenshots (`RequestForgeScreenshot`), lifetime/upload probes (`ValidateForgeResourceLifetime`, `ValidateForgeUploads`), and window binding (`BindForgeApplicationWindow`, `ClearForgeApplicationWindow`) to free functions in `ForgeGraphicsDevice.h` and The Forge's D3D12/Vulkan shims.

As planned in the [Filament migration plan](../../Plans/filament-migration-plan.md), JetEngine is migrating from The Forge to **Google Filament** (**Vulkan-only** on Windows and Android, plus `Backend::NOOP` for headless tests). Filament is a scene-, renderable-, and material-driven renderer (`filament::Engine`, `SwapChain`, `Renderer`, `Scene`, `View`, `Camera`, `VertexBuffer`, `IndexBuffer`, `Texture`, `Material`, `MaterialInstance`, `RenderableManager`, `TransformManager`, `Fence`) that owns its internal frame graph, descriptor sets, and Vulkan command recording. Attempting to emulate low-level `ICommandList`, `BindingSetHandle`, `GraphicsPipelineDesc`, and 128-instance UBO batching on top of Filament would create high architectural impedance, lose Retained-Sync efficiency, and require brittle shims. Conversely, exposing Filament or Vulkan types in `RenderCore`, `Renderer`, `EngineRuntime`, `Framework`, or `Projects` would violate Constitution II and V and prevent headless testing.

## Decision drivers

- **DIP and strict private containment (Constitution II & V)**: Keep all `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>` includes and types strictly confined inside `Engine/Source/Runtime/FilamentBackend/Private/**`. Public contracts across `RenderBackend`, `RenderCore`, `Renderer`, `EngineRuntime`, `Framework`, and `Projects` expose zero Filament, Vulkan, Win32, or Android NDK types.
- **Interface Segregation Principle (ISP)**: Split the monolithic `IGraphicsDevice` into four focused interfaces (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`) plus one composite `IRenderBackend` facade so `GpuContentStore`, `SceneRenderer`, and diagnostic hosts depend only on the slices they use.
- **Retained-Sync and zero steady-state frame allocations**: Preserve `RenderItem::objectId -> utils::Entity` across frames so `TransformManager::setTransform` runs only on transform changes, reuse a single `std::vector<RenderDrawItem>` buffer in `SceneRenderer`, and remove the 128-instance `SceneConstants` UBO splitting overhead.
- **Fence-safe GPU lifetime and budget accounting**: Retain generation-checked handles, device epochs, non-wrapping upload tickets (`BufferDescriptor` async release callbacks), deferred resource destruction behind `filament::Fence`, and explicit `QueryResourceStats` tracking within [resource budgets](../../Validation/resource-budgets.md).
- **Parity-first (OCP-ready) sequencing**: Achieve 100% functional and visual parity for existing unlit color/textured materials, `JETMESH2` sectioned meshes, per-slot overrides, `.jetmodel` compositions, `Sandbox` and `ContentValidation` (`Legacy`, `PlayObjects`, `LevelStreaming`), memory budgets, and automation screenshots—and completely remove The Forge—before adding PBR, lights, IBL, shadows, or glTF via `MaterialTemplate` + `MaterialParamValue`.
- **LSP and headless testability**: Ensure `FilamentBackend` (`Backend::VULKAN` and `Backend::NOOP`) and `TestSupport` doubles (`NullRenderBackend`, `ResidencyTestBackend`) obey identical handle, epoch, ticket, surface, and retirement invariants.

## Considered options

1. **Wrap Filament inside the existing `GraphicsRHI` (`IGraphicsDevice`, `ICommandList`, `BindingSetHandle`) contract.** Rejected: `ICommandList`, `CreateGraphicsPipeline`, `CreateBindingSet`, and 128-instance `SceneConstants` UBOs mismatch Filament's scene/renderable/material-instance model, forcing leaky state emulation and negating Retained-Sync.
2. **Expose `filament::Engine*`, `utils::Entity`, and `filament::MaterialInstance*` directly to `RenderCore` and `Renderer`.** Rejected: violates Constitution II and V, spreads Filament ABI/header dependencies across L3–L7 and build targets, and prevents pure-C++ `NullRenderBackend` headless testing.
3. **Introduce a full custom render graph, lighting, PBR, and glTF system during the backend swap.** Rejected: violates parity-first risk isolation and delays removal of The Forge behind speculative post-parity features.
4. **Replace `GraphicsRHI` and `ForgeBackend` with scene/resource-level `RenderBackend` (4 ISP interfaces + 1 facade) and Vulkan-only/`NOOP` `FilamentBackend` using Retained-Sync and OCP-ready materials.** **Chosen**.

## Decision

Choose **Option 4**. Establish `RenderBackend` and `FilamentBackend` as Layer 3 modules, refactor `RenderCore`, `Renderer`, `EngineRuntime`, `Launcher`, and `TestSupport` onto the scene/resource ISP contracts, and retire `GraphicsRHI`, `ForgeBackend`, and `Engine/Foundation/TheForge` in M6.

### D1 — Module topology, layers, and dependency direction

The target module placement and dependency edges governed by [runtime layers](../09-runtime-layers.md), [module map](../02-module-map.md), and [dependency rules](../03-dependency-rules.md) are:

| Module | Layer | Target dependencies | Render/Backend role |
| --- | --- | --- | --- |
| `Core` | L1 | None (pure C++17/20 STL-only, 0 external deps) | Owns `JetEngine::Math` (64-byte `alignas(16)` column-major `Mat4`), `RuntimeResult`, `DiagnosticText` |
| `Application` | L1 (header-only) | `Core` | Window/input/timing/reload value contracts |
| `Platform` | L1 | `Core`, `Application` | OS/NDK window (`IPlatformWindow` returning `std::uintptr_t NativeWindowHandle()`), loop, input, packaged read-only bytes (`PlatformPackagedBytes.h`); all OS/NDK includes in `Platform/Private/**` |
| `ObjectRuntime` | L2 | `Core` | Typed explicit object registry (unchanged) |
| `Asset` | L3 | `Core` | Cooked payload validation, `.filamat` package descriptors (`CookedMaterialPackageDesc`), `IAssetByteSource`, `AssetSessionService` (`CookedPayload`, `JETCOOK3`/`JETMESH2` preserved) |
| `RenderBackend` | L3 | `Core` | **Replaces `GraphicsRHI`**. Declares 4 narrow ISP interfaces (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`), 1 facade (`IRenderBackend`), and `RenderBackendTypes.h` |
| `FilamentBackend` | L3 | `Core`, `RenderBackend` | **Replaces `ForgeBackend`**. Exposes only `CreateFilamentRenderBackend(...)` in `FilamentBackend/Public/FilamentRenderBackend.h`; isolates all Filament/Vulkan headers and implementation in `FilamentBackend/Private/**` |
| `RenderCore` | L3 | `Core`, `Asset`, `RenderBackend` | Replaces `GraphicsRHI` edge with `RenderBackend`; keeps `RenderScene`, `GpuContentStore`, `GpuContentStorePool`, `ContentPin`, `ViewMatrices`, `JETMESH2` complete selections |
| `Renderer` | L3 | `Core`, `RenderBackend`, `RenderCore` | Replaces `GraphicsRHI` edge with `RenderBackend`; `SceneRenderer` submits reusable `std::vector<RenderDrawItem>` via `ISceneSubmitter::SubmitScene` |
| `EngineRuntime` | L4 | `Core`, `Application`, `ObjectRuntime`, `World`, `RenderBackend`, `RenderCore`, `Renderer`, `Asset` | Replaces `GraphicsRHI` edge with `RenderBackend` |
| `Launcher` | L4 (Composition Root Program) | `Core`, `Application`, `Platform`, `ObjectRuntime`, `World`, `RenderBackend`, `EngineRuntime`, `FilamentBackend`, `Asset`, `Sandbox`, `ContentValidation` | Removes `FoundationHost/**`, `GraphicsRHI`, `ForgeBackend`; wires `Platform` + `FilamentBackend` + `EngineRuntime` + thin `IAssetByteSource` adapter in `LauncherApp.cpp` |
| `TestSupport` (`Engine/Tests/`) | Test-only | Target test graph (`RenderBackend` contracts) | Provides `NullRenderBackend` and `ResidencyTestBackend` with LSP parity |

`RenderBackend`, `RenderCore`, `Renderer`, and `FilamentBackend` MUST NOT depend on `World`, `Framework`, `Projects`, `Launcher`, or `TestSupport`. `Sandbox` and `ContentValidation` MUST NOT depend on `RenderBackend` or `FilamentBackend` directly for ordinary gameplay or rendering.

### D2 — `RenderBackend` L3 ISP contracts (`Engine/Source/Runtime/RenderBackend/`)

`RenderBackend` replaces `GraphicsRHI` with six public headers under `Engine/Source/Runtime/RenderBackend/Public/`:

1. **`RenderBackendTypes.h`** (pure C++ / `Core`-only value and handle types):
   - **Generation- and epoch-checked handles**: `MeshHandle`, `TextureHandle`, `MaterialTemplateHandle`, `MaterialInstanceHandle` using the same non-zero `generation` and `deviceEpoch` value discipline as `GraphicsHandle<Tag>`, replacing `BufferHandle`, `PipelineHandle`, `BindingLayoutHandle`, `BindingSetHandle`, and `RenderTargetHandle`.
   - **Surface descriptor**: `RenderSurfaceDesc` (`width`, `height`, `generation`, capability/format reporting) carrying no OS window, swapchain, or Filament pointer (`HasDrawableExtent()` / `IsUsable()` semantics preserved).
   - **Mesh upload descriptors**: `MeshSectionRange` (`firstIndex`, `indexCount`, `slotIndex`) and `MeshUploadDesc` (`vertexData`, `vertexBytes`, `vertexStride` = 32 bytes for Position/Normal/UV0, `vertexCount`, `indexData`, `indexBytes`, `indexStride` 2 or 4, `indexCount`, `sections` span, `sectionCount`, plus explicit AABB `boundsMin[3]` and `boundsMax[3]` for Filament culling and `RenderableManager` setup).
   - **Texture and sampler descriptors**: `Texture2DDesc` (`width`, `height`, `mipCount`, `srgb` color-space flag, mip span `{data, byteSize, rowBytes}` matching RGBA8 baseline) and `SamplerDesc` (`minFilter`, `magFilter`, `addressU`, `addressV`).
   - **OCP-ready material parameterization**: `MaterialParamValue` — a tagged value/parameter binding descriptor (`name`/parameter key + scalar `float`, `Vec2`, `Vec3`, `Vec4`, `Mat4`, or `Texture2D{TextureHandle, SamplerDesc}`). Parity-first `UnlitColor.mat` uses zero texture parameters; `UnlitTextured.mat` binds `baseTexture` (`TextureHandle` + `SamplerDesc`); future `StandardPBR.mat` parameters add new param keys without changing `IRenderResourceService` or `RenderDrawItem`.
   - **Scene submission descriptors**: `RenderDrawItem` (`std::uint64_t objectId`, `Math::Mat4 worldTransform`, `MeshHandle mesh`, and section `MaterialInstanceHandle` slice/indices paired with `MeshSectionRange` count) and `RenderFrameView` (`Math::Mat4 view`, `Math::Mat4 projection`, `viewportWidth`, `viewportHeight`, `surfaceGeneration`, `frameNumber`, `deviceEpoch`, clear color `{0.025F, 0.045F, 0.09F, 1.0F}`).
   - **Async upload, stats, and health**: `UploadTicket` (`deviceEpoch`, non-wrapping `serial`), upload status (`Pending`/`Completed`/`Failed`/`Cancelled` + `Core::RuntimeResult`), `RenderResourceStats` (`allocatedBytes`, `residentBytes`, `uploadingBytes`, `retiringBytes`, `reservedBytes`, `peakAllocatedBytes`, `peakRetiringBytes`, `uploadBytesThisFrame`, `cpuUploadCopyBytes`, `peakCpuUploadCopyBytes`, `submittedSerial`, `completedSerial`, `resources`, `pendingUploads`), and `DeviceHealth` (`Unknown`, `Ready`, `Lost`, `Failed`).

2. **`IRenderDevice.h`** (device & presentation-surface lifecycle only):
   - `Initialize()`, `WaitIdle()`, `Shutdown() noexcept`
   - `DeviceEpoch() const noexcept`, `Health() const noexcept`
   - `AttachNativeSurface(std::uintptr_t nativeWindowHandle)`, `DetachNativeSurface() noexcept` (accepts an opaque integer handle supplied solely by `Launcher` from `Platform::IPlatformWindow::NativeWindowHandle()`; never appears in `EngineRuntime` or `SceneRenderer` public contracts)
   - `LoadRenderSurface(RenderSurfaceDesc& surface)`, `UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept`

3. **`IRenderResourceService.h`** (resource lifecycle, async uploads, and retirement watermark):
   - `CreateMeshAsync(const MeshUploadDesc& desc, MeshHandle& outMesh, UploadTicket& outTicket)` and `DestroyMesh(MeshHandle mesh) noexcept`
   - `CreateTexture2DAsync(const Texture2DDesc& desc, TextureHandle& outTexture, UploadTicket& outTicket)` and `DestroyTexture2D(TextureHandle texture) noexcept`
   - `CreateMaterialTemplate(const std::uint8_t* filamatBytes, std::size_t byteSize, MaterialTemplateHandle& outTemplate)` and `DestroyMaterialTemplate(MaterialTemplateHandle matTemplate) noexcept`
   - `CreateMaterialInstance(MaterialTemplateHandle matTemplate, const MaterialParamValue* params, std::size_t paramCount, MaterialInstanceHandle& outInstance)` and `DestroyMaterialInstance(MaterialInstanceHandle instance) noexcept`
   - `PollUpload(UploadTicket ticket, UploadStatus& outStatus)`, `CancelUpload(UploadTicket ticket)`, `ReleaseUpload(UploadTicket ticket)`
   - `CompletedSubmissionSerial() const noexcept` (non-blocking query for completed GPU fence watermark used by `GpuContentStore` retirement)

4. **`ISceneSubmitter.h`** (per-frame high-level scene submission):
   - `SubmitScene(const RenderFrameView& view, const RenderDrawItem* items, std::size_t itemCount, std::uint64_t& outSubmissionSerial)` — returns an explicit submit outcome distinguishing **Submitted** (with monotonically increasing non-wrapping `outSubmissionSerial`), **Skipped** (minimized, zero-extent, or temporarily unavailable surface), or **Failed** (`RuntimeResult` with `SurfaceUnavailable`, `Cancelled` on epoch mismatch, or `GraphicsFailure` / device lost). Replaces `AcquireFrame`, `FrameContext`, `ICommandList`, `SubmitFrame`, and `DiscardFrame`.

5. **`IRenderDiagnostics.h`** (telemetry, automation captures, and lifetime probes):
   - `QueryResourceStats(RenderResourceStats& outStats) const`
   - Automation screenshot capture (`RequestScreenshot(const char* captureName)`) implemented privately via `filament::Renderer::readPixels` + `filament::Fence` when automation is enabled (returning `Unsupported` in Release/headless configurations).
   - Backend resource-lifetime and upload-budget diagnostic probes replacing the free functions previously declared in `ForgeGraphicsDevice.h`.

6. **`IRenderBackend.h`** (composite facade):
   - Aggregates the four narrow interfaces (`Device()`, `Resources()`, `Submitter()`, `Diagnostics()`) behind one `IRenderBackend` polymorphic root owned by `Launcher` (or test fixtures) via `std::unique_ptr<IRenderBackend>` and injected by reference into `EngineRuntime` and `SceneRenderer`. `GpuContentStore` binds strictly to `IRenderResourceService` (plus `DeviceEpoch()` / `IRenderDiagnostics` stats query as needed), never depending on `ISceneSubmitter` or `AttachNativeSurface`.

### D3 — `FilamentBackend` L3 implementation (`Engine/Source/Runtime/FilamentBackend/`)

#### Public surface and strict containment
- `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h` exposes **only** `std::unique_ptr<RenderBackend::IRenderBackend> CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false);`.
- **Vulkan-only production target**: In production on both Windows and Android, `FilamentBackend` initializes `filament::Engine::create(filament::Engine::Backend::VULKAN)`. When `headlessNoop == true` (for headless `FilamentBackendTests`), it initializes `filament::Engine::create(filament::Engine::Backend::NOOP)`. No OpenGL, Metal, WebGPU, or Direct3D 12 backends are compiled or linked.
- **Strict Private containment**: Every include matching `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, or `<vulkan/...>` is strictly confined to `Engine/Source/Runtime/FilamentBackend/Private/**`. Prebuilt Filament headers and libraries from `DerivedData` (see [ADR-0032](0032-filament-material-pipeline-and-derived-build-cache.md)) are added as private compile/link dependencies on `FilamentBackend` only.

#### Private translation components (`Engine/Source/Runtime/FilamentBackend/Private/`)
- **`FilamentMathBridge.h`**: Converts `JetEngine::Math::Mat4` (column-major, 64 bytes, `alignas(16)` per `ADR-0030`) to `filament::math::mat4f` via zero-overhead `std::memcpy`, guarded by compile-time `static_assert(sizeof(JetEngine::Math::Mat4) == 64 && sizeof(JetEngine::Math::Mat4) == sizeof(filament::math::mat4f) && alignof(JetEngine::Math::Mat4) == 16 && alignof(JetEngine::Math::Mat4) >= alignof(filament::math::mat4f))` and `std::is_trivially_copyable_v<JetEngine::Math::Mat4>`. Converts `boundsMin`/`boundsMax` scalars to `filament::Box` (`set(min, max)`).
- **`FilamentDevice.h/.cpp`**: Owns `filament::Engine*`, `filament::Renderer*`, `filament::Scene*`, `filament::View*`, `filament::Camera*`, and `filament::SwapChain*`. Configures `filament::View` for parity (linear/unlit parity color pipeline with `setPostProcessingEnabled(false)` for deterministic unlit parity, depth testing enabled, viewport synced to `RenderSurfaceDesc` extent) and sets `Renderer::ClearOptions` clear color `{0.025F, 0.045F, 0.09F, 1.0F}` with `clear = true`, `discard = true`. Manages `SwapChain` creation/destruction on `LoadRenderSurface`/`UnloadRenderSurface` using the copied `std::uintptr_t` native window handle, calling `engine->flushAndWait()` before tearing down a `SwapChain` or `Engine`.
- **`FilamentResourceManager.h/.cpp`**:
  - Maintains fixed/bounded generation- and epoch-checked slots for `MeshHandle` (`filament::VertexBuffer*`, `filament::IndexBuffer*`, section ranges, `filament::Box`), `TextureHandle` (`filament::Texture*` + `filament::TextureSampler`), `MaterialTemplateHandle` (`filament::Material*`), and `MaterialInstanceHandle` (`filament::MaterialInstance*`).
  - **Async `BufferDescriptor` upload callbacks and tickets**: `CreateMeshAsync` and `CreateTexture2DAsync` copy caller-borrowed vertex, index, and RGBA8 mip bytes into backend-owned staging allocations before returning, pass `filament::backend::BufferDescriptor` (or `PixelBufferDescriptor`) with a completion callback that marks the non-wrapping `UploadTicket` completed and frees the staging allocation once Filament finishes consuming it. `CancelUpload` marks pending tickets cancelled without prematurely freeing staging buffers before Filament invokes the descriptor release callback.
  - **Deferred GPU retirement behind `filament::Fence`**: `Destroy*` immediately invalidates the caller's generation handle so no future draw may reference it, decrements internal active-use tracking, and moves the native Filament resource pointer into a retirement queue tagged with the latest submitted `filament::Fence*` / submission serial. Actual `engine->destroy(...)` calls execute only after `Fence::wait(fence, 0)` / fence polling confirms GPU completion (and remaining retired entries drain during `UnloadRenderSurface` / `Shutdown` after `engine->flushAndWait()`).
  - **Explicit budget ledger for `QueryResourceStats`**: Records per-resource GPU byte sizes and CPU staging copy bytes across uploading, resident, and retiring transitions. `retiringBytes` is tracked explicitly as a subset of `allocatedBytes` (never double-counted per [resource budgets](../../Validation/resource-budgets.md)) so PC (`256 MiB` GPU / `64 MiB` retiring / `8 MiB` per-frame upload) and Android (`128 MiB` GPU / `32 MiB` retiring / `4 MiB` per-frame upload) limits remain strictly observable and enforceable.
- **`FilamentSceneSync.h/.cpp` (Retained-Sync)**:
  - Maps `std::uint64_t objectId -> RetainedEntity` holding a persistent `utils::Entity` (created via `utils::EntityManager`), cached `Math::Mat4` world matrix, bound `MeshHandle`, bound per-section `MaterialInstanceHandle` tuple, and frame-seen mark.
  - On `SubmitScene`:
    - Reuses existing `utils::Entity` across frames for persistent `objectId` values; invokes `TransformManager::setTransform` **only** when the item's world matrix differs from the cached matrix.
    - Builds or updates `RenderableManager::Builder(sectionCount)` with `.boundingBox(aabb)`, per-section `.geometry(s, PrimitiveType::TRIANGLES, vb, ib, firstIndex, indexCount)`, and per-section `.material(s, matInstance)` whenever an entity first appears or its `MeshHandle` / section `MaterialInstanceHandle` tuple changes (supporting `JETMESH2` complete selections and per-slot overrides with zero 128-instance UBO limit).
    - Removes and destroys `utils::Entity` entries absent from the current `RenderDrawItem` list from `filament::Scene`, `RenderableManager`, `TransformManager`, and `EntityManager`.
    - Sets `filament::Camera` from `RenderFrameView::view` (affine camera world transform via `setModelMatrix`) and `RenderFrameView::projection` (Right-Handed OpenGL NDC `z in [-1, 1]` via `setCustomProjection`, delegating Reverse-Z/Vulkan clip remapping internally to Filament), executes `Renderer::beginFrame(swapChain)` -> `Renderer::render(view)` -> `Renderer::endFrame()`, and creates a `filament::Fence*` mapped to the returned `outSubmissionSerial`.
- **`FilamentDiagnostics.h/.cpp`**:
  - Implements `IRenderDiagnostics::QueryResourceStats` from the resource manager's budget ledger and completed fence watermark.
  - Implements automation screenshots (`RequestScreenshot`) using `filament::Renderer::readPixels` into a CPU RGBA buffer paired with a `filament::Fence` / callback that writes the capture file after GPU completion, removing all Forge screenshot-capturer dependencies.
  - Implements lifetime and upload validation probes (`filament::Fence` retention and per-frame upload budget tests).

### D4 — `RenderCore`, `Renderer`, `EngineRuntime`, `Launcher`, and `TestSupport`

- **`RenderCore` (`GpuContentStore` & `GpuContentStorePool`)**:
  - Migrates [GpuContentStore.h](../../../Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h) from `GraphicsRHI::IGraphicsDevice` to `RenderBackend::IRenderResourceService` (plus `DeviceEpoch()` and `IRenderDiagnostics` stats query).
  - Decodes `JETCOOK1`/`JETCOOK3` (`JETMESH2`) vertices and indices, computes deterministic vertex AABB bounds (`boundsMin`/`boundsMax`) during decode, and uploads via `IRenderResourceService::CreateMeshAsync` (carrying `MeshSectionRange` array and AABB).
  - Decodes `AssetKind::Texture` RGBA8 mips and uploads via `IRenderResourceService::CreateTexture2DAsync` (`srgb` flag + `SamplerDesc`).
  - Decodes `AssetKind::Material` referencing `.filamat` `CookedMaterialPackageDesc` (per [ADR-0032](0032-filament-material-pipeline-and-derived-build-cache.md)), loads `.filamat` bytes via `AssetSessionService` (`IAssetByteSource`), caches `MaterialTemplateHandle` per `.filamat` package, and builds `MaterialInstanceHandle` with `MaterialParamValue` bindings (e.g., `baseTexture` + `SamplerDesc` for `UnlitTextured.mat`, zero texture params for `UnlitColor.mat`).
  - Preserves 100% of `ContentPin`, `ContentPinLedger`, `ReserveSelection`/`CommitSelection`/`CancelSelection`/`ReleaseSelection`/`ReacquireSelection`/`DescribeSelection`, per-slot overrides, failure attribution (`failingSlot`, `failingSection`, `failingMaterial`), `ObserveRetention`, and the 64-entry/claim/pin limits ([ADR-0028](0028-mesh-sections-and-model-composition.md)).
- **`Renderer` (`SceneRenderer`)**:
  - Migrates [SceneRenderer.h](../../../Engine/Source/Runtime/Renderer/Public/SceneRenderer.h) from `GraphicsRHI::IGraphicsDevice&` and `FrameContext&` to `RenderBackend::IRenderBackend&`.
  - Deletes `ContentBatch`, `SceneConstants` (`Engine/Source/Runtime/Renderer/Private/SceneConstants.h`), `PipelineHandle`, `BindingSetHandle`, `BindingLayoutHandle`, and the 128-item UBO upload loop.
  - Preserves `SceneRenderer`'s lifecycle shape (`Initialize`, `LoadSurface`, `UnloadSurface`, `Render`, `Shutdown`), `PinFrame`, selection operations, `QueryContent`, `Submitted`, `TrimContent`, `CollectContent`, `ResidencyStats`, `ObserveResidencyRetention`, and the 32 KiB feedback observation budget.
  - During `Render`: validates scene item content (`IsMixedOrPartial()` rejects with `DataInvalid`; non-resident selections stay counted as `loading` without partial section rendering), fills a pre-reserved reusable `std::vector<RenderDrawItem>` (and reusable flat per-section `MaterialInstanceHandle` buffer) with zero steady-state frame allocations, and submits the entire scene in one `ISceneSubmitter::SubmitScene` call.
- **`EngineRuntime` and `Launcher`**:
  - `EngineRuntime` takes `RenderBackend::IRenderBackend&`, routes `LoadRenderSurface`/`UnloadRenderSurface` through `IRenderDevice`, and calls `SceneRenderer::Render` + `Submitted` with ADR-0022 leased packets without touching swapchain acquisition (`AcquireFrame`/`SubmitFrame`/`DiscardFrame` removed).
  - `Launcher` (`LauncherApp.cpp` in M6.1) instantiates `CreateFilamentRenderBackend(deviceEpoch, false)`, connects `Platform::IPlatformWindow::NativeWindowHandle()` to `IRenderDevice::AttachNativeSurface`/`DetachNativeSurface`, and calls `IRenderDiagnostics` for `JetEngineResources` telemetry and `capture:` screenshot hooks.
- **`TestSupport` (`Engine/Tests/`)**:
  - Replaces `NullGraphicsDevice.h` and `ResidencyTestDevice.h` with `NullRenderBackend.h` and `ResidencyTestBackend.h` implementing `IRenderBackend` (and all 4 ISP interfaces) with strict LSP parity: identical device-epoch checks, generation-checked handles, configurable surface loadability/skip/failure, controllable upload-ticket completion/lag/cancellation/failure, fence completion watermarks, and retained-sync draw-item capture for headless assertions.

### D5 — Parity-first (OCP-ready) scope boundary

Phase M5–M6 is strictly gated on **Parity-first** completion:
1. Deliver 100% parity with existing engine capabilities: `UnlitColor.mat`, `UnlitTextured.mat`, `JETMESH2` sectioned meshes, per-slot material overrides, `.jetmodel` compositions, `Sandbox` and `ContentValidation` across `Legacy`, `PlayObjects`, and `LevelStreaming` profiles, resource admission/retirement budgets, and `readPixels` automation screenshots.
2. Delete `Engine/Foundation/TheForge`, `GraphicsRHI`, `ForgeBackend`, `Launcher/Private/FoundationHost/**`, and FSL shaders in M6.1–M6.2.
3. **OCP readiness**: `MaterialTemplateHandle` + `MaterialParamValue` and `ISceneSubmitter::SubmitScene` are structured so subsequent phases can introduce `StandardPBR.mat`, directional/point lights, IBL, shadows, and glTF extensions in future ADRs without altering `RenderBackend`'s core ISP interfaces, `RenderCore` residency contracts, or `World`.

### D6 — Ownership, lifetime, thread-affinity, and failure/shutdown ordering

- **Thread affinity**: `IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`, `GpuContentStore`, `SceneRenderer`, and `filament::Engine` are owner/main-thread-only during normal execution, matching [runtime lifecycle](../04-runtime-lifecycle.md). Internal `BufferDescriptor` / `PixelBufferDescriptor` release callbacks invoked by Filament's driver thread touch **only** their self-contained staging buffer and atomic completion flag—never `GpuContentStore`, `World`, or non-atomic backend tables.
- **Ownership**: `Launcher` (or test harness) owns `std::unique_ptr<IRenderBackend>` and guarantees it outlives `EngineRuntime` and `SceneRenderer`. `GpuContentStore` owns resource handles and `UploadTicket`s; `FilamentBackend` owns Filament native objects and retirement entries.
- **Surface recreation and shutdown drain order**:
  1. Stop frame publication (`EngineRuntime`) and cancel/drain outstanding `Asset` CPU demands (`AssetSessionService`).
  2. Wait for submitted `ContentPin` GPU fence obligations (`CompletedSubmissionSerial()` / `WaitIdle()`).
  3. Destroy `GpuContentStore` / `SceneRenderer` resource handles (`CloseContent()`), moving Filament resources to backend retirement.
  4. On `UnloadRenderSurface`: flush/wait GPU work (`engine->flushAndWait()`), drain retired entries whose fences completed, destroy `filament::SwapChain`, and clear the borrowed window handle via `DetachNativeSurface()` (handling Android `APP_CMD_TERM_WINDOW` cleanly while preserving `World` and `GpuContentStore` residency).
  5. On `Shutdown`: `engine->flushAndWait()`, destroy all remaining retired Filament resources, destroy retained `utils::Entity` instances in `FilamentSceneSync`, destroy `View`, `Scene`, `Camera`, `Renderer`, and finally `filament::Engine::destroy(&engine)`.
- **Device loss / failure behavior**: On `Backend::VULKAN` device-lost or unrecoverable surface errors, `Health()` transitions to `DeviceHealth::Lost`, `SubmitScene` and `Create*Async` return typed `RuntimeResult` failures (`GraphicsFailure` / `Cancelled`) without fabricating completion serials, and teardown destroys resources safely without deadlocking on lost fences.

## Consequences

### Positive

- **Zero Forge impedance and clean Filament integration**: `FilamentBackend` uses Filament's native Retained-Sync `Entity`/`RenderableManager`/`TransformManager` and `MaterialInstance` model directly instead of fighting `ICommandList` and 128-instance UBO batches.
- **Strict ISP & DIP compliance**: `GpuContentStore` and `SceneRenderer` depend only on narrow L3 `RenderBackend` interfaces (`IRenderResourceService` / `ISceneSubmitter`), while `<filament/...>` and `<vulkan/...>` stay 100% locked inside `FilamentBackend/Private/**`.
- **No 128-item UBO batch limit**: Scenes scale beyond 128 drawables naturally without splitting constant buffers or allocating per-batch `BindingSetHandle`s.
- **LSP-consistent headless verification**: `NullRenderBackend`, `ResidencyTestBackend`, and `FilamentBackendTests` (`Backend::NOOP`) validate identical handle, epoch, ticket, and fence semantics without requiring GPU hardware.
- **OCP-ready extension path**: Adding PBR materials, lights, or IBL later requires new `.mat` assets and optional `MaterialParamValue` keys rather than breaking `RenderBackend` or `RenderCore`.

### Negative

- **Cross-module refactor across L3/L4/Tests**: Replaces `GraphicsRHI` and `ForgeBackend` across `RenderCore`, `Renderer`, `EngineRuntime`, `Launcher`, `TestSupport`, and target test doubles.
- **AABB requirement at mesh upload**: `GpuContentStore` must compute/propagate deterministic mesh AABB bounds in `MeshUploadDesc` for Filament `RenderableManager` culling.
- **Dual Vulkan + NOOP validation maintenance**: Both `Backend::NOOP` (`FilamentBackendTests`) and real `Backend::VULKAN` (Windows & Android) plus `NullRenderBackend`/`ResidencyTestBackend` must stay aligned to the same ISP contracts.
- **No multi-pass render graph or PBR in this milestone**: Post-parity features (`StandardPBR`, lights, shadows, IBL, render thread offload) remain intentionally deferred until parity and Forge removal pass all gates.

## Validation

- **FilamentBackend `Backend::NOOP` unit suites (`FilamentBackendTests`)**: `FilamentNoopDeviceTests.cpp`, `FilamentResourceManagerTests.cpp`, and `FilamentSceneSyncTests.cpp` exercising `CreateFilamentRenderBackend(deviceEpoch, true)`: generation/epoch rejection, `BufferDescriptor` async upload completion and cancellation safety, deferred `filament::Fence` retirement, budget ledger accuracy (`residentBytes` + `retiringBytes` subset without double-counting), Retained-Sync `objectId -> utils::Entity` reuse/transform-change/removal, and clean `Shutdown` drain.
- **Headless residency and renderer contract suites**: `RenderCoreTests`, `RendererTests`, `JetEngineRuntimeTests`, `HeadlessHostTests`, `JetEngineTests`, `GameFrameworkTests`, `SceneFrameworkTests`, and project suites using `NullRenderBackend` and `ResidencyTestBackend`, verifying LSP parity, >128 drawable scenes without UBO batching, `JETMESH2` complete selections, per-section failure attribution, and ADR-0022 leased packet obligations.
- **Architecture and boundary gates**: `Tests/Architecture/verify-foundation-boundary.ps1` (updated at M6.3 to lock `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>` strictly inside `Engine/Source/Runtime/FilamentBackend/Private/**` and forbid all `TheForge` / `Common_3/` references), `verify-module-dependencies.ps1`, and `verify-foundation-governance.ps1`.
- **Production Vulkan matrix (Win64 & Android `arm64-v8a`)**: `entry-lifecycle-smoke.ps1`, `render-surface-reload.ps1`, `gpu-production-windows.ps1`, `mesh-model-production-windows.ps1`, `p1-resource-profile.ps1 -Platform Windows`, `BuildJetEngineAndroid.ps1`, and `android-package-validation.ps1` across `Sandbox` and `ContentValidation` (`Legacy`, `PlayObjects`, `LevelStreaming`), verifying `readPixels` automation screenshots and resource budgets before final Forge deletion.

## Migration or removal strategy

Execution follows Milestones M1, M5, and M6 of the [Filament migration plan](../../Plans/filament-migration-plan.md) (after M2–M4 complete `Core/Math`, `Platform`, `DerivedData` Filament cache, and `.filamat` cooking):

1. **M1 (Phase 1A -> 1B)**: Constitution `5.0.0` and `ADR-0029`–`0032` accepted on `2026-11-20`; synchronize architecture docs and add [RenderBackend README](../../../Engine/Source/Runtime/RenderBackend/README.md) and [FilamentBackend README](../../../Engine/Source/Runtime/FilamentBackend/README.md).
2. **M5.1 (`RenderBackend` ISP)**: Introduce `Engine/Source/Runtime/RenderBackend/` (`RenderBackendTypes.h`, `IRenderDevice.h`, `IRenderResourceService.h`, `ISceneSubmitter.h`, `IRenderDiagnostics.h`, `IRenderBackend.h`) without removing `GraphicsRHI` yet.
3. **M5.2 (`RenderCore`, `Renderer`, `EngineRuntime`, `TestSupport`)**: Migrate `GpuContentStore`, `SceneRenderer`, `EngineRuntime`, `HeadlessHost`, and create `NullRenderBackend.h` / `ResidencyTestBackend.h`.
4. **M5.3 (`FilamentBackend`)**: Implement `FilamentRenderBackend.h` and `FilamentBackend/Private/**` (`Backend::VULKAN` + `Backend::NOOP`) plus `FilamentBackendTests`.
5. **M6.1–M6.3 (`Launcher` Composition Root & Forge removal)**: Rewire `Launcher/Private/LauncherApp.cpp`, delete `Launcher/Private/FoundationHost/**`, delete `Engine/Source/Runtime/GraphicsRHI/**`, `Engine/Source/Runtime/ForgeBackend/**`, `Engine/Foundation/TheForge/**`, `Engine/Tests/NullGraphicsDevice.h`, and `Engine/Tests/ResidencyTestDevice.h`, update `JetEngineModules.psd1`, platform build generators, and architecture/governance checks, and run the full Windows/Android validation matrix.

**Rollback**: Before M6.2 removes `GraphicsRHI`, `ForgeBackend`, and `Engine/Foundation/TheForge`, rollback drains devices and restores the `GraphicsRHI`/`ForgeBackend` targets on the branch. After M6.2 deletes The Forge, any backend change replaces `FilamentBackend` behind `RenderBackend` under a new superseding ADR while leaving `RenderCore`, `Renderer`, `World`, Framework, and Projects untouched.

## Revisit conditions

- Adding post-parity rendering features (`StandardPBR.mat`, dynamic lights, IBL, shadow maps, post-processing, or glTF scene import).
- Moving `ISceneSubmitter::SubmitScene` and `FilamentBackend` execution onto a dedicated render thread behind `ADR-0022` leased frame packets.
- Requiring GPU-driven culling, bindless material tables, offscreen render-to-texture passes, or compressed GPU texture formats (BCn/ASTC).
- Profiling reveals `RetainedEntity` map lookup or `std::vector<RenderDrawItem>` construction becomes a measurable CPU bottleneck.

## References

- [Constitution](../../../.specify/memory/constitution.md) and [accepted Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md)
- [Filament migration plan](../../Plans/filament-migration-plan.md)
- [ADR index](README.md) and superseded/related records: [ADR-0002](0002-isolate-the-forge-behind-a-backend.md), [ADR-0009](0009-render-scene-boundary.md), [ADR-0015](0015-gpu-resource-retirement-and-binding-contracts.md), [ADR-0022](0022-publish-bounded-frame-packets-with-leases.md), [ADR-0028](0028-mesh-sections-and-model-composition.md), [ADR-0029](0029-platform-runtime-module-and-composition-launcher.md), [ADR-0030](0030-engine-owned-core-math-and-right-handed-convention.md), and [ADR-0032](0032-filament-material-pipeline-and-derived-build-cache.md)
- [Module map](../02-module-map.md), [Dependency rules](../03-dependency-rules.md), [Runtime lifecycle](../04-runtime-lifecycle.md), [Runtime layers](../09-runtime-layers.md), and [Resource budgets](../../Validation/resource-budgets.md)
- Module contracts and current render headers: [RenderBackend README](../../../Engine/Source/Runtime/RenderBackend/README.md), [FilamentBackend README](../../../Engine/Source/Runtime/FilamentBackend/README.md), [GpuContentStore.h](../../../Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h), [RenderScene.h](../../../Engine/Source/Runtime/RenderCore/Public/RenderScene.h), [SceneRenderer.h](../../../Engine/Source/Runtime/Renderer/Public/SceneRenderer.h)
