# Research: Core Lifecycle Architecture

**Feature**: `004-core-lifecycle-architecture` | **Date**: 2026-08-06

The Technical Context in [plan.md](./plan.md) contains no `NEEDS CLARIFICATION`
markers. This document records the decisions that resolve the design questions the
specification leaves to implementation, each with the alternatives that were
evaluated and rejected.

---

## R1. Where the world container lives

**Decision**: Move the world container into a new Engine runtime module,
`Engine/Source/Runtime/World`. `Framework/GameFramework` keeps reusable gameplay
semantics — game mode, game state, controller, pawn, character — and depends on the
Engine world contract.

**Rationale**: FR-003 requires the engine to own world creation, destruction, and
ordering. `EngineRuntime` is an Engine module and dependency rule 4 forbids Engine
from depending on Framework, so as long as the container lives in Framework the
engine physically cannot sequence a transition. This is the root cause of the
missing capability, not an incidental placement. Moving the container preserves the
`Project -> Framework -> Engine` direction: Framework will depend downward on the
Engine world contract. Unreal places `UWorld` in its Engine module for the same
reason, which is a supporting data point rather than the justification.

**Alternatives considered**:

| Alternative | Advantages | Rejected because |
|---|---|---|
| Engine owns an abstract world interface implemented by Framework | Preserves current module ownership with no ADR | Places virtual dispatch on the hottest object in the engine, and the interface must grow every time the engine needs world data — including render extraction later, which is the next feature |
| The play session owns and sequences its own world, with the engine only notified | No module change at all | Every game reimplements world lifetime, ordering, and deferred release. The engine cannot guarantee the invariants FR-007, FR-008, FR-020, and FR-021 exist to guarantee |
| Split: identity and lifetime in Engine, storage in Framework | Smallest ownership move | Two owners for one object's lifetime is worse than either single owner; the deferred-release safe point would straddle a module boundary |

**Boundary that keeps the move honest**: the Engine world module owns identity,
lifecycle phase, accumulated time, object storage, and dispatch. It must not own a
game mode, controller, pawn, camera, or any game rule. The existing boundary
scanner enforces this the same way it enforces the foundation boundary.

---

## R2. Where the frame-time value lives

**Decision**: `Application/Public/FrameTime.h`.

**Rationale**: `Application` already owns the per-frame, host-facing engine values —
`InputSnapshot` and `ReloadReason` — and the frame-time value has exactly that
shape: produced from host input, consumed by gameplay, containing no policy.

**Alternatives considered**: `Core` was rejected because a frame is not a
foundational concept and principle III directs higher-level concepts to the module
that owns them. `EngineRuntime` was rejected because the world module must consume
the value without depending on `EngineRuntime`, which would invert the dependency.

---

## R3. Recording the frame phase without expanding Core

**Decision**: `FramePhase` is an enumeration owned by `EngineRuntime`. The `Core`
diagnostic recorder gains a caller-supplied phase **name** (`const char*`, mirroring
the existing stage parameter) and an integer world generation. `Core` gains no new
type and no dependency.

**Rationale**: Principle III forbids `Core` depending on another runtime module. The
recorder already accepts stage names as `const char*`; extending the same pattern
keeps the diagnostic vocabulary owned by the module that owns the frame while
`Core` remains a passive sink.

**Alternatives considered**: Defining `FramePhase` in `Core` was rejected because
the frame belongs to `EngineRuntime`; `Core` would acquire vocabulary it cannot
act on. Passing an opaque integer was rejected because diagnostics must stay
human-readable in the automation artifact without a lookup table.

---

## R4. Representing lifecycle state

**Decision**: Two independent enumerations, `SessionState` and `SurfaceState`, with
every operation's preconditions declared in one constant transition table in
`EngineRuntime/Private/LifecycleTransitionTable.h`.

**Rationale**: FR-009 requires the two conditions to be independent, and FR-012
requires preconditions declared in one place. Today the checks are spread across
seven methods, which is manageable at five states and becomes a defect source as
soon as paused, loading, or travelling states appear. A constant table makes adding
a state a data change with a single test to extend.

**Alternatives considered**: A single enumeration with more members was rejected
because the state count multiplies rather than adds — the current combined enum is
already the reason gameplay cannot run without a surface. A state-object pattern
was rejected as heavier than the problem: seven operations over two small axes do
not justify polymorphic states, and it would add indirection to precondition checks
that must stay constant-time.

---

## R5. Deferred release with no object model

**Decision**: Implement the deferred-release phase and its request queue now, with
the queue permanently empty until the object model decision lands. The phase, its
position in the frame, and its idempotent double-release behavior are specified,
implemented, and tested.

**Rationale**: The value of a safe point is that everything written after it can
rely on it. Shipping the mechanism with an empty queue costs a phase call and a
container; shipping it later costs a rewrite of every system written in between.
FR-021's guarantee — a release requested during gameplay is honored in the same
frame's release phase — is testable today using a synthetic request type in the
world module's own tests.

**Alternatives considered**: Waiting for ADR-0008 was rejected because it blocks the
lifetime work on an unrelated decision. Documenting the phase without implementing
it was rejected because an unimplemented invariant is not an invariant.

---

## R6. Removing graphics from the game contract before a renderer exists

**Decision**: Move the sample triangle's GPU ownership into
`EngineRuntime/Private/BuiltinTriangle.*`, explicitly marked temporary, so the
public game contract can drop the graphics device, the frame, and the render
callbacks.

**Rationale**: FR-029 and FR-030 require the contract to be free of graphics types
while the sample keeps rendering identically. With exactly one project in the
repository, this is the cheapest moment to change the contract; after a second
project exists it must be broken twice. `EngineRuntime` is engine-owned code, which
satisfies FR-030 as written.

**Cost acknowledged**: `EngineRuntime` temporarily owns a vertex buffer and a
pipeline, which is not where GPU resources belong. This is recorded in the plan's
Complexity Tracking with roadmap items 003.21-003.22 as the named removal strategy,
marked in source, and named in the module README so it cannot become permanent by
default.

**Alternatives considered**:

| Alternative | Rejected because |
|---|---|
| Introduce a `Renderer` module now | The specification places the renderer out of scope; introducing it through the back door would make the feature's boundary claim false |
| Keep the triangle in the project but hand it the device outside the contract | The contract would be nominally clean while the coupling remains, which is worse than the honest version |
| Defer the whole contract change to the renderer feature | Acceptable, but breaks the game contract twice and leaves a graphics dependency in the game entry seat during the period when the seat is being redefined |

---

## R7. World transition timing

**Decision**: `RequestOpenWorld` records a request; the transition is applied at the
start of the next frame's transition phase. At most one transition is applied per
frame; a second request recorded in the same frame replaces the pending one and is
reported, rather than queueing a chain.

**Rationale**: FR-004 and FR-020 require the transition to happen at a defined safe
point rather than at call time, so that a transition requested from inside gameplay
cannot destroy the object graph being iterated. Replacing rather than queueing keeps
the observable outcome deterministic: at most one world is opened per frame, and a
game cannot accidentally construct a chain of levels by requesting twice.

**Alternatives considered**: Applying immediately was rejected as the defect the
safe point exists to prevent. Queueing all requests was rejected because opening
several worlds in sequence within one frame has no meaning and would multiply
begin-play and end-play dispatches invisibly.

---

## R8. Failure severity

**Decision**: Extend the existing failure value with a severity distinguishing
session-ending from recoverable failures. Keep the existing named stage, code, and
message. No exceptions, no logging side effects.

**Rationale**: FR-024 to FR-026 require the host to own the shutdown decision, which
requires the engine to communicate whether the session can survive. The existing
value already carries everything else the host needs.

**Alternatives considered**: A separate error type per severity was rejected as
duplication. Inferring severity from the result code was rejected because the same
code can be fatal in one stage and recoverable in another — a surface load failure
during startup and during a resize are the clearest example.

---

## R9. Build manifest strategy

**Decision**: The new world module, the renamed contract, and the two new test
targets are added to `Scripts/Build/Windows/JetEngineBuild.psd1` and
`Scripts/Build/Android/JetEngineAndroidBuild.psd1` in the same contribution, and both
generated graphs are regenerated and built before the change is considered complete.

**Rationale**: The two manifests are independent authored inputs listing sources and
include paths explicitly. A change that updates one and not the other builds on one
platform and fails on the other, which the existing sequencing rules already forbid.

**Noted, not addressed here**: both manifests enumerate individual source files and
repeat long include lists, so every module addition edits both in several places.
This feature adds one module and therefore does not justify reworking the build
system, but it is the second consecutive feature to pay the cost. Recorded as a
future concern, not a task in this plan.
