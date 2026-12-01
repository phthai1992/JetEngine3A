# ADR-0036: Pluggable Runtime Subsystem Registry and ISP-Segregated Game Contracts
- Status: Proposed
- Date: 2026-12-01
- Owners: `EngineRuntime`, `Launcher`, `GameFramework`, `Sandbox`
- Supersedes: partially ADR-0007 (decomposes `EngineRuntime` internal session/world/content orchestration), ADR-0024 (narrows `IGameInstance` to core lifecycle hooks), ADR-0025 (moves level-preparation and additive-level hooks off `IGameInstance` onto optional capability interfaces), ADR-0029 (extends `Launcher` Composition Root wiring to `SubsystemRegistry`)

## Context
`Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` has grown to 2,492 LOC (the single highest-churn file in the repository, 28 commits), exposing ~50 public methods, 19 public header includes, and two 9-parameter constructors. Simultaneously, `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` has accumulated 33 virtual methods (~20 internal level-preparation, additive-level, and cleanup-retry hooks with default `Unsupported` stubs). Adding planned AA/AAA runtime subsystems (`PhysicsCore`, `AudioCore`, Animation, Scripting) currently requires mutating `EngineRuntime` constructors, frame-phase code, and `GameInstanceContext`.

## Decision
1. **Explicit Core State Machine Preserved, Internally Decomposed**:
   - Keep `EngineRuntime`'s safety-critical Session/Surface lifecycle (Win32 resize/minimize, Android `TERM_WINDOW`/`INIT_WINDOW` surface generations), `WorldContext` atomic open/close preflight, and ordered 9-phase frame loop **explicit and statically sequenced** (never hidden behind dynamic priority sorting) to guarantee deterministic Vulkan/Android teardown.
   - Replace the two 9-parameter constructors with a single immutable `EngineRuntimeConfig` descriptor struct.
   - Decompose `EngineRuntime` internals into focused private coordinators (`SessionLifecycle`, `LevelTransitionCoordinator`, `ContentRetentionCoordinator`) and narrow `EngineRuntime.h` public includes (prefer forward declarations and focused sub-headers).
2. **Fixed-Capacity `SubsystemRegistry` & `IEngineSubsystem` for Pluggable Services**:
   - Introduce `IEngineSubsystem` (narrow contract: `Initialize`, `Shutdown`, `OnWorldOpened`, `OnWorldClosing`, `OnPhase(FramePhase, SubsystemFrameContext&)`, `PhaseMask()`) and a fixed-capacity `SubsystemRegistry` (`kMaxEngineSubsystems = 16`, indexed by dense `SubsystemTypeId` for **O(1) direct array lookup**, zero `std::unordered_map`, zero heap allocation during frames).
   - `Launcher` (Composition Root) wires built-in and optional runtime subsystems (`PhysicsCore`, `AudioCore`, Animation, user game subsystems) once before `EngineRuntime::Initialize`.
   - `EngineRuntime` dispatches only to subsystems whose `PhaseMask()` includes the active `FramePhase` (coarse ~1 virtual call per active subsystem per phase), initializes in registration order, and shuts down in strict reverse registration order before graphics/platform teardown.
   - `GameInstanceContext` exposes typed `Subsystem<T>()` lookup via `SubsystemRegistry` instead of adding a new raw pointer field for every future engine module.
3. **ISP-Segregated `IGameInstance` (Mirroring ADR-0031)**:
   - Narrow `IGameInstance` to core game-developer lifecycle hooks (`<= 10` virtual methods: `OnInit`, `InitialWorldDesc`, `OnWorldReady`, `OnTick`, `OnWorldClosing`, `OnShutdown`, `QueryViewpoint`, and capability query).
   - Extract the ~20 level-streaming, opening-preparation, additive-level, and cleanup-retry hooks into segregated optional capability interfaces (`ILevelPreparationHost`, `IAdditiveLevelHost`) queried explicitly via narrow `QueryLevelPreparationHost()` / `QueryAdditiveLevelHost()` (or `QueryCapability`) returning `nullptr` when unused.
   - Simple games and external studios implementing `IGameInstance` see only the clean core gameplay contract; `GameFramework` (`PlaySessionAdapter`) opts into the segregated level/content host interfaces cleanly.
4. **Zero New Forbidden DAG Edges & Pre-1.0 Clean Break**: Preserve `Project -> Framework -> Engine (L5..L1)` strictly; no deprecated virtual stubs retained on `IGameInstance`. Update `Launcher`, `GameFramework`, `Sandbox`, and all tests in lockstep.

## Consequences & Verification
- **Trade-offs**: Subsystems must declare explicit `PhaseMask()` membership and register in dependency order at `Launcher`, avoiding implicit magic ordering while keeping future `PhysicsCore`/`AudioCore` additions completely zero-edit inside `EngineRuntime.cpp` and `IGameInstance.h`.
- **Verification**: Enforced by `Tests/Architecture/verify-architecture.ps1` (including `verify-structural-health.ps1` interface-width & header fan-out checks), `Scripts/Verify.ps1 -Tier Fast -Module EngineRuntime`, `Scripts/Verify.ps1 -Tier Fast -Module GameFramework`, and `Scripts/Verify.ps1 -Tier PR`.
