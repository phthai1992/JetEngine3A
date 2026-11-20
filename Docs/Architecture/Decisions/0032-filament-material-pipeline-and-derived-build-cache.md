# 0032: Compile Filament materials via matc to .filamat packages and cache Filament foundation builds in DerivedData

- Status: Accepted
- Accepted: 2026-11-20 by the repository owner / task requester for all listed affected scopes
- Date: 2026-11-20
- Decision owners: Repository owner; Asset, AssetCooker, RenderBackend, FilamentBackend, RenderCore, Windows/Android build, validation and architecture owners
- Scope: Authored Filament .mat sources, offline matc compilation to .filamat, CookedMaterialPackageDesc packaging and SHA-256 verification in Asset/AssetCooker, pinned google/filament revision manifest, disposable DerivedData prebuilt foundation caches, and M2–M6 module/prerequisite transitions
- Partially supersedes: ADR-0016, ADR-0017 — see exact scopes below
- Superseded by: none
- Acceptance prerequisite: Satisfied on 2026-11-20 by the accepted [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md), authoritative in [Constitution 5.0.0](../../../.specify/memory/constitution.md). Implementation and Windows/Android Vulkan device evidence remain separate gates.

## Approval and authority

The repository owner / task requester recorded explicit full-scope acceptance on `2026-11-20` for all listed affected owner scopes alongside Constitution `5.0.0` and companion ADRs `0029`–`0032`:

> Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.

Acceptance authorizes the target contracts below; current source still implements predecessor `CookedShaderVariant` and The Forge FSL compilation until Milestones M4 and M6 land, and Windows/Android build, packaging, and native test evidence remain separate gates.

| Affected owner scope | Approver | Approval state | Evidence |
| --- | --- | --- | --- |
| `Asset` and `AssetCooker` (`.filamat` packaging & `CookedMaterialPackageDesc`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Filament` foundation revision pin and `DerivedData` build cache | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Material authoring and offline `matc` pipeline (`Engine/Content/Materials/`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Shared module and validation catalogs (`JetEngineModules.psd1`, `JetEngineValidation.psd1`, platform overlays) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Windows / Android build, prerequisites, and governance checks | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |

### Exact accepted partial supersessions

- [ADR-0016](0016-versioned-cooked-assets-and-async-residency.md): replaces only the initial `CookedShaderVariant` / The Forge FSL shader bytecode model (`CookedShaderVariant` in [ProjectContent.h](../../../Engine/Source/Runtime/Asset/Public/ProjectContent.h) and [AssetSessionService.h](../../../Engine/Source/Runtime/Asset/Public/AssetSessionService.h), FSL `.vert.fsl`/`.frag.fsl`/`.srt.h` compilation, and `Shaders` manifest records) with authored Filament `.mat` sources compiled offline by `matc` into `.filamat` binary packages represented as `CookedMaterialPackageDesc` (portable relative path + `byteSize` + SHA-256 `digest`) under `Cooked/Materials/`. Notes that read-only packaged byte IO migrates from `FoundationHost`'s `Common_3/Utilities/Interfaces/IFileSystem.h` to `Platform`'s Win32 (`CreateFileW`/`SetFilePointerEx`/`ReadFile`) and Android NDK (`AAssetManager`) byte-range readers bridged into `Asset::IAssetByteSource` by `Launcher` per companion `ADR-0029`. Preserves `AssetId`, `ContentKey`, `IAssetByteSource`, `AssetSessionService`, `CookedPayload` (`JETCOOK1`/`JETCOOK2`/`JETCOOK3`, `JETMESH2`), `AssetScope`/`AssetDemand`, generation-checked cancellation, and CPU residency semantics.
- [ADR-0017](0017-declare-module-and-validation-catalogs.md): extends the shared module catalog ([JetEngineModules.psd1](../../../Scripts/Build/JetEngineModules.psd1)), Windows/Android platform overlays, prerequisite checks ([VerifyFoundationPrerequisites.ps1](../../../Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1), [VerifyAndroidPrerequisites.ps1](../../../Scripts/Build/Android/VerifyAndroidPrerequisites.ps1)), and validation inventory ([JetEngineValidation.psd1](../../../Tests/Validation/JetEngineValidation.psd1)) rules to govern:
  1. Pinned external `google/filament` revision metadata (`Engine/Foundation/Revisions/filament.psd1`, including `ExpectedNdkRevision` NDK **r26d** or **r27+** and Vulkan-only CMake flags);
  2. Disposable prebuilt foundation caches in git-ignored `DerivedData/Foundation/Filament/<CacheKey>/` (`Scripts/Build/BuildFilamentFoundation.ps1`);
  3. Offline `matc` material compilation into disposable `Intermediate/<Platform>/CompiledMaterials/*.filamat` (`Scripts/Build/CompileFilamentMaterials.ps1`); and
  4. Staged M2–M6 module transitions (`Platform`, `RenderBackend`, `FilamentBackend`, removal of `FoundationMath`, `GraphicsRHI`, `ForgeBackend`, `FoundationHost`) while preserving Windows build and validation independence from Android tool probes.

No unnamed predecessor clause changes. Accepted predecessor bodies remain historical and unchanged.

## Context

Under Constitution VII (*Generated Output Is Never Source*) and accepted [ADR-0016](0016-versioned-cooked-assets-and-async-residency.md) / [ADR-0017](0017-declare-module-and-validation-catalogs.md), JetEngine currently compiles The Forge FSL shaders (`Engine/Content/Shaders/Unlit/*.fsl`, `Unlit.srt.h`, `shaders.list`) into DXIL and SPIR-V outputs indexed via `Asset::CookedShaderVariant`, while building The Forge from the `Engine/Foundation/TheForge` submodule using Android NDK `21.4.7075529`.

Replacing The Forge with Google Filament (**Vulkan-only** on Windows and Android, per [ADR-0031](0031-scene-resource-render-backend-and-filament.md)) changes both the material toolchain and the L0 foundation build topology:

1. **Filament materials**: Filament shaders are authored in declarative `.mat` material files and compiled offline by Filament's host compiler `matc.exe` into platform/API-specific `.filamat` binary packages. Shipping runtime shader compilation (`filamat` embedded in runtime executables) increases binary footprint, startup latency, and non-determinism. Conversely, checking compiled `.filamat` binaries into source control violates Constitution VII.
2. **Filament prebuilt foundation libraries and NDK alignment**: Compiling `google/filament` from source inside every Visual Studio or Gradle build would severely degrade developer iteration and mix Filament's internal CMake graph into JetEngine's module graph. Checking prebuilt `.lib`, `.a`, `.pdb`, or `.exe` binaries into Git violates Constitution VII and `Tests/Architecture/verify-generated-output.ps1`. Additionally, modern `google/filament` releases require C++17/20 Android NDK toolchains (**NDK r26d** or **r27+**) newer than the legacy NDK `21.4.7075529` pinned for The Forge.

At the same time, [CookedPayload.h](../../../Engine/Source/Runtime/Asset/Public/CookedPayload.h), [IAssetByteSource.h](../../../Engine/Source/Runtime/Asset/Public/IAssetByteSource.h), `AssetId`, `ContentKey`, `AssetSessionService`, `JETCOOK3`/`JETMESH2`, and Windows-without-Android toolchain independence must remain completely intact.

## Decision drivers

- **Zero runtime shader compilation**: Runtime targets load precompiled `.filamat` packages via `IAssetByteSource` and validate integrity before GPU `MaterialTemplate` construction; no `filamat` compiler ships in runtime targets.
- **Strict Constitution VII disposability and reproducibility**: Authored inputs (`.mat` files, `filament.psd1`, build/cook scripts) live in Git; all compiled `.filamat` files, prebuilt Filament headers/libs/`matc.exe`, and cooked outputs live strictly under git-ignored `DerivedData/` and `Intermediate/` and regenerate identically from scratch.
- **Fast deterministic `DerivedData` build caching**: Build Filament once per unique `<CacheKey>` (pinning tag/commit, Vulkan-only CMake flags, platform/ABI, configuration, compiler/CRT, and NDK revision) so normal JetEngine builds never recompile Filament or accidentally link mismatched `/MDd` vs `/MD` or stale NDK libraries.
- **Content-addressed `.filamat` integrity**: Package `.filamat` binaries into `Cooked/Materials/` with explicit `byteSize` and SHA-256 `digest` verified at cook closure and runtime load.
- **Single-catalog governance and platform isolation (`ADR-0017`)**: Govern M2–M6 module transitions cleanly in `JetEngineModules.psd1`, platform overlays, prerequisite checks, and `JetEngineValidation.psd1` while guaranteeing Windows builds and checks never require Android SDK, NDK, or JDK probes.

## Considered options

1. **Commit prebuilt Filament static libraries, `matc.exe`, and compiled `.filamat` binaries into source control.** Rejected: violates Constitution VII and `verify-generated-output.ps1`, bloats the repository, and hides CRT/NDK/flag provenance.
2. **Build Filament from source on every JetEngine CMake/MSBuild invocation and compile `.mat` at runtime via `filamat`.** Rejected: excessive clean/incremental build times, runtime binary bloat, non-deterministic first-frame compilation stalls, and leakage of Filament build internals into runtime modules.
3. **Pin `google/filament` in `Engine/Foundation/Revisions/filament.psd1`, cache prebuilt Vulkan-only libs + `matc.exe` in `DerivedData/Foundation/Filament/<CacheKey>/`, compile `.mat` offline via `matc.exe` into `Intermediate/<Platform>/CompiledMaterials/`, and package `.filamat` with SHA-256 `CookedMaterialPackageDesc` via `AssetCooker`.** **Chosen**.

## Decision

Choose **Option 3**. Establish a deterministic offline `.mat -> matc -> .filamat -> Cooked/Materials/` material pipeline and a reproducible, content-keyed `DerivedData` build cache for pinned Google Filament, integrated with `ADR-0017` catalogs and prerequisite checks.

### D1 — Authored `.mat` sources and offline `matc` compilation

- **Authored material sources** under `Engine/Content/Materials/` (replacing `Engine/Content/Shaders/Unlit/**` in M6.2):
  - `Engine/Content/Materials/UnlitColor.mat`: unlit shading model matching parity (`abs(In.Normal)` / local model-space vertex normal color output matching `UnlitColor.vert.fsl` and `UnlitColor.frag.fsl`, not `worldNormal`).
  - `Engine/Content/Materials/UnlitTextured.mat`: unlit shading model declaring `sampler2d baseTexture` sampled at `uv0`, matching `UnlitTextured.frag.fsl`.
  - Future post-parity materials (such as `StandardPBR.mat`) author into the same `Engine/Content/Materials/` tree without changing compilation or cooking contracts.
- **Offline compilation script (`Scripts/Build/CompileFilamentMaterials.ps1`)**:
  - Resolves `matc.exe` from the host `DerivedData/Foundation/Filament/<HostCacheKey>/bin/matc.exe` cache built by `BuildFilamentFoundation.ps1`.
  - Compiles each `.mat` with Vulkan-only target flags:
    - **Windows**: `matc.exe -p desktop -a vulkan -O`
    - **Android**: `matc.exe -p mobile -a vulkan -O`
  - Emits compiled `.filamat` binaries and a deterministic SHA-256 manifest into git-ignored `Intermediate/<Platform>/CompiledMaterials/` (`Intermediate/Windows/CompiledMaterials/*.filamat` and `Intermediate/Android/CompiledMaterials/*.filamat`).
  - Preserves content-unchanged write suppression so incremental builds do not needlessly rewrite unchanged `.filamat` outputs.
  - Zero `.filamat` binaries are ever committed to Git or placed inside `Engine/Content/`, `Projects/*/Content/Source/`, or `Framework/`.

### D2 — `Asset`, `AssetCooker`, and `CookedMaterialPackageDesc` packaging

- **Replacement of `CookedShaderVariant` in `Asset` (`Engine/Source/Runtime/Asset/`)**:
  - At M4.3, [ProjectContent.h](../../../Engine/Source/Runtime/Asset/Public/ProjectContent.h), `Asset/Private/ProjectContent.cpp`, [AssetSessionService.h](../../../Engine/Source/Runtime/Asset/Public/AssetSessionService.h), and `Asset/Private/AssetSessionService.cpp` replace `CookedShaderVariant` (and `ProjectContentDesc::Shaders()` / `AssetAccess::Shader()`) with **`CookedMaterialPackageDesc`** (and `ProjectContentDesc::Materials()` / `AssetAccess::MaterialPackage()`):
    - `ContentKey key` (deterministic SHA-256 over canonical `.mat` recipe / `.filamat` package identity)
    - `const char* path` (portable package-relative locator under `Materials/`, e.g., `Materials/UnlitColor.filamat`, `Materials/UnlitTextured.filamat`)
    - `std::uint64_t byteSize` (exact `.filamat` file size in bytes)
    - `ContentKey digest` (SHA-256 of the complete `.filamat` binary bytes)
    - Material capability metadata (`materialVariant`, `layoutVersion`) preserving parity variant validation (`UnlitColor` vs `UnlitTextured`) without vertex/fragment FSL path strings.
  - **Preserved `Asset` contracts**: `AssetId`, `ContentKey`, `IAssetByteSource`, `CookedPayload` (`JETCOOK1`/`JETCOOK2`/`JETCOOK3`, `JETMESH2`), `AssetScope`, `AssetDemand`, async chunked reading, cancellation, and `AssetServiceLimits` CPU memory budgets remain unchanged.
  - **Runtime `.filamat` loading and byte-source lineage**: At runtime, `RenderCore::GpuContentStore` resolves `CookedMaterialPackageDesc`, reads the `.filamat` bytes asynchronously through `IAssetByteSource` / `AssetSessionService` (enforcing `maxCpuBytes` and `readChunkBytes`), verifies `byteSize` and `Asset::ComputeSha256` against `digest`, and delivers immutable bytes to `IRenderResourceService::CreateMaterialTemplate` ([ADR-0031](0031-scene-resource-render-backend-and-filament.md)). Per companion `ADR-0029`, the underlying read-only packaged byte IO migrates from `FoundationHost`'s `IFileSystem.h` to L1 `Platform` (`Win32` `CreateFileW`/`SetFilePointerEx`/`ReadFile` and Android NDK `AAssetManager`) adapted by L4 `Launcher` into `Asset::IAssetByteSource`.
- **`AssetCooker` and cook scripts (`M4.3`)**:
  - `Engine/Source/Programs/AssetCooker/Private/Main.cpp` replaces `--shader-root` FSL source hashing with `--material-root` pointing at `Intermediate/<Platform>/CompiledMaterials/`.
  - `Scripts/Build/CookProjectContent.ps1` and [CookLevelStreamingContent.ps1](../../../Scripts/Build/CookLevelStreamingContent.ps1) copy referenced `.filamat` packages into `<CookedOut>/Materials/`, compute `byteSize` and SHA-256 `digest`, emit `CookedMaterialPackageDesc` entries in cooked manifests, and update `AssetKind::Material` chunk descriptors to link each material asset to its `.filamat` package `ContentKey`.
  - [VerifyCookedClosure.ps1](../../../Scripts/Build/VerifyCookedClosure.ps1) verifies that every declared material package has a portable path under `Materials/*.filamat` (no traversal or absolute paths), exists on disk inside the cooked output root, and matches its declared `byteSize` and SHA-256 `digest`.

### D3 — Pinned Filament revision manifest (`filament.psd1`) and `DerivedData` build cache

- **Authored pin manifest (`Engine/Foundation/Revisions/filament.psd1`)**:
  - Pins exact upstream provenance as authored repository data:
    - Latest stable `google/filament` release tag and exact commit SHA
    - `ExpectedNdkRevision` (NDK **r26d** or **r27+**, replacing `21.4.7075529`)
    - Exact Vulkan-only CMake build options:
      - `-DFILAMENT_SUPPORTS_VULKAN=ON`
      - `-DFILAMENT_SUPPORTS_OPENGL=OFF`
      - `-DFILAMENT_SUPPORTS_METAL=OFF`
      - `-DFILAMENT_SUPPORTS_WEBGPU=OFF`
      - `-DFILAMENT_SKIP_SAMPLES=ON`
      - `-DFILAMENT_ENABLE_JAVA=OFF`
    - Expected Filament library link manifest (the minimal Vulkan-only static libraries consumed privately by `FilamentBackend`) and host `matc.exe` output.
- **Build-once cache script (`Scripts/Build/BuildFilamentFoundation.ps1`)**:
  - Acquires/checks out the exact pinned `google/filament` tag and commit into disposable scratch/source storage under `DerivedData` (never committing upstream Filament source into `Engine/Foundation/TheForge` or altering authored files).
  - Computes a deterministic **`<CacheKey>`** (truncated SHA-256 or canonical digest) over:
    1. Filament release tag + exact commit SHA
    2. Canonicalized CMake flags
    3. Target platform (`Windows` or `Android`) and ABI (`x64` or `arm64-v8a`)
    4. Configuration (`Debug` or `Release`)
    5. Toolchain / CRT / NDK revision (`/MDd` vs `/MD` + MSVC/clang-cl toolset on Windows; `ExpectedNdkRevision` + `c++_shared` + min/target API on Android)
  - Builds and populates git-ignored **`DerivedData/Foundation/Filament/<CacheKey>/`**:
    - `include/` (Filament public headers, consumed strictly by `FilamentBackend/Private/**`)
    - `lib/` (Win64 Debug static libs with `/MDd` + `.pdb`, Win64 Release static libs with `/MD`, and Android `arm64-v8a` Debug & Release static libraries)
    - `bin/matc.exe` (host Windows material compiler built for the pinned commit)
    - `cache-receipt.json` (provenance manifest recording tag, commit, flags, toolchain, CRT/NDK revision, and expected output digests)
  - **Cache hit and invalidation rules**:
    - Subsequent invocations with an identical `<CacheKey>` verify `cache-receipt.json` and required files and return immediately without recompiling.
    - Any change to `filament.psd1` (tag/commit, CMake flags, NDK revision), configuration (`Debug` vs `Release`), or CRT/toolchain changes `<CacheKey>` automatically, preventing stale ABI/CRT mismatches (such as linking `/MD` release Filament libraries into a `/MDd` Debug engine build).
    - Because `DerivedData/` is git-ignored and disposable (Constitution VII), deleting `DerivedData/Foundation/Filament/` triggers a clean, identical rebuild from authored inputs.

### D4 — `ADR-0017` module catalog, overlays, prerequisite checks, and Windows isolation

- **Shared module catalog (`Scripts/Build/JetEngineModules.psd1`) across M2–M6**:
  - **M2.1**: Removes `FoundationMath` capability and `UsesFoundationMath` flags from all modules and targets; `Core` has zero external capabilities.
  - **M3.4**: Registers `Platform` (L1: `Core`, `Application`) and `PlatformTests`.
  - **M5.1–M5.3**: Registers `RenderBackend` (L3: `Core`), `FilamentBackend` (L3: `Core`, `RenderBackend`), and `FilamentBackendTests`; updates `RenderCore`, `Renderer`, `EngineRuntime`, and `TestSupport` dependencies from `GraphicsRHI` to `RenderBackend`.
  - **M6.2**: Registers `Launcher` edges (`Platform`, `RenderBackend`, `FilamentBackend`, etc.) and removes `GraphicsRHI`, `ForgeBackend`, `FoundationHost`, `ForgeBackendTests`, `ForgeRetirementTests`, and `ForgeGpuBudgetProbe`.
- **Platform overlays (`JetEngineBuild.psd1` and `JetEngineAndroidBuild.psd1`)**:
  - Reference `Engine/Foundation/Revisions/filament.psd1` and resolve the `DerivedData/Foundation/Filament/<CacheKey>/` include and static library paths **exclusively for `FilamentBackend`**. No Filament include root is ever passed to `Core`, `RenderBackend`, `RenderCore`, `Renderer`, `EngineRuntime`, `Framework`, `Projects`, or `Launcher`.
  - `JetEngineAndroidBuild.psd1` upgrades `NdkRevision` from `21.4.7075529` to the `ExpectedNdkRevision` in `filament.psd1` (**r26d** or **r27+**), switches `CompiledShaders` to `CompiledMaterials`, sets `android.app.NativeActivity` + `libJetEngine.so` (per `ADR-0029`), and drops `FoundationOzz*`, `FoundationOS`, `FoundationRenderer`, and `ForgeBaseActivity.java` in M6.2.
  - **Windows independence rule (`ADR-0017`) preserved**: `BuildFilamentFoundation.ps1 -Platform Windows`, `CompileFilamentMaterials.ps1 -Platform Windows`, `GenerateJetEngineSolution.ps1`, and `VerifyFoundationPrerequisites.ps1` MUST NOT import Android manifests or probe Android SDK, Android NDK, or `JAVA_HOME`.
- **Prerequisite checks**:
  - [VerifyFoundationPrerequisites.ps1](../../../Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1): transitions from The Forge submodule/DXC/D3D12 Agility/WinPix probes to validating `Engine/Foundation/Revisions/filament.psd1`, CMake >= 3.22, Ninja, MSVC/clang-cl C++17/20, Windows Vulkan 1.1+ driver/runtime (and optional Vulkan SDK validation layers for Debug), `DerivedData` Filament Windows cache / `matc.exe` readiness, and `verify-foundation-boundary.ps1`.
  - [VerifyAndroidPrerequisites.ps1](../../../Scripts/Build/Android/VerifyAndroidPrerequisites.ps1): validates `ExpectedNdkRevision` (**r26d** or **r27+**) from `filament.psd1`, CMake >= 3.22, Ninja, Android SDK + platform/build tools, JDK 17, and `DerivedData` Android `arm64-v8a` cache readiness, removing The Forge submodule and FSL Python checks at M6.
- **Validation inventory (`Tests/Validation/JetEngineValidation.psd1`)**: Registers `PlatformTests`, `FilamentBackendTests`, `CoreMathTests` updates, and updated material/cooker/packaging fixture checks across M2–M6.

### D5 — Topology parity across Phase 1A documents

All module layers and dependency edges in `JetEngineModules.psd1` post-M6 match the shared Phase-1A topology (`Core` L1 0 external deps; `Application` L1 -> `Core`; `Platform` L1 -> `Core`, `Application`; `ObjectRuntime` L2 -> `Core`; `Asset` L3 -> `Core`; `RenderBackend` L3 -> `Core`; `FilamentBackend` L3 -> `Core`, `RenderBackend`; `RenderCore` L3 -> `Core`, `Asset`, `RenderBackend`; `Renderer` L3 -> `Core`, `RenderBackend`, `RenderCore`; `EngineRuntime` L4 -> `Core`, `Application`, `ObjectRuntime`, `World`, `RenderBackend`, `RenderCore`, `Renderer`, `Asset`; `Launcher` L4 Composition Root -> `Core`, `Application`, `Platform`, `ObjectRuntime`, `World`, `RenderBackend`, `EngineRuntime`, `FilamentBackend`, `Asset`, `Sandbox`, `ContentValidation`; `TestSupport` -> `NullRenderBackend` & `ResidencyTestBackend`).

## Consequences

### Positive

- **Zero runtime shader compilation**: Startup and level loading execute zero shader compilation; `.filamat` binaries are compiled once offline with `matc.exe` and verified via SHA-256 digests.
- **Fast builds without source-tree bloat (Constitution VII)**: Prebuilt Filament libraries and `matc.exe` stay cached in `DerivedData/Foundation/Filament/<CacheKey>/` and never enter Git or recompile on unrelated JetEngine edits.
- **CRT, ABI, and NDK safety**: Content-addressed `<CacheKey>` keys guarantee Debug (`/MDd` + `.pdb`), Release (`/MD`), and Android `arm64-v8a` (NDK **r26d**/**r27+**) never cross-link incompatible binaries.
- **Preserved `Asset` residency & integrity**: `AssetId`, `ContentKey`, `IAssetByteSource`, `AssetSessionService`, `JETCOOK3`/`JETMESH2`, and Windows-without-Android independence carry forward intact.

### Negative

- **Local/CI toolchain upgrade before M4**: Developer and CI environments must provide CMake >= 3.22, Ninja, Vulkan 1.1+ driver/SDK, and Android NDK **r26d** or **r27+** (replacing `21.4.7075529`).
- **Initial cold cache build cost**: The first clean `BuildFilamentFoundation.ps1` run for a new `<CacheKey>` compiles Filament from source before subsequent runs become instantaneous cache hits.
- **Dual cooker/material transition during M4–M6**: Until M6.2 retires FSL shaders (`Engine/Content/Shaders/Unlit/**`), build and cooker scripts must manage the clean cutover from `CookedShaderVariant` to `CookedMaterialPackageDesc`.

## Validation

- **`AssetFormatTests` and `AssetSessionService` tests**: Verify `CookedMaterialPackageDesc` manifest validation, SHA-256 digest mismatch rejection, portable `Materials/*.filamat` path-traversal rejection, async chunked `.filamat` reads via `IAssetByteSource`, scope-close/session-shutdown cancellation, and unchanged `JETCOOK1`/`JETCOOK2`/`JETCOOK3` (`JETMESH2`) payload behavior.
- **Deterministic `matc` and cooker closure tests**: Verify running `CompileFilamentMaterials.ps1` and `CookProjectContent.ps1` / `CookLevelStreamingContent.ps1` twice on identical inputs produces byte-identical `.filamat` outputs and SHA-256 manifests; verify `VerifyCookedClosure.ps1` rejects missing, truncated, or hash-mismatched `.filamat` files.
- **`DerivedData` cache verification**: Verify `BuildFilamentFoundation.ps1` generates Win64 Debug (`/MDd` + `.pdb`), Win64 Release (`/MD`), host `matc.exe`, and Android `arm64-v8a` Debug/Release static libraries into `DerivedData/Foundation/Filament/<CacheKey>/`; verify second invocation hits the cache; verify changing a CMake flag or revision produces a distinct `<CacheKey>`; verify deleting `DerivedData/Foundation/Filament/` reproduces cleanly from authored inputs.
- **Generated-output hardening and Windows isolation**: Extend [verify-generated-output.ps1](../../../Tests/Architecture/verify-generated-output.ps1) at M6.3 to reject leaked `.filamat` binaries outside approved ignored roots (`Intermediate/`, `DerivedData/`, `Binaries/`). Verify `VerifyFoundationPrerequisites.ps1`, `BuildFilamentFoundation.ps1 -Platform Windows`, and `CompileFilamentMaterials.ps1 -Platform Windows` pass on a Windows host with Android SDK/NDK/JDK completely absent.

## Migration or removal strategy

Execution follows Milestones M1, M4, and M6 of the [Filament migration plan](../../Plans/filament-migration-plan.md):

1. **M1 (Phase 1A -> 1B)**: Constitution `5.0.0` and `ADR-0029`–`0032` accepted on `2026-11-20`; synchronize architecture, module, and validation docs.
2. **M4.1 (Filament pin & `DerivedData` cache)**: Author `Engine/Foundation/Revisions/filament.psd1` and `Scripts/Build/BuildFilamentFoundation.ps1`; update `VerifyFoundationPrerequisites.ps1` and `VerifyAndroidPrerequisites.ps1` (upgrading expected NDK to **r26d** or **r27+**); populate and verify Win64 Debug/Release, `matc.exe`, and Android `arm64-v8a` Debug/Release caches.
3. **M4.2 (Offline `.mat -> .filamat` compilation)**: Author `Engine/Content/Materials/UnlitColor.mat` and `UnlitTextured.mat` plus `Scripts/Build/CompileFilamentMaterials.ps1` emitting `Intermediate/<Platform>/CompiledMaterials/*.filamat` + SHA-256 manifest.
4. **M4.3 (`Asset` & `AssetCooker` cutover)**: Replace `CookedShaderVariant` with `CookedMaterialPackageDesc` in `Asset` and `AssetCooker`; update `CookProjectContent.ps1`, `CookLevelStreamingContent.ps1`, `VerifyCookedClosure.ps1`, and `AssetFormatTests`.
5. **M6.2–M6.3 (Catalog, overlay, and Forge removal)**: Remove `Engine/Content/Shaders/Unlit/**`, `CompileAndroidShaders.ps1`, Forge D3D12/FSL staging, `GraphicsRHI`, and `ForgeBackend`; finalize `JetEngineModules.psd1`, platform overlays, `JetEngineValidation.psd1`, and `verify-generated-output.ps1`.

**Rollback**: Prior to M6.2 deletion of FSL shaders and `GraphicsRHI`/`ForgeBackend`, deleting `DerivedData/Foundation/Filament/` and `Intermediate/*/CompiledMaterials/` leaves no source residue and allows reverting to FSL/`CookedShaderVariant`. Once M6.2 removes FSL and The Forge, returning to another shader pipeline requires a superseding ADR, content recooking, and prerequisite/catalog updates.

## Revisit conditions

- Runtime shader permutation counts or dynamic material graphs grow to require `matc` variant filtering, material caches, or dynamic pipeline caches.
- Supporting additional graphics APIs (`OpenGL ES`, `Metal`, `WebGPU`, `D3D12`) or additional Android ABIs beyond `arm64-v8a`.
- Upstream `google/filament` upgrades increment the `.filamat` binary version (requiring a `filament.psd1` pin update, new `<CacheKey>`, and full recook of `Cooked/Materials/`).
- Introducing a shared/remote CI prebuilt artifact cache for `DerivedData/Foundation/Filament/` (requiring signed/hashed provenance verification under Constitution VII).

## References

- [Constitution](../../../.specify/memory/constitution.md) and [accepted Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md)
- [Filament migration plan](../../Plans/filament-migration-plan.md)
- [ADR index](README.md) and superseded/related records: [ADR-0016](0016-versioned-cooked-assets-and-async-residency.md), [ADR-0017](0017-declare-module-and-validation-catalogs.md), [ADR-0028](0028-mesh-sections-and-model-composition.md), [ADR-0029](0029-platform-runtime-module-and-composition-launcher.md), [ADR-0030](0030-engine-owned-core-math-and-right-handed-convention.md), and [ADR-0031](0031-scene-resource-render-backend-and-filament.md)
- [Module map](../02-module-map.md), [Dependency rules](../03-dependency-rules.md), [Runtime layers](../09-runtime-layers.md), [Validation overview](../../Validation/README.md), [RenderBackend README](../../../Engine/Source/Runtime/RenderBackend/README.md), and [FilamentBackend README](../../../Engine/Source/Runtime/FilamentBackend/README.md)
- Asset and build inputs: [ProjectContent.h](../../../Engine/Source/Runtime/Asset/Public/ProjectContent.h), [AssetSessionService.h](../../../Engine/Source/Runtime/Asset/Public/AssetSessionService.h), [CookedPayload.h](../../../Engine/Source/Runtime/Asset/Public/CookedPayload.h), [IAssetByteSource.h](../../../Engine/Source/Runtime/Asset/Public/IAssetByteSource.h), [JetEngineModules.psd1](../../../Scripts/Build/JetEngineModules.psd1), [JetEngineValidation.psd1](../../../Tests/Validation/JetEngineValidation.psd1), [CookProjectContent.ps1](../../../Scripts/Build/CookProjectContent.ps1), [CookLevelStreamingContent.ps1](../../../Scripts/Build/CookLevelStreamingContent.ps1), [VerifyFoundationPrerequisites.ps1](../../../Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1), [VerifyAndroidPrerequisites.ps1](../../../Scripts/Build/Android/VerifyAndroidPrerequisites.ps1)
