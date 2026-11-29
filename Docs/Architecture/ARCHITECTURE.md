# JetEngine Architecture

Authoritative layering, module DAG, coordinate conventions, and runtime lifecycle under [RULES.md](RULES.md) (Constitution 5.0.0) and [accepted ADRs](Decisions/README.md).

## 1. Runtime Layers (L0–L7)

| Layer | Modules / Scope | Responsibility |
| --- | --- | --- |
| **L7 Game** | `Sandbox` (`Projects/`) | Game-specific rules, content, config, and entry composition |
| **L6 Gameplay** | `GameFramework`, `SceneFramework` (`Framework/`) | `PlayObject`/`PlayComponent` lifecycle, `PlayLevelManager`, Level/Model codecs & retained plans |
| **L5 World** | `World` (`Engine/`) | Slot-based `EntityId` storage, hierarchy/transforms, technical `LevelId` groups, render extraction |
| **L4 App Runtime** | `EngineRuntime`, `Launcher` (`Engine/`) | One simulation `World`, frame phases, session/history; `Launcher` Composition Root |
| **L3 Services** | `Asset`, `RenderBackend`, `FilamentBackend`, `RenderCore`, `Renderer` (`Engine/`) | Cooked bytes/residency, ISP render contracts, Vulkan/NOOP Filament backend, GPU store, frame submission |
| **L2 Object Runtime** | `ObjectRuntime` (`Engine/`) | Explicit typed ownership (`ObjectId`, `ObjectTable`, `ClassRegistry`), no GC/RC/reflection |
| **L1 Core & Platform** | `Core`, `Application`, `Platform` (`Engine/`) | Pure C++ STL-only math/result (`Core`), input/time (`Application`), Win32/Android NDK host & packaged bytes (`Platform`) |
| **L0 Foundation** | Google Filament (Vulkan / NOOP in `DerivedData`), Win32 / Android NDK | External foundation libraries cached in `DerivedData`; zero Forge dependencies |

Host-only tools (`AssetCooker`, `WorldLevelTool`) live outside the runtime loop and never enter shipped binaries. Planned unscheduled boundaries: `PhysicsCore`, `AudioCore` (L3), `CharacterFramework`, `ScriptingFramework` (L6).

## 2. Module DAG & Allowed Edges

The single source of truth for compile-time module edges and targets is `Scripts/Build/JetEngineModules.psd1` (inspect live via `python Tools/Agent/je-query.py map`).

- **Direction**: `Project (L7) -> Framework (L6) -> Engine (L5..L1)` strictly downward, with one sanctioned owner edge: L4 `EngineRuntime -> L5 World`. `World` never depends on `EngineRuntime`.
- **Encapsulation**: one module MUST NOT include another module's `Private/` headers.
- **L1 purity**: `Core` has zero external or JetEngine dependencies; `Platform` depends ONLY on `Core` and `Application` (never `Asset`, graphics, or gameplay). L4 `Launcher` bridges `PlatformPackagedBytes` to `Asset::IAssetByteSource`.
- **L3 isolation**: `RenderBackend`, `RenderCore`, and `Renderer` never depend on `World`, `GameFramework`, or `FilamentBackend`. Only `Launcher` (and `FilamentBackend` tests) links `FilamentBackend`.
- **Upward callbacks**: `Platform` calls `Launcher` (`IPlatformAppHooks`) and `EngineRuntime` calls game code (`IGameInstance`) via lower-owned interfaces without reversing compile edges.
- **No UObject/GC/codegen**: Unreal is a layering and vocabulary reference only ([ADR-0008](Decisions/0008-handle-based-entity-core.md)); entities remain contiguous 12-byte handle slots (`EntityId`).

## 3. Coordinate & Math Conventions

- **Owner**: `Engine/Source/Runtime/Core/Public/Math.h` (`JetEngine::Math` — pure C++ STL-only, `alignas(16)` 64-byte `Mat4` matching `filament::math::mat4f`, [ADR-0030](Decisions/0030-engine-owned-core-math-and-right-handed-convention.md)).
- **System**: Right-Handed world space, column-vector transforms (`M * v`), radians for all angles, OpenGL NDC depth `z in [-1, 1]` (Vulkan clip-space handled privately by Filament).
- **Validation**: reject NaN/Inf transforms, invalid FOV (`!(0 < fov < pi)`), and invalid near/far (`!(0 < near < far)`) explicitly ([ADR-0018](Decisions/0018-reject-invalid-runtime-time-and-view-values.md)).

## 4. Runtime Lifecycle & Frame Phases

### Session & Surface Lifetimes

`Initialize -> LoadRenderSurface -> Frame Loop -> UnloadRenderSurface -> FinalizeShutdown`

- **Surface vs Session**: SwapChain resize/minimize/restore (Win32) or `TERM_WINDOW`/`INIT_WINDOW` (Android) unloads and reloads the presentation surface with strictly increasing `surfaceGeneration` while session, `World`, and pending level preparation survive.
- **One simulation World**: `EngineRuntime` owns one `WorldContext`. `OpenLevel` preflights main + `<= 3` initial streams before irreversible close. Old populations close in reverse admission order (persistent last) with all `OnStop` hooks preceding all `OnRelease` hooks; certified drain is required before World release.
- **GPU retirement**: CPU handle release is decoupled from GPU resource destruction; `GpuContentStore` and `FilamentResourceManager` retire buffers/textures/materials only after real `filament::Fence` completion ([ADR-0015](Decisions/0015-gpu-resource-retirement-and-binding-contracts.md), [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md)).

### Ordered Frame Phases

1. `BeginFrame` — validate frame timing (`FrameTime`).
2. `Input` — commit one immutable `InputSnapshot` on the main thread.
3. `WorldTransition` — apply queued World/Level transitions, visibility commits, and completed async preparations after author stacks unwind.
4. `Tick` — run managed gameplay and `PlayComponent` cohorts (`Prepare -> Start -> Update`); failed Tick suppresses new render publication.
5. `DeferredRelease` — flush object/component removals, entity release, and transform settlement.
6. `Extract` — extract settled `World` drawables into an immutable leased `RenderScene` packet (renderer never traverses gameplay).
7. `Render` — sync `RenderScene` into Filament scene/renderables via `ISceneSubmitter` and issue draw.
8. `Present` — present frame and advance GPU fence watermarks.
9. `EndFrame` — finalize per-frame diagnostics and lease retirement.

## 5. Placement & Extraction Checklist

Before placing new code or proposing a new shared abstraction:

1. **Lifetime**: session/phase sequencing -> L4; World/entity slots -> L5; one-frame values -> producing layer.
2. **Meaning**: reusable gameplay policy -> L6; game-specific rules/content -> L7.
3. **Service**: simulation-independent technical capability -> L3; foundation value/OS bridge -> L1.
4. **Ownership**: document single owner, borrow invalidation, shutdown/failure behavior, and thread affinity.
5. **Two-consumer gate**: extract shared engine/framework machinery only after two independent consumers or an accepted ADR justify the boundary.

Detailed subsystem guarantees live in [Contracts/README.md](Contracts/README.md) and [resource-budgets.md](../Validation/resource-budgets.md).
