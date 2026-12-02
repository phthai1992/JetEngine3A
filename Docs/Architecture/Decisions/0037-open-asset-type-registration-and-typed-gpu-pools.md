# ADR-0037: Open Asset Type Registration and Decoupled Typed GPU Resource Pools
- Status: Accepted
- Date: 2026-12-01
- Owners: `Asset`, `AssetCooker`, `RenderBackend`, `RenderCore`, `FilamentBackend`
- Supersedes: partially ADR-0015 (splits shared GPU residency/retirement ledgers from per-resource-type pools), ADR-0016 (replaces closed `AssetKind` dispatch at residency/cooking layers with open `AssetTypeId` FourCC tags), ADR-0033 (replaces centralized cooker switch dispatch with `IAssetCookerRegistry`)

## Context
Adding a single new asset type (`Environment` in M8 Slice 2) required modifying 40 files across 7 modules, adding +546 LOC into `Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp` (now 2,113 LOC with a 971-LOC `Impl` struct) and +893 LOC into `Engine/Source/Runtime/FilamentBackend/Private/FilamentResourceManager.cpp` (now 1,915 LOC). Scaling to an AA/AAA asset catalog (SkeletalMesh, AnimationClip, AudioClip, Font, NavMesh, Script, VFX, Prefab) with closed enums and monolithic store/manager classes will cause exponential bloat and constant merge/maintenance conflicts.

## Decision
1. **Open `AssetTypeId` (FourCC) at `Asset` & `AssetCooker` Layers (Where 30+ Types Live)**:
   - Introduce a 32-bit value `AssetTypeId` (FourCC tag, e.g. `'MESH'`, `'TEX2'`, `'MATL'`, `'WRLD'`, `'LEVL'`, `'MODL'`, `'ENV1'`, plus future `'SKEL'`, `'ANIM'`, `'AUDI'`) for cooked container headers (`JETCOOK3`) and runtime residency dispatch, keeping zero overhead (4 bytes) and backward compatibility with existing numeric `AssetKind` constants mapped bijectively to FourCC tags.
   - `AssetSessionService` remains 100% **type-agnostic**: it manages async I/O, cooked byte residency, pinning, dependency closure, and memory budgets solely by `(AssetId, AssetTypeId)` without decoding or switching on concrete asset schemas.
   - `AssetCooker` adopts **`IAssetCookerRegistry`**: each source/cooked format registers a dedicated handler (`MeshCooker`, `TextureCooker`, `MaterialCooker`, `EnvCooker`, and future `AnimCooker`, `AudioCooker`) keyed by source extension / `AssetTypeId`. Adding a new asset cooker requires zero edits to `ContentCooker.cpp` dispatch logic.
2. **Strongly-Typed GPU Contracts Preserved at `RenderBackend` (No Type-Erased `void*` Hot Paths)**:
   - Because an AA/AAA renderer has only ~6–8 distinct GPU primitive kinds (`Mesh`, `Texture`, `Material`, `Environment`, and later `Skeleton/SkinBuffer`, `RenderTarget`), `RenderBackend` keeps **strongly-typed value handles** (`MeshHandle`, `TextureHandle`, `MaterialHandle`, `EnvironmentHandle`) and narrow ISP resource contracts (per ADR-0031) with zero `void*` descriptors or runtime casting in render loops.
3. **Decoupled Shared Ledger + Per-Type Pools in `RenderCore` (`GpuContentStore`)**:
   - Split `GpuContentStore` into:
     - **Type-Agnostic Residency & Retention Ledger**: owns `AssetId` pins, scope ownership, LRU cache trimming, budget accounting, and fence-safe deferred retirement state once for all GPU resource types.
     - **Independent Typed GPU Pools** (`GpuMeshPool`, `GpuTexturePool`, `GpuMaterialPool`, `GpuEnvironmentPool`): each lives in its own focused file, implements a narrow `IGpuResourcePool` lifecycle hook (`Evict`, `RetireCompleted`, `DestroyAll`, `AccountedBytes`), and handles only its own payload decode, upload orchestration, and handle resolution.
4. **Decoupled Shared Upload Scheduler + Per-Type Pools in `FilamentBackend`**:
   - Extract the **Multi-Frame GPU Upload Scheduler** (`kMaxPendingUploads = 64`, per-frame byte budget, `UploadTicket`/`PollUpload`/`CancelUpload`) and **Fence Retirement Queue** (`filament::Fence` tracking) into dedicated shared private units inside `Engine/Source/Runtime/FilamentBackend/Private/`.
   - Split native Filament creation/destruction into independent private pools (`FilamentMeshPool`, `FilamentTexturePool`, `FilamentMaterialPool`, `FilamentEnvironmentPool`) sharing the scheduler and pool-byte budget guard. `FilamentResourceManager` becomes a thin facade routing typed calls to the corresponding pool.
5. **Teardown, Memory Budgets & DAG Unchanged**: Preserve all caps in `Docs/Validation/resource-budgets.md`, atomic rollback on `CapacityExceeded`, strict Filament/Vulkan containment in `FilamentBackend/Private/**`, and deterministic reverse teardown (`instances -> environments -> meshes -> textures -> templates`).

## Consequences & Verification
- **Trade-offs**: Non-GPU asset types (Audio, Animation, NavMesh, Script) plug directly into `AssetCooker` and `Asset` with zero rendering edits; new GPU resource types add one self-contained `Gpu*Pool` + `Filament*Pool` pair without growing shared monoliths, while preserving full compile-time type safety on hot render paths.
- **Verification**: Enforced by `Tests/Architecture/verify-architecture.ps1`, `Scripts/Verify.ps1 -Tier Fast -Module Asset`, `AssetCooker`, `RenderCore`, `FilamentBackend`, and `Scripts/Verify.ps1 -Tier PR`.
