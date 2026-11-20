# Accepted amendment for Filament backend containment, Platform module isolation, and engine-owned Core math

- Status: Accepted on 2026-11-20; incorporated in authoritative Constitution 5.0.0.
- Date: 2026-11-20
- Owner and approver: Repository owner / task requester, acting for every affected scope.
- Scope: Constitution Principle II, Principle III, Development Workflow and Quality Gates (Review Gate 2), and ADRs 0029–0032.
- Version: Constitution 5.0.0 (MAJOR increment from 4.0.0 because it withdraws The Forge math-gateway and FoundationHost exceptions and incompatibly redefines Foundation, Platform, and Core containment guarantees).
- Companion decisions: [ADR-0029](../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md), [ADR-0030](../../../Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md), [ADR-0031](../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), and [ADR-0032](../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md).

## Motivation

JetEngine is migrating its L0 graphics, platform host, and math foundations from The Forge to **Google Filament (Vulkan-only)**, **engine-owned pure C++ Core math with a Right-Handed coordinate convention**, and a **dedicated L1 `Platform` module (Win32 + Android NDK)** with `Launcher` narrowed to an L4 Composition Root:

1. **Replace low-level Forge RHI with scene/resource Filament containment**: `GraphicsRHI` and `ForgeBackend` tie JetEngine to low-level command-list submission (`ICommandList`, `ContentBatch`, 128-instance `SceneConstants` UBO, Forge FSL shaders, and D3D12/Forge backend conventions). Moving to a scene/resource-level ISP `RenderBackend` (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics` + `IRenderBackend` facade) backed by a strictly contained `FilamentBackend` (`Backend::VULKAN` on Windows and Android, plus `Backend::NOOP` for headless tests) isolates all Filament and Vulkan includes inside `Engine/Source/Runtime/FilamentBackend/Private/**` while retaining `RenderCore`, `Renderer`, `World`, and Framework/Project independence.
2. **Restore `Core` to zero external dependencies and standardize Right-Handed math**: Constitution 3.0.0 and ADR-0006 permitted `Engine/Source/Runtime/Core/Public/Math.h` to include `Common_3/Utilities/Math/MathTypes.h` for eight Forge math aliases (`FoundationMath`). Replacing that coupling with pure C++17/20 STL-only `JetEngine::Math` owned directly in `Engine/Source/Runtime/Core/Public/Math.h` (with 64-byte `alignas(16)` column-major `Mat4` layout matching `filament::math::mat4f` and deterministic safe default initialization) eliminates upstream math coupling across Engine, Framework, Projects, and headless tools. Aligning `RenderCore::ViewMatrices::TryMakePerspective` on **Right-Handed (`+X` right, `+Y` up, `-Z` camera forward)** and OpenGL NDC `z in [-1, 1]` (`-near -> -1`, `-far -> +1`, with Reverse-Z managed internally by Filament) eliminates ad-hoc coordinate mismatches.
3. **Separate L1 OS/NDK concerns into `Platform` and narrow `Launcher` to Composition Root**: Constitution 4.0.0 placed application entry, lifecycle, native input, and read-only cooked-byte IO (`Common_3/Utilities/Interfaces/IFileSystem.h`) inside `Engine/Source/Programs/Launcher/Private/FoundationHost/**`, coupled to The Forge's `IApp` and `ForgeBaseActivity.java` / `libForgeGame.so`. Activating L1 `Platform` (`Engine/Source/Runtime/Platform/`, depending only on `Core` and `Application`) with a Bridge/DIP split (`Platform/Public/` vs `Platform/Private/Windows/` and `Platform/Private/Android/`, using `android.app.NativeActivity` + `libJetEngine.so`) keeps OS/NDK headers strictly private to `Platform/Private/**`, provides Core-typed read-only byte-range primitives in `Platform/Public/PlatformPackagedBytes.h`, and limits `Launcher` (`LauncherApp.cpp`) to pure L4 composition wiring—including a thin private adapter bridging `PlatformPackagedBytes` to `Asset::IAssetByteSource`.

## Accepted constitutional changes

With explicit approval recorded on 2026-11-20 across every affected owner scope listed below, `.specify/memory/constitution.md` advances from `4.0.0` to `5.0.0` with the following exact textual changes.

### 1. Accepted replacement for Principle II

Replace section `### II. The Forge Is Contained by Explicit Integration Boundaries and the Exact Core Math Gateway` in full with:

> ### II. Google Filament and Native Platform Libraries Are Contained by Explicit Private Integration Boundaries
>
> Direct Google Filament, Vulkan, and native operating-system or NDK headers are
> permitted only inside two explicitly bounded private implementation trees:
>
> 1. **Graphics translation (`FilamentBackend`)**: `Engine/Source/Runtime/FilamentBackend/Private/**`
>    is the ONLY location permitted to include Google Filament or Vulkan headers
>    (`<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>`).
>    `FilamentBackend` depends only on `Core` and `RenderBackend`, exposes only pure
>    JetEngine contracts and the single public factory
>    `CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false)`
>    in `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h`, and
>    supports Vulkan-only (`Backend::VULKAN`) on Windows and Android plus
>    `Backend::NOOP` for headless tests.
> 2. **Platform abstraction (`Platform`)**: `Engine/Source/Runtime/Platform/Private/**`
>    is the ONLY location permitted to include native Win32 (`<Windows.h>`,
>    `<commctrl.h>`, etc.) or Android NDK (`<android_native_app_glue.h>`,
>    `<android/input.h>`, `<android/asset_manager.h>`, `<android/log.h>`, etc.) headers
>    (`Platform/Private/Windows/**` using pure Win32, RawInput,
>    `CreateFileW`/`SetFilePointerEx`/`ReadFile`, and `OutputDebugStringA`/`stderr`;
>    `Platform/Private/Android/**` using `android_main`, standalone NDK
>    `android_native_app_glue`, `AInputEvent`, `AAssetManager`, and
>    `__android_log_print`, packaged with `android.app.NativeActivity` and
>    `libJetEngine.so`). `Platform` sits strictly at Layer 1 depending only on `Core`
>    and `Application` (never L3 `Asset`, graphics, or gameplay).
>    `Platform/Public/PlatformPackagedBytes.h` provides pure read-only packaged
>    byte-range primitives using Core-only types; L4 `Launcher` (`LauncherApp.cpp`)
>    wraps those primitives with a thin private adapter implementing
>    `Asset::IAssetByteSource`. Native file handles, mounts, paths, errors, and
>    callbacks MUST remain private, and the adapter MUST NOT own asset identity,
>    decode/import/cook policy, residency, gameplay, or GPU resource creation.
>
> Filament, Vulkan, Win32, Android NDK, and The Forge types or headers MUST NOT
> appear in any `Public/` header or general contract (`RenderBackend`, `RenderCore`,
> `Renderer`, `Asset`, `World`, `EngineRuntime`, Framework, Projects, `Core`,
> `Application`, or `ObjectRuntime`). Framework and Projects MUST NOT depend on
> `FilamentBackend`, access native renderer or platform objects, or retain backend
> or OS handles/pointers.
>
> **M2–M6 Staged Transitional Sunset Clause**: During the staged migration across
> Milestones M2–M5, pre-existing The Forge inclusions are authorized solely to persist
> temporarily inside their already-approved legacy boundaries while each subsystem
> migrates in sequence: `Engine/Source/Runtime/Core/Public/Math.h` (`Common_3/Utilities/Math/MathTypes.h`)
> until M2.1 completes, `Engine/Source/Programs/Launcher/Private/FoundationHost/**`
> until M3/M6.1 completes, and `Engine/Source/Runtime/ForgeBackend/Private/**` plus
> legacy `GraphicsRHI` until M5/M6.2 completes (while Filament `DerivedData` caches
> and `.filamat` packaging land in M4 and `RenderBackend`/`FilamentBackend` land in
> M5). No new The Forge inclusions, headers, or public capabilities MAY be
> introduced during the transition, and complete retirement and removal of The Forge
> (`Engine/Foundation/TheForge`), `GraphicsRHI`, `ForgeBackend`, `FoundationHost`,
> `Common_3/**`, and `FoundationMath` is mandatory at M6.2/M6.3.

### 2. Accepted replacement for Principle III

Replace section `### III. Core Remains Foundational` in full with:

> ### III. Core Remains Foundational
>
> `Core` (`Engine/Source/Runtime/Core/`) MUST remain independent of graphics,
> windowing, platform OS APIs, and gameplay. Its dependencies are limited strictly to
> the pure C++17/20 standard library (zero external dependencies). It MUST NOT depend
> on any other JetEngine runtime module, `Platform`, `FilamentBackend`,
> `RenderBackend`, `Launcher`, Framework, Projects, graphics initialization,
> application startup, or own graphics, windowing, gameplay, or asset policy.
>
> `Engine/Source/Runtime/Core/Public/Math.h` owns `JetEngine::Math` directly in pure
> C++ (`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `Transform`, where
> `Mat4` is column-major 64-byte `alignas(16)` matching `filament::math::mat4f`),
> withdrawing the ADR-0006 `FoundationMath` / `Common_3/Utilities/Math/MathTypes.h`
> eight-alias exception at M2.1 (subject only to the M2–M6 Staged Transitional Sunset
> Clause in Principle II until M2.1 lands). Code that needs a higher-level concept
> MUST live in the module that owns that concept instead of expanding `Core`. A
> small, zero-external-dependency foundation prevents dependency cycles and keeps
> low-level facilities usable by every runtime configuration, including headless tools.

### 3. Accepted update to Development Workflow and Quality Gates (Review Gate 2)

Replace Review Gate item `2.` under `## Development Workflow and Quality Gates` with:

> 2. confirm dependency direction (`Project -> Framework -> Engine`, downward layer
>    flow, `Core` with zero external dependencies, and `Platform` strictly at L1
>    depending only on `Core` and `Application` with no L3 `Asset`, graphics, or
>    gameplay dependency); verify `Engine/Source/Runtime/Core/Public/Math.h` owns
>    `JetEngine::Math` with zero external dependencies (zero `FoundationMath` or
>    `Common_3/Utilities/Math/MathTypes.h` coupling after M2.1); verify strict
>    private containment of Filament/Vulkan includes inside
>    `Engine/Source/Runtime/FilamentBackend/Private/**` and Win32/Android NDK
>    includes inside `Engine/Source/Runtime/Platform/Private/**`; confirm zero
>    Filament, Vulkan, Win32, Android NDK, or The Forge types/headers leak into
>    any `Public/` header or general contract; and during the M2–M5 staged
>    transition verify that no new The Forge inclusions are introduced prior to
>    complete retirement at M6.2/M6.3;

### 4. Preservation of Historical Amendment Records

Upon Phase 1B acceptance of Constitution 5.0.0 on 2026-11-20, `.specify/memory/constitution.md` MUST:

- Record a new `## Amendment Record` for `Constitution 5.0.0` with approver identity (`Repository owner / task requester`), date (`2026-11-20`), and explicit approval evidence for all affected owner scopes, update the top-level `Sync Impact Report`, and set `**Version**: 5.0.0 | **Ratified**: 2026-08-02 | **Last Amended**: 2026-11-20`.
- Preserve verbatim under `## Amendment history` BOTH:
  1. the complete `Constitution 4.0.0` cooked-byte amendment record (`2026-10-31`, including all 5 affected-owner approval rows for `Repository owner / task requester` and the recorded approval evidence); and
  2. the complete `Constitution 3.0.0` math gateway amendment record (`2026-08-06`, including all 8 affected-owner approval rows for `Codex task requester` with `approve` evidence).

Neither historical record may be shortened, reworded, or removed when advancing to `5.0.0`.

## Compatibility impact

Advancing from Constitution `4.0.0` to `5.0.0` is a **MAJOR** incompatible governance and architectural change for the following exact reasons:

- **Withdrawal of `FoundationMath` and the ADR-0006 Core math aliases (M2.1)**: Removes `Common_3/Utilities/Math/MathTypes.h`, the `FoundationMath` / `UsesFoundationMath` build capability, the `MatrixTransform` (`::Transform3`) alias, and legacy `vectormath` spellings (`vec2`, `vec3`, `vec4`, `Quat`, `mat3`, `mat4`, `Transform3`, `AffineTransform`) across ~383 call-sites in `World`, `RenderCore`, `Renderer`, `GameFramework`, `SceneFramework`, `Sandbox`, and `ContentValidation`, migrating them to pure C++ `JetEngine::Math`.
- **Coordinate-system & projection break (M2.2)**: Replaces Left-Handed Reverse-Z (`[1, 0]`) projection generation in `RenderCore::ViewMatrices::TryMakePerspective` with **Right-Handed (`+X` right, `+Y` up, `-Z` camera forward)** and **OpenGL NDC `z in [-1, 1]`** (`-near -> -1`, `-far -> +1`, compatible with `filament::Camera::setCustomProjection`; Reverse-Z is managed internally by Filament). `ViewMatrixConventionTests` and default camera/transform fixtures in `Sandbox` and `ContentValidation` must migrate consistently.
- **Withdrawal of `FoundationHost` and Forge `IFileSystem.h` adapter exceptions (M3 / M6.1)**: Replaces `Launcher/Private/FoundationHost/**`, Forge `IApp`, `Common_3/Utilities/Interfaces/IFileSystem.h`, and `ForgeBaseActivity.java` / `libForgeGame.so` with L1 `Platform` (`Platform/Public/` + `Platform/Private/Windows/` and `Platform/Private/Android/` using `android.app.NativeActivity` + `libJetEngine.so`) and L4 `Launcher` Composition Root (`LauncherApp.cpp`) wiring `PlatformPackagedBytes` to `Asset::IAssetByteSource`.
- **Replacement of `GraphicsRHI`, `ForgeBackend`, and FSL shader variants (M4.3 / M5 / M6.2)**: Replaces low-level RHI `GraphicsRHI` (`ICommandList`, `ContentBatch`, `SceneConstants` 128-instance UBO, `PipelineHandle`, `BindingSetHandle`), `ForgeBackend`, `Engine/Foundation/TheForge`, and `CookedShaderVariant` with Scene/Resource-level ISP `RenderBackend`, Vulkan-only `FilamentBackend` (`Backend::VULKAN` + `Backend::NOOP`), and offline `matc`-compiled `.filamat` packages (`CookedMaterialPackageDesc`), while preserving `IAssetByteSource`, `AssetId`, `ContentKey`, `AssetSessionService`, `CookedPayload`, and `JETCOOK3`/`JETMESH2`.
- **Parity-first (OCP-ready) guarantee for Framework and Projects**: `GameFramework`, `SceneFramework`, `Sandbox`, and `ContentValidation` preserve 100% functional parity across `Legacy`, `PlayObjects`, and `LevelStreaming` compositions (`UnlitColor.mat`, `UnlitTextured.mat`, `JETMESH2` sectioned meshes, per-slot material overrides, `.jetmodel`, resource budgets, and automation screenshots) and complete The Forge removal before future PBR, Lights, IBL, Shadows, or glTF extensions are added via `MaterialTemplate` + `MaterialParamValue`.

### Target module, layer, and dependency topology (post-M6)

| Module / Target | Layer | Target dependencies | Ownership & boundary change |
| --- | --- | --- | --- |
| `Core` (`Engine/Source/Runtime/Core/`) | L1 | None (pure C++17/20 STL-only, 0 external deps) | Owns `JetEngine::Math` directly in `Engine/Source/Runtime/Core/Public/Math.h`; removes `FoundationMath` and `Common_3/Utilities/Math/MathTypes.h` at M2.1 |
| `Application` | L1 (header-only) | `Core` | Unchanged (`Input`, `FrameTime`, `ReloadReason`) |
| `Platform` (`Engine/Source/Runtime/Platform/`) | L1 | `Core`, `Application` (no L3 `Asset`, graphics, or gameplay) | Bridge/DIP: `Platform/Public/` (`PlatformWindowDesc.h`, `IPlatformWindow.h` with opaque `std::uintptr_t NativeWindowHandle()`, `PlatformLifecyclePolicy.h`, `IPlatformApplication.h`, `PlatformPackagedBytes.h`, `PlatformLog.h`, `PlatformInput.h`) vs `Platform/Private/Windows/` & `Platform/Private/Android/` (`android.app.NativeActivity` + `libJetEngine.so`); all OS/NDK includes strictly in `Platform/Private/**` |
| `ObjectRuntime` | L2 | `Core` | Unchanged |
| `Asset` | L3 | `Core` | Replaces `CookedShaderVariant` with `CookedMaterialPackageDesc` (`.filamat`) at M4.3; preserves `IAssetByteSource`, `AssetId`, `ContentKey`, `AssetSessionService`, `CookedPayload`, `JETCOOK3`/`JETMESH2` |
| `RenderBackend` (`Engine/Source/Runtime/RenderBackend/`) | L3 | `Core` | Replaces `GraphicsRHI`; 4 narrow ISP interfaces (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`) + 1 facade (`IRenderBackend`) + `RenderBackendTypes.h` |
| `FilamentBackend` (`Engine/Source/Runtime/FilamentBackend/`) | L3 | `Core`, `RenderBackend` | Replaces `ForgeBackend`; public factory `CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false)` in `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h`; Vulkan-only (`Backend::VULKAN`) on Windows & Android + `Backend::NOOP` for headless tests; all Filament/Vulkan includes strictly in `FilamentBackend/Private/**` |
| `RenderCore` | L3 | `Core`, `Asset`, `RenderBackend` | Replaces `GraphicsRHI` edge with `RenderBackend`; keeps `RenderScene`, `GpuContentStore`, `ContentPin`, `ViewMatrices` (RH + OpenGL NDC `[-1, 1]`) |
| `Renderer` | L3 | `Core`, `RenderBackend`, `RenderCore` | Replaces `GraphicsRHI` edge with `RenderBackend`; `SceneRenderer` submits reusable `std::vector<RenderDrawItem>` via `ISceneSubmitter::SubmitScene` |
| `EngineRuntime` | L4 | `Core`, `Application`, `ObjectRuntime`, `World`, `RenderBackend`, `RenderCore`, `Renderer`, `Asset` | Replaces `GraphicsRHI` edge with `RenderBackend` |
| `Launcher` | L4 (Composition Root Program) | `Core`, `Application`, `Platform`, `ObjectRuntime`, `World`, `RenderBackend`, `EngineRuntime`, `FilamentBackend`, `Asset`, `Sandbox`, `ContentValidation` | Removes `FoundationHost/**`, `GraphicsRHI`, `ForgeBackend`; wires `Platform` + `FilamentBackend` + `EngineRuntime` + thin private `IAssetByteSource` adapter over `PlatformPackagedBytes` in `LauncherApp.cpp` |
| `TestSupport` (`Engine/Tests/`) | Test-only | Target test graph (`RenderBackend` contracts) | `NullRenderBackend` & `ResidencyTestBackend` replace `NullGraphicsDevice` & `ResidencyTestDevice` |

## Migration plan (M1–M6)

The migration follows the 6 Milestones (16 Sub-milestones) defined in the [Filament migration plan](../../../Docs/Plans/filament-migration-plan.md). Phase 1A produced the non-authoritative proposals (`0002` and `ADR-0029`–`0032`). Phase 1B acceptance is recorded on `2026-11-20`, authorizing authoritative documentation synchronization (`Constitution 5.0.0`, `ADR-0029`–`0032`, `Decisions/README.md`, architecture docs, and module READMEs) as accepted target contracts; M2–M6 runtime implementation and Windows/Android Vulkan device evidence remain separate gates.

| Milestone | Sub-milestones | Scope and target deliverables | Exit gate |
| --- | --- | --- | --- |
| **M1: Governance, Constitution 5.0.0 & ADRs** | M1.1–M1.3 | Phase 1A (`0002` and `ADR-0029`–`0032` proposals) and explicit repository-owner acceptance recorded `2026-11-20`; Phase 1B (M1.3) adopts Constitution `5.0.0`, accepts `ADR-0029`–`0032`, and synchronizes `Decisions/README.md`, architecture docs (`01`, `02`, `03`, `09`), and module READMEs (`Platform`, `RenderBackend`, `FilamentBackend`) while distinguishing accepted target contracts from pre-M2/M6 implemented source. | Explicit repository-owner acceptance recorded `2026-11-20` + `test_adr_status.py` & `verify-documentation.py` pass |
| **M2: Pure C++ `Core/Math` & Right-Handed Convention** | M2.1–M2.2 | M2.1: implement pure C++ `JetEngine::Math` in `Engine/Source/Runtime/Core/Public/Math.h` (`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4` 64B `alignas(16)`, `Transform`), remove `Common_3/Utilities/Math/MathTypes.h` & `FoundationMath`/`UsesFoundationMath`, migrate ~383 call-sites, keep `EntityTransform.h` TRS/hierarchy order, replace `ForgeMathConventionTests.cpp` with `CoreMathConventionTests.cpp`. M2.2: update `RenderCore::ViewMatrices` (`rcond > 2^-17` preserved; RH `+X/+Y/-Z`, OpenGL NDC `[-1, 1]`), `ViewMatrixConventionTests.cpp`, and `Sandbox`/`ContentValidation` camera fixtures. | `FoundationMath` removed; `Core`, `World`, `RenderCore`, `Framework` tests pass |
| **M3: Activate L1 `Platform` Module** | M3.1–M3.4 | M3.1: `Platform/Public/` (`PlatformWindowDesc.h`, `IPlatformWindow.h`, `PlatformLifecyclePolicy.h`, `IPlatformApplication.h`, `PlatformPackagedBytes.h`, `PlatformLog.h`, `PlatformInput.h`). M3.2: `Platform/Private/Windows/` (Win32 + RawInput + `CreateFileW`/`SetFilePointerEx`/`ReadFile` + `OutputDebugStringA`/`stderr`). M3.3: `Platform/Private/Android/` (`android_main` + standalone `android_native_app_glue` + `AInputEvent` + `AAssetManager` + `__android_log_print`; `android.app.NativeActivity` + `libJetEngine.so` replacing `ForgeBaseActivity.java`). M3.4: register `Platform` & `PlatformTests` in `JetEngineModules.psd1`. | `PlatformTests` and L1 boundary checks pass on Win32 & Android build graph |
| **M4: Filament Build Cache & Material Pipeline** | M4.1–M4.3 | M4.1: `Engine/Foundation/Revisions/filament.psd1` (pinned `google/filament` tag/commit, NDK r26d/r27+, Vulkan-only CMake flags) + `Scripts/Build/BuildFilamentFoundation.ps1` caching into disposable `DerivedData/Foundation/Filament/<CacheKey>/` (Win64 Debug `/MDd` + `.pdb`, Win64 Release `/MD`, `matc.exe`, Android `arm64-v8a` Debug/Release); update prerequisite checks. M4.2: `Engine/Content/Materials/UnlitColor.mat` & `UnlitTextured.mat` + `Scripts/Build/CompileFilamentMaterials.ps1` -> `Intermediate/<Platform>/CompiledMaterials/*.filamat` + SHA-256 manifest. M4.3: replace `CookedShaderVariant` with `CookedMaterialPackageDesc` in `Asset`/`AssetCooker`/cooker scripts (`Cooked/Materials/`). | Prebuilt Filament caches + `matc.exe` + deterministic `AssetFormatTests` pass |
| **M5: `RenderBackend` ISP & `FilamentBackend`** | M5.1–M5.3 | M5.1: create `Engine/Source/Runtime/RenderBackend/` (`RenderBackendTypes.h`, `IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`, `IRenderBackend`). M5.2: migrate `RenderCore` (`GpuContentStore`), `Renderer` (`SceneRenderer` reusing `std::vector<RenderDrawItem>`), `EngineRuntime`, `HeadlessHost`, and create `NullRenderBackend` & `ResidencyTestBackend`. M5.3: implement `Engine/Source/Runtime/FilamentBackend/` (`Public/FilamentRenderBackend.h`, private `FilamentMathBridge`, `FilamentDevice`, `FilamentResourceManager`, `FilamentSceneSync`, `FilamentDiagnostics`, `FilamentBackendTests` using `Backend::NOOP`). | All headless suites + `FilamentBackendTests` (`Backend::NOOP`) pass |
| **M6: `Launcher` Composition Root, Forge Removal & Acceptance** | M6.1–M6.3 | M6.1: rewrite `Launcher` (`LauncherApp.cpp`) wiring `Platform` + `FilamentBackend` + `EngineRuntime` + thin `IAssetByteSource` adapter, preserving automation hooks, and delete `Launcher/Private/FoundationHost/**`. M6.2: delete `GraphicsRHI`, `ForgeBackend`, `Engine/Foundation/TheForge`, `Engine/Content/Shaders/Unlit/**`, `NullGraphicsDevice.h`, `ResidencyTestDevice.h`, and update Windows/Android build manifests & generators. M6.3: update `verify-foundation-boundary.ps1`, retire `verify-forge-math-governance.ps1` -> `verify-foundation-governance.ps1`, update `JetEngineValidation.psd1`, and run full verification. | Green Win64 Vulkan + Android Vulkan builds, full validation matrix, screenshots, `p1-resource-profile`, and governance locks pass |

## Required authoritative-architecture updates

Following the explicit repository-owner acceptance recorded on `2026-11-20` for all affected scopes, Phase 1B (M1.3) and M6.3 synchronize the following authoritative files (clearly distinguishing accepted target contracts from pre-M2/M6 implemented source; M2–M6 implementation and device evidence remain separate gates):

1. **Constitution & Proposals (Phase 1B)**:
   - [`.specify/memory/constitution.md`](../constitution.md): advance `4.0.0` to `5.0.0`, update `Sync Impact Report` and `Last Amended` (`2026-11-20`), insert the `Constitution 5.0.0` Amendment Record, apply Principle II, Principle III, and Review Gate 2 replacements, and preserve verbatim both `Constitution 4.0.0` (5 approval rows) and `Constitution 3.0.0` (8 approval rows) under `## Amendment history`.
   - This amendment (`.specify/memory/proposals/0002-filament-platform-core-math.md`): transitioned to `Accepted` on `2026-11-20` with recorded approval date and evidence.
2. **ADR Index & Decisions (Phase 1B)**:
   - [`Docs/Architecture/Decisions/README.md`](../../../Docs/Architecture/Decisions/README.md): transition `ADR-0029`–`ADR-0032` from `Proposed` to `Accepted`, update the foundation summary note, and append exact supersession lineage to `0002`, `0004`, `0005`, `0006` (full), `0009`, `0010`, `0015`, `0016`, `0017`, `0019`, and `0020` without altering accepted predecessor bodies.
   - [ADR-0029](../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md), [ADR-0030](../../../Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md), [ADR-0031](../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md), and [ADR-0032](../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md): transition `Status` from `Proposed` to `Accepted` and populate their approval gate tables.
3. **Architecture Core Docs & Module READMEs (Phase 1B / M1.3, distinguishing target contracts until M2–M6 implement them)**:
   - [Architecture overview](../../../Docs/Architecture/01-architecture-overview.md)
   - [Module map](../../../Docs/Architecture/02-module-map.md)
   - [Dependency rules](../../../Docs/Architecture/03-dependency-rules.md)
   - [Runtime layers](../../../Docs/Architecture/09-runtime-layers.md)
   - [Platform README](../../../Engine/Source/Runtime/Platform/README.md) (activate L1 Win32 + Android NDK contract)
   - New module contracts: `Engine/Source/Runtime/RenderBackend/README.md` and `Engine/Source/Runtime/FilamentBackend/README.md`
   - Synchronized module boundary docs (aligned across M1.3 and M2–M6 retirement): `Engine/Foundation/README.md`, `Engine/Source/Runtime/Core/README.md`, `Engine/Source/Runtime/README.md`, `Engine/Source/Programs/Launcher/README.md`, `Engine/Tests/README.md`, `Framework/README.md`, `Tests/README.md`.
4. **Governance & Boundary Verification Transition (Phase 1B & M6.3)**:
   - During Phase 1A, [`Tests/Architecture/verify-forge-math-governance.ps1`](../../../Tests/Architecture/verify-forge-math-governance.ps1) remained green with `.specify/memory/constitution.md` at `4.0.0` and `0002` + `ADR-0029`–`0032` in `Proposed` status. Upon Phase 1B acceptance (`2026-11-20`) and across the M2–M6 transition, governance verification enforces Constitution `5.0.0` while preserving verbatim the `3.0.0` and `4.0.0` amendment records.
   - At M6.3 (after Forge source, `GraphicsRHI`, `ForgeBackend`, `FoundationHost`, and `FoundationMath` are removed at M6.2), [`Tests/Architecture/verify-foundation-boundary.ps1`](../../../Tests/Architecture/verify-foundation-boundary.ps1) is updated to enforce `FilamentBackend/Private/**` and `Platform/Private/**` containment and ban all `Common_3/` and `TheForge` includes, and `verify-forge-math-governance.ps1` is retired/replaced by `Tests/Architecture/verify-foundation-governance.ps1` (verifying Constitution `5.0.0`, verbatim preservation of `3.0.0` and `4.0.0` amendment records, `ADR-0029`–`0032`, and `Core/Public/Math.h` zero-external-dependency ownership).

## Affected owner scopes

| Affected owner scope | Approver | Recorded status |
| --- | --- | --- |
| Constitution and architecture policy | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| Core and Engine-owned Math (`JetEngine::Math`) | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| Platform L1 (Win32 / Android NDK & Packaged Bytes) | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| `RenderBackend`, `RenderCore`, `Renderer`, and `FilamentBackend` | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| `Asset`, `AssetCooker`, and Filament Material Pipeline (`.mat` / `.filamat`) | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| `Launcher` Composition Root and Windows / Android Build Graphs | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| `GameFramework`, `SceneFramework`, and Project Consumers (`Sandbox` / `ContentValidation`) | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |
| Architecture and Test Governance | Repository owner / task requester | Accepted 2026-11-20; explicit chat approval |

Approval evidence: `Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.` Acceptance authorizes target contracts and documentation synchronization; M2–M6 implementation and Windows/Android Vulkan device evidence remain separate gates.

## Verification and removal

### Automated governance, boundary, and unit verification

- **Phase 1A & Phase 1B documentation/governance baseline**: Phase 1A passed `test_adr_status.py`, `verify-documentation.py`, [`verify-forge-math-governance.ps1`](../../../Tests/Architecture/verify-forge-math-governance.ps1), and [`verify-foundation-boundary.ps1`](../../../Tests/Architecture/verify-foundation-boundary.ps1) `-RunFixtureTests -RequireProductionEntry` with `.specify/memory/constitution.md` at `4.0.0`; Phase 1B documentation synchronization (`2026-11-20`) verifies `test_adr_status.py` and `verify-documentation.py` pass across Constitution `5.0.0`, `ADR-0029`–`0032`, `Decisions/README.md`, architecture docs, and module READMEs while M2–M6 implementation gates remain separate.
- **Negative boundary fixtures (updated progressively at M2.1, M3.4, M5.3, M6.3)**:
  - Reject `#include <filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, or `<vulkan/...>` anywhere outside `Engine/Source/Runtime/FilamentBackend/Private/**`.
  - Reject Win32 or Android NDK includes anywhere outside `Engine/Source/Runtime/Platform/Private/**`.
  - Reject any `Common_3/**`, `TheForge`, or `FoundationMath` includes/capabilities after M2.1 (for math) and across the entire repo after M6.2.
  - Reject Filament, Vulkan, Win32, Android NDK, or The Forge types/headers in any `Public/` header or general contract (`RenderBackend`, `RenderCore`, `Renderer`, `Asset`, `World`, `EngineRuntime`, `GameFramework`, `SceneFramework`, `Sandbox`, `ContentValidation`, `Core`, `Application`, `ObjectRuntime`).
  - Enforce L1 `Platform` dependencies (`Core`, `Application` only—no L3 `Asset`, graphics, or gameplay) and L1 `Core` zero-external-dependency purity.
  - Enforce a single production entry point (`Platform/Private/**` bridged into `Launcher/Private/LauncherApp.cpp`).
- **Subsystem and parity suites**:
  - **M2 (`Core` & `RenderCore`)**: `CoreMathConventionTests`, `MathPublicContractCompile`, and `ViewMatrixConventionTests` verify `sizeof(Mat4) == 64`, `alignof(Mat4) == 16`, column-major layout, `translation * rotation * scale`, `parentWorld * childLocal`, Right-Handed `+X/+Y/-Z`, OpenGL NDC `z in [-1, 1]`, and Gauss-Jordan `rcond > 2^-17` checks.
  - **M3 (`Platform`)**: `PlatformTests` (`PlatformLifecyclePolicyTests`, `CookedByteReadWorkerTests`, `InputSampleAssemblerTests`, `NativeInputBufferTests`, `NativeInputAdapterTests`, `PackagedByteSourceTests`) verify Win32/Android lifecycle, bounded 256-event/10-contact input, and read-only path-traversal-checked byte reading.
  - **M4 (`Asset` & Filament cache)**: `AssetFormatTests`, `CompileFilamentMaterials.ps1` + `AssetCooker` deterministic SHA-256 tests, `verify-generated-output.ps1`, and Windows-without-Android prerequisite isolation.
  - **M5 (`RenderBackend` & `FilamentBackend`)**: `FilamentBackendTests` using `Backend::NOOP` (`CreateFilamentRenderBackend(deviceEpoch, true)`) plus `NullRenderBackend` and `ResidencyTestBackend` LSP parity tests across all headless suites (`RenderCoreTests`, `RendererTests`, `EngineRuntimeTests`, `WorldTests`, `GameFrameworkTests`, `SceneFrameworkTests`).
  - **M6 (Win64 Vulkan & Android Vulkan production matrix)**: `entry-lifecycle-smoke.ps1`, `render-surface-reload.ps1`, `gpu-production-windows.ps1`, `mesh-model-production-windows.ps1`, `p1-resource-profile.ps1 -Platform Windows`, `BuildJetEngineAndroid.ps1`, and `android-package-validation.ps1` across `Sandbox` and `ContentValidation` (`Legacy`, `PlayObjects`, `LevelStreaming`), verifying screenshots and resource budgets before final Forge deletion.

### Rollback and removal strategy

- **Before M2 (post-Phase 1B acceptance, prior to implementation)**: Phase 1B acceptance is recorded on `2026-11-20` while M2–M6 code and build-script implementation remain separate gates; reverting before M2 code changes requires recording a superseding revert ADR and constitution amendment restoring `4.0.0` rules without rewriting accepted history.
- **During/After M2–M6**: Because each milestone isolates a clean architectural layer (`Core/Math` at M2 -> `Platform` at M3 -> `DerivedData`/`.filamat` at M4 -> `RenderBackend`/`FilamentBackend` at M5 -> `Launcher`/Forge removal at M6), pre-M6.2 rollback reverts only the uncommitted/in-progress milestone while preserving already-verified standalone layers (`Core/Math`, `Platform`). After M6.2 deletes The Forge, any future backend replacement swaps only `FilamentBackend` behind `RenderBackend` and updates `LauncherApp.cpp` under a new superseding ADR and constitution amendment without changing `RenderCore`, `Renderer`, `World`, Framework, or Projects.

## Alternatives

1. **Retain The Forge and patch around `FoundationHost`/`GraphicsRHI`/`FoundationMath`**: Rejected because it preserves tight `IApp` lifecycle coupling, D3D12/Forge shader dialects, `Common_3/Utilities/Math/MathTypes.h` leakage into `Core`, and Forge-specific math/projection impedance.
2. **Emulate `GraphicsRHI` low-level `ICommandList`/`ContentBatch` directly over Filament**: Rejected because Filament is a scene/renderable/material engine rather than an explicit command-list RHI; wrapping command-list semantics over Filament creates high impedance mismatch, wastes UBO batching, and obscures Filament lifetime management.
3. **Place Win32/Android NDK IO directly in `Asset` or keep it inside `Launcher/Private/FoundationHost`**: Rejected because OS/NDK APIs in `Asset` violate L3 platform-independence, whereas keeping them in `FoundationHost` leaves OS lifecycle/input/IO bound to Forge's `IApp` instead of an L1 Bridge/DIP `Platform` module.
4. **Expose `filament::math::mat4f` through a Core public gateway alias (like ADR-0006)**: Rejected because it reintroduces an external L0 dependency into L1 `Core`, forces Filament headers onto headless tools and public contracts, and violates Principle III's standalone STL-only Core invariant.
5. **Enable multiple Filament backends (OpenGL ES, Metal, D3D11) in addition to Vulkan**: Rejected because it multiplies `DerivedData` build size, `matc` material variants, and platform verification surface without benefit on JetEngine's Windows and Android target platforms.

## References

- [JetEngine Constitution](../constitution.md)
- [Accepted amendment for read only cooked content adaptation (0001)](0001-cooked-content-byte-source.md)
- [Filament migration plan](../../../Docs/Plans/filament-migration-plan.md)
- [ADR-0029: Platform runtime module and Composition Root Launcher](../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md)
- [ADR-0030: Engine-owned Core math and Right-Handed convention](../../../Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md)
- [ADR-0031: Scene/resource RenderBackend (ISP) and Vulkan-only FilamentBackend](../../../Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md)
- [ADR-0032: Filament material pipeline and DerivedData build cache](../../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md)
- [Architecture decisions index](../../../Docs/Architecture/Decisions/README.md)
- Superseded / partially superseded decisions: [ADR-0002](../../../Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md), [ADR-0004](../../../Docs/Architecture/Decisions/0004-use-foundation-application-host.md), [ADR-0005](../../../Docs/Architecture/Decisions/0005-foundation-android-host.md), [ADR-0006](../../../Docs/Architecture/Decisions/0006-public-forge-math-gateway.md), [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md), [ADR-0010](../../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md), [ADR-0015](../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md), [ADR-0016](../../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md), [ADR-0017](../../../Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md), [ADR-0019](../../../Docs/Architecture/Decisions/0019-use-private-native-input-adapters.md), [ADR-0020](../../../Docs/Architecture/Decisions/0020-acquire-native-physical-keyboard-input.md)
- Preserved render/model decisions: [ADR-0022](../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md), [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
- [Architecture overview](../../../Docs/Architecture/01-architecture-overview.md), [Module map](../../../Docs/Architecture/02-module-map.md), [Dependency rules](../../../Docs/Architecture/03-dependency-rules.md), [Runtime layers](../../../Docs/Architecture/09-runtime-layers.md)
- [Platform README](../../../Engine/Source/Runtime/Platform/README.md)
- [Forge math governance verifier](../../../Tests/Architecture/verify-forge-math-governance.ps1) and [Foundation boundary verifier](../../../Tests/Architecture/verify-foundation-boundary.ps1)
