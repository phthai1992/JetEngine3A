# Architecture overview

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-20.

Status: maintained under [Constitution 5.0.0](../../.specify/memory/constitution.md) and the [accepted decisions](Decisions/README.md).

JetEngine has three product areas. Engine owns technical capabilities;
Framework owns reusable gameplay semantics; Projects own concrete rules, content
and configuration. Use [runtime layers](09-runtime-layers.md) to place a responsibility
and the [module map](02-module-map.md) to select its owner.

## Implemented capabilities

| Area | Current behavior |
| --- | --- |
| Application | One Launcher, session/surface separation, ordered native input |
| Identity/simulation | Explicit typed objects, one World, slot entities, transforms and technical Level groups |
| Content | Deterministic host cooking, bounded async scoped bytes, checked catalogs |
| Rendering | Extracted leased packets, reverse-Z, explicit GPU pins/fences |
| Gameplay | PlayGame/PlayObject hooks, checked borrows and Level manager |
| Authoring | Level-v2 roots, codecs, guarded migration, data-only preload and dynamic streaming |
| Consumers | Independent Sandbox and ContentValidation; Legacy, PlayObjects and LevelStreaming compositions |

EngineRuntime owns session sequencing and one World through WorldContext. World
pushes technical render values down into RenderCore; Renderer never traverses
simulation/gameplay. GameFramework adapts public native contracts privately;
SceneFramework owns semantic documents/plans. No Engine module depends on Framework.
Launcher owns the application source across resets and injects graphics/byte IO.

## Boundaries

**Implemented architecture (Constitution 5.0.0 & ADR-0029–0032, M1–M6 complete):**
- **L0/L3 Rendering (`ADR-0031`, `ADR-0032`)**: Google Filament (Vulkan-only on Windows & Android, plus `Backend::NOOP` for headless tests) is compiled into disposable `DerivedData/Foundation/Filament/<CacheKey>/` caches with offline `matc`-compiled `.filamat` material packages (`CookedMaterialPackageDesc`). All `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>` includes are locked strictly inside `Engine/Source/Runtime/FilamentBackend/Private/**`; scene/resource-level ISP `RenderBackend` (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`, and facade `IRenderBackend`) replaces the retired low-level RHI.
- **L1 Math & Coordinate Convention (`ADR-0030`)**: `Engine/Source/Runtime/Core/Public/Math.h` owns pure C++17/20 STL-only `JetEngine::Math` (zero external dependencies, column-major 64-byte `alignas(16)` `Mat4`), with projections and scenes standardized on Right-Handed (`+X` right, `+Y` up, `-Z` forward) and OpenGL NDC `[-1, 1]`.
- **L1 Platform & L4 Launcher (`ADR-0029`)**: `Platform` sits at L1 (`Core`, `Application` dependencies only) with a Bridge/DIP split (`Platform/Public/` vs `Platform/Private/Windows/` Win32 + RawInput and `Platform/Private/Android/` NDK `android_native_app_glue` + `android.app.NativeActivity` + `libJetEngine.so`), locking Win32/NDK headers inside `Engine/Source/Runtime/Platform/Private/**` and narrowing `Launcher` to an L4 Composition Root (`LauncherApp.cpp`) adapting `PlatformPackagedBytes` to `Asset::IAssetByteSource`.

Ownership and failure protocols live in [current contracts](Contracts/README.md)
and [runtime lifecycle](04-runtime-lifecycle.md). Limits are aggregate; safe
preflight preserves old publication, unsafe cleanup retains owners, and logical
close does not imply GPU retirement. Generated output is disposable and ignored.

## Planned boundaries and evidence

`Platform`, `RenderBackend`, and `FilamentBackend` are active implemented modules (`ADR-0029`, `ADR-0031`). PhysicsCore, AudioCore, CharacterFramework, ScriptingFramework,
ProjectTool and ShaderCompiler remain unscheduled planned boundaries. World:Object stage 3,
a component runtime, editor, GC/reflection/codegen, seamless/network travel
and automatic spatial streaming are not implemented by the current contracts.
ADR-0027 accepts the L6 component/Level-v3 target; Feature 014 still owes its
implementation, measured aggregate layout and independent consumer/platform evidence.
Unreal informs vocabulary/layering only, per [references](06-architecture-references.md).

Windows and selected MuMu historical acceptance covers the two actual consumers.
It does not establish physical ARM64, thermal/battery, TSan or OS TERM/INIT evidence.
Use [validation](../Validation/README.md) and [history](../../specs/README.md) for scope.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented and verified in scoped Windows D3D12 + selected MuMu Android Vulkan coverage.**

Feature 015 adds named material slots and triangle sections (`JETMESH2`/`JETCOOK3`), immutable complete render selections, `.jetmodel` (`Model-v1`), opt-in Level semantic schema `4`, and prepared single-owner model composition while preserving one World, handle-based ownership, existing runtime layers, and exact Forge containment.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Current guides and scoped evidence live at [mesh and model authoring](../Guides/mesh-and-model-authoring.md) and [Feature 015 traceability](../../specs/015-mesh-model-composition/evidence/traceability.md).
