# Implementation Plan: Core Lifecycle Architecture

**Branch**: `004-core-lifecycle-architecture` | **Date**: 2026-08-06 | **Spec**: [spec.md](./spec.md)

**Input**: Feature specification from `/specs/004-core-lifecycle-architecture/spec.md`

## Summary

Split the single collapsed runtime lifetime into three nested lifetimes — engine
session, play session, and world — and replace implicit frame ordering with a named
phase sequence that owns two safe points: world transitions happen in one phase and
object release happens in another.

The world container moves from `Framework/Source/GameFramework` into a new Engine
runtime module so that `EngineRuntime` can sequence transitions without Engine
depending on Framework. Session readiness and presentation-surface readiness become
two independent conditions validated through one transition table. Teardown
ownership returns to the host. A test-only headless host proves the whole lifecycle
without a GPU or the foundation application host.

This feature moves responsibility between modules, adds a module, and changes a
public lifecycle. All three are ADR triggers under Constitution principle IV, so
ADR-0007 must be accepted before implementation merges. Unlike feature 003, no
constitution amendment is required: the change preserves the `Project -> Framework
-> Engine` direction rather than narrowing it.

## Technical Context

**Language/Version**: C++17 for runtime and tests; Windows PowerShell 5.1-compatible build, generation, and validation scripts

**Primary Dependencies**: Existing JetEngine runtime modules (`Core`, `Application`, `GraphicsRHI`, `EngineRuntime`, `ForgeBackend`, `GameFramework`); The Forge pinned at commit `7443530ef7e888771f307de74b7872becfd64450` for the production host only. No new external dependency is introduced.

**Storage**: N/A. World and session state are runtime-only. Persistence is out of scope; no serialization format is defined or changed.

**Testing**: Existing `JET_TEST` registry on Windows; a new test-only headless host and non-rendering graphics stand-in driving the full lifecycle; existing architecture boundary PowerShell checks; public-contract compile targets; existing Android lifecycle and surface-recreation integration scripts, extended with world identity assertions

**Target Platform**: Windows 10/11 x64 and Android API 31+ ARM64

**Project Type**: Native modular game engine with generated Windows and Android build graphs

**Performance Goals**: No heap allocation added to the per-frame path in any build profile; phase dispatch is direct calls with no virtual indirection added to tick or render; lifecycle precondition checks remain constant-time table lookups; the reserved extraction and rendering phases add no measurable frame cost while empty

**Constraints**: Single-threaded main-thread execution is unchanged; no dependency may point upward; the deferred-release queue ships empty until the object model decision lands; extraction and rendering phases ship reserved and empty; every existing presentation-surface behavior — resize preservation, zero-extent skip, Android surface replacement, desktop device reset — must remain observably identical; release builds must continue to allocate no diagnostic storage; the headless host must never link into a shipping target

**Scale/Scope**: One new Engine runtime module; six modified modules; one renamed public contract; one new test-only host and one test double; three contract documents; one ADR; two build manifests changed in the same contribution

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

### Pre-design gate

**Status**: PASS for planning; implementation is blocked until ADR-0007 is accepted.

| Principle | Assessment |
|---|---|
| I. Dependencies Flow Toward the Engine | PASS. Moving the world container into Engine strengthens the required direction instead of narrowing it. `Framework` will depend on the Engine world contract (downward, permitted); `Engine` gains no Framework or Project dependency; the sample project consumes public Engine contracts by skipping a layer, which principle I explicitly allows. |
| II. The Forge Is Contained Except for the Exact Core Math Gateway | PASS. No source gains a foundation include. `FoundationHost` remains the only production application adapter and `ForgeBackend` the only graphics translation module. The new headless host is test-only and must contain no foundation type; the public game contract loses graphics types rather than gaining any. |
| III. Core Remains Foundational | PASS. `Core` gains no runtime-module dependency. The diagnostic recorder accepts the frame phase as a caller-supplied name and an integer world generation, so the `FramePhase` vocabulary stays owned by `EngineRuntime` and no higher-level concept migrates into `Core`. `FrameTime` is placed in `Application`, alongside the existing per-frame host-facing values. |
| IV. Cross-Module Architecture Requires an ADR | BLOCKING GATE. This feature moves responsibility between modules, adds a module, changes a public lifecycle, and removes members from a public contract — four listed triggers. ADR-0007 must identify affected owners, dependency direction and lifetime, alternatives, consequences, verification, and migration before any implementation merges. Resolved by ordering, not by waiver. |
| V. Public Contracts State Ownership and Lifetime | PASS AFTER DESIGN. Phase 1 contracts state, for every new surface, who owns it, whether it is owned or borrowed, when it becomes invalid, and its thread affinity. World references handed to game callbacks are borrowed for that callback only; `WorldDesc` and `FrameTime` are values; generations are observation-only. |
| VI. Implementation Includes Proportional Verification | PASS. The headless host, transition-table tests, phase-order tests, lifetime-identity tests, extended Android surface-recreation validation, and the existing public-contract compile gate cover every rule this feature introduces. Module-level documentation (README ownership statements) lands in the same task as the code it describes. The cross-cutting architecture documents in `Docs/Architecture/` are intentionally consolidated into one Polish-phase pass because they describe the converged three-tier design and would otherwise be rewritten once per story; this is a deliberate, documented exception, not an oversight, and "the same contribution" is read at this feature's single accepted merge, not per-task commit granularity. |
| VII. Generated Output Is Never Source | PASS. Only authored manifests, generators, sources, tests, and documents change. Generated Windows and Android projects are regenerated from both manifests in the same contribution and never edited. |

No principle requires a complexity exception. The single blocking item is the
ordering of ADR-0007 relative to implementation.

### Post-design gate

**Status**: PASS with the same ordering gate.

The Phase 1 design introduces no upward dependency, no foundation type in a public
contract, no `Core` expansion, and no generated-output edit. Two deliberate
temporary compromises are recorded in Complexity Tracking with named removal
strategies; neither violates a principle, and both shrink rather than grow the
surface a later feature must change.

## Project Structure

### Documentation (this feature)

```text
specs/004-core-lifecycle-architecture/
├── plan.md              # This file
├── research.md          # Phase 0 output
├── data-model.md        # Phase 1 output
├── quickstart.md        # Phase 1 output
├── contracts/           # Phase 1 output
│   ├── engine-session-lifecycle.md
│   ├── game-instance-contract.md
│   └── world-lifetime-contract.md
├── checklists/
│   └── requirements.md  # Created by $speckit-specify
└── tasks.md             # Phase 2 output ($speckit-tasks — NOT created here)
```

### Source Code (repository root)

```text
Engine/Source/Runtime/
├── Core/
│   ├── Public/RuntimeDiagnostic.h        # + phase name, + world generation
│   └── Private/RuntimeDiagnostic.cpp
├── Application/
│   └── Public/FrameTime.h                # NEW value type
├── World/                                # NEW Engine runtime module
│   ├── Public/
│   │   ├── WorldId.h
│   │   ├── WorldDesc.h
│   │   └── World.h
│   ├── Private/World.cpp
│   ├── Tests/WorldLifetimeTests.cpp
│   └── README.md
└── EngineRuntime/
    ├── Public/
    │   ├── EngineRuntime.h               # + RequestOpenWorld, CurrentWorld, pause/dilation
    │   ├── IGameInstance.h               # RENAMED from IGameRuntimeClient.h
    │   ├── RuntimeLifecycleTypes.h       # SessionState + SurfaceState split
    │   ├── FramePhase.h                  # NEW
    │   └── RuntimeFailure.h              # + severity
    ├── Private/
    │   ├── EngineRuntime.cpp
    │   ├── WorldContext.h / .cpp         # NEW
    │   ├── LifecycleTransitionTable.h    # NEW
    │   └── BuiltinTriangle.h / .cpp      # TEMPORARY — see Complexity Tracking
    └── Tests/
        ├── EngineRuntimeStateTests.cpp
        ├── WorldTransitionTests.cpp      # NEW
        ├── FramePhaseOrderTests.cpp      # NEW
        └── RenderSurfaceLifecycleTests.cpp

Engine/Tests/
├── HeadlessHost.h / .cpp                 # NEW test-only host
└── NullGraphicsDevice.h                  # NEW non-rendering stand-in

Framework/Source/GameFramework/
├── Public/                               # World.h removed; gameplay semantics remain
└── README.md                             # ownership updated

Projects/Sandbox/Source/Sandbox/
├── Public/SandboxGameInstance.h          # RENAMED; no graphics members
└── Private/                              # TriangleRenderer.* removed

Scripts/Build/Windows/JetEngineBuild.psd1     # new module + test targets
Scripts/Build/Android/JetEngineAndroidBuild.psd1

Docs/Architecture/
├── 02-module-map.md                      # World module ownership
├── 03-dependency-rules.md                # test-only host rule
├── 04-runtime-lifecycle.md               # rewritten around three tiers
├── 07-core-engine-roadmap.md             # 003.06-003.13 marked superseded-pending
└── Decisions/0007-engine-owned-world-lifetime.md   # NEW
```

**Structure Decision**: The existing four-area layout (`Engine`, `Framework`,
`Projects`, `Docs`/`Scripts`) is unchanged. The only structural addition is one
Engine runtime module, `Engine/Source/Runtime/World`, following the established
`Public` / `Private` / `Tests` / `README.md` module shape. The test-only host lives
under `Engine/Tests` because it is verification infrastructure, not a program;
placing it under `Engine/Source/Programs` would make it eligible for shipping and
would conflict with the rule that exactly one production entry exists.

## Complexity Tracking

> Two temporary constructs are introduced deliberately. Neither is a constitution
> violation; both are recorded here because they add structure whose consumer does
> not exist yet, which the roadmap sequencing rules otherwise discourage.

| Violation | Why Needed | Simpler Alternative Rejected Because |
|-----------|------------|-------------------------------------|
| Deferred-release queue ships with no objects to release, and the extraction/rendering phases ship reserved and empty | The safe points must exist before anything attaches to them. Every system written between now and the object model decision would otherwise be written against a frame that has no defined release point, and would need rewriting when one appears. | Adding them together with the object model was rejected because ADR-0008 is not accepted and the lifetime work must not block on it. Adding them later was rejected because the cost is proportional to how much gameplay code exists when they arrive. |
| A temporary built-in triangle lives in `EngineRuntime/Private` so the public game contract can drop its graphics members | Removing the graphics device from the game contract requires the sample content to be drawn by engine-owned code, and no renderer module exists. Doing this now costs one move of roughly ninety lines; doing it after a second project exists means breaking the game contract twice. | Introducing a `Renderer` module now was rejected as scope the spec explicitly excludes. Leaving the device in the game contract was rejected because it is the coupling this feature exists to remove. **Removal strategy**: roadmap items 003.21-003.22 relocate this code into the `Renderer` module; the temporary path is marked in source and named in the module README so it cannot silently become permanent. |
