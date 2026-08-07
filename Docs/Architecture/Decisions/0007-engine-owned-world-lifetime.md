# 0007: Move the World container into engine ownership

- Status: Accepted
- Date: 2026-08-07
- Decision owners: Core Engine (`World`, `EngineRuntime`), Framework (`GameFramework`), Projects (`Sandbox`), Windows build, Android build, and architecture/test infrastructure owners
- Scope: `Engine/Source/Runtime/World` (new module), `Engine/Source/Runtime/EngineRuntime` public contract, `Framework/Source/GameFramework`, `Projects/Sandbox/Source/Sandbox`, both authored build manifests
- Supersedes: none
- Superseded by: none

> Governance gate satisfied: the repository owner approved this ADR for every
> affected-owner scope with the explicit response `approve` on 2026-08-07.
> That approval is the recorded review evidence that changed this ADR to
> `Accepted`; dependent work remains ordered by `tasks.md` (T005 onward may now
> proceed).

## Approval gate

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core Engine (`World`, `EngineRuntime`) | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |
| Framework (`GameFramework`) | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |
| Projects (`Sandbox`) | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |
| Windows build | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |
| Android build | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |
| Architecture/test infrastructure | Thai Pham (repository owner) | 2026-08-07 | Explicit response `approve` after this ADR was presented for review |

## Context

`Docs/Architecture/08-core-lifecycle-design.md` redesigns the core engine
lifecycle around three nested lifetimes — engine session, play session, and
World — and a named frame phase sequence. The redesign depends on one
capability the current architecture does not have: the engine must be able to
create, destroy, and sequence a World.

Today `World` lives in `Framework/Source/GameFramework`. Dependency rule 4
(Constitution, `03-dependency-rules.md`) forbids Engine from depending on
Framework. As long as the World container lives in Framework, `EngineRuntime`
physically cannot sequence a transition — this is the root cause of the
missing capability, not an incidental placement.

The same feature also: adds a new Engine runtime module to hold the relocated
container; changes the public `EngineRuntime` lifecycle (splits session and
surface state, adds `RequestOpenWorld`/`CurrentWorld`, adds the named frame
phases); and removes the graphics device, frame, and render callbacks from the
public game entry contract (`IGameRuntimeClient`, renamed `IGameInstance`).
Under Constitution principle IV, moving responsibility between modules, adding
a module, changing a public lifecycle, and removing members from a public
contract are each independently listed triggers requiring an accepted ADR
before implementation merges. This ADR resolves all four together because they
are one coherent change: the World cannot move without somewhere to move to,
and the lifecycle cannot be renegotiated without the World already owned by
the tier that sequences it.

This is a narrowing of module placement, not a narrowing of the dependency
direction itself. `Framework` will depend downward on the new Engine `World`
contract, which is the permitted direction; `Engine` gains no dependency on
`Framework` or `Projects`. Unlike ADR-0006, no constitution amendment is
required — the existing `Project -> Framework -> Engine` rule is strengthened,
not relaxed.

## Decision drivers

- FR-003 requires the engine to own World creation, destruction, and ordering;
  a game implementation must not be able to create, destroy, or sequence a
  World itself.
- FR-007, FR-008, FR-020, and FR-021 require the engine to guarantee dispatch
  and destruction ordering around a World's lifetime. Those guarantees can only
  be enforced by the module that owns the object.
- FR-028/FR-029 require the game entry contract to expose play-session
  lifecycle and World population without exposing graphics types.
- Principle I (Dependencies Flow Toward the Engine) must not be narrowed to
  satisfy this feature; the chosen placement must strengthen the existing
  direction.
- The World container must stay free of gameplay semantics (game mode,
  controller, pawn, camera) so the Engine/Framework split does not erode.

## Considered options

1. **Move the World container into a new Engine runtime module,
   `Engine/Source/Runtime/World`.** `Framework/GameFramework` keeps gameplay
   semantics — game mode, game state, controller, pawn, character — built on
   top of the Engine World contract.
2. Keep `World` in Framework; have Engine own an abstract `IWorld` interface
   that Framework implements.
3. Keep `World` in the game/play-session layer entirely; add
   `IGameInstance::OnOpenWorld` so the game sequences its own transitions and
   only notifies the engine.

## Decision

Option 1 is selected.

- A new Engine runtime module, `Engine/Source/Runtime/World`, is created with
  the standard `Public/`, `Private/`, `Tests/`, `README.md` shape. It owns
  `WorldId`, `WorldGeneration`, `WorldDesc`, the `World` container, `WorldPhase`
  (`Created`, `Playing`, `EndingPlay`, `Destroyed`), accumulated World time, and
  the deferred-release queue. `BeginPlay`, `Tick`, `FlushPendingRelease`, and
  `EndPlay` are reachable only by the engine (`WorldContext`), never by the
  game or by Framework.
- `Framework/Source/GameFramework` loses the `World` container it owns today
  and depends downward on the Engine `World` public contract instead. It keeps
  every gameplay semantic — game mode, game state, controller, pawn, character
  — built on top of that contract. This is the only new dependency edge this
  ADR introduces, and it points in the direction principle I already requires.
- `EngineRuntime` gains a `WorldContext` (the World slot: current World, at
  most one pending transition request, the World generation counter) and two
  public operations, `RequestOpenWorld` and `CurrentWorld`. A request is never
  applied at call time; it is applied at the start of the next frame's
  transition phase, per the six-step protocol in
  `08-core-lifecycle-design.md` ("World transition protocol").
- `SessionState` and `SurfaceState` become two independent enumerations
  instead of one combined state, validated through a single constant
  precondition table. `SessionState::Running` no longer implies a drawable
  surface exists.
- The public game entry contract is renamed `IGameRuntimeClient` ->
  `IGameInstance` and loses `OnRenderFrame`, `OnRenderSurfaceLoaded`,
  `OnRenderSurfaceUnloading`, and the graphics device from its startup
  context. The existing sample content is drawn by temporary engine-owned code
  (`EngineRuntime/Private/BuiltinTriangle.*`) instead, explicitly marked
  temporary pending a `Renderer` module.

### Dependency direction and lifetime

The dependency direction after this change is `Framework -> Engine World
public contract -> Core`. `Engine` (including the new `World` module) gains no
dependency on `Framework` or `Projects`. `World` depends only on `Core`.
`EngineRuntime` depends on `Core`, `Application`, `World`, and `GraphicsRHI`,
unchanged from its existing allowed set except for the new `World` dependency.

A `World&` handed to a game callback (`OnWorldOpening`, `OnWorldClosing`) is
borrowed for the duration of that callback only; the game must not retain it
past the call. `WorldDesc` and `FrameTime` are values. `WorldId` and
`WorldGeneration` are observation-only identities with no lifetime of their
own. The play session (`IGameInstance`) is owned by `EngineRuntime` and
outlives every World opened within it — this is the property the whole
redesign exists to establish, and it is unaffected by this ADR's module move;
it is a lifetime rule already stated in `08-core-lifecycle-design.md`, not a
lifetime this ADR introduces.

## Rationale

Option 1 places the World container where the entity that must guarantee its
lifecycle ordering already lives, and matches how Unreal places `UWorld` in
its Engine module for the same structural reason — a supporting data point,
not the justification. It is the smallest move that lets `EngineRuntime`
sequence transitions without inventing a second lifetime owner.

Option 2 (abstract `IWorld` interface) preserves the current module boundary
with no ADR, but puts virtual dispatch on the hottest object in the engine,
and the interface would have to grow every time the engine needs World data —
including render extraction, which is the next feature after this one.

Option 3 (game sequences its own World) requires no module change at all, but
every game would reimplement World lifetime, ordering, and deferred release,
and the engine could not guarantee FR-007, FR-008, FR-020, or FR-021, which is
precisely the capability this feature exists to provide. With exactly one
project in the repository today, the cost of this option is hidden; it would
surface the first time a second project needed the same guarantees and
implemented them differently.

A fourth shape — splitting identity/lifetime into Engine and storage into
Framework — was considered in `research.md` R1 and rejected before reaching
this ADR: two owners for one object's lifetime is worse than either single
owner, and the deferred-release safe point would straddle a module boundary.

## Consequences

### Positive

- `EngineRuntime` can sequence World transitions, guarantee begin-play/end-play
  ordering, and later extract render data without traversing gameplay types.
- The Engine/Framework split is preserved and, per principle I, strengthened:
  Framework depends downward on a narrower Engine contract instead of owning
  the object the engine must sequence.
- The public game contract stops carrying a dependency the architecture
  intends to remove (graphics device, frame, command concept), which is
  cheapest to change now, while exactly one project exists.
- The deferred-release safe point and the reserved extraction/rendering phases
  get one owner (`World`/`EngineRuntime`) instead of two, closing the R1
  alternative this ADR rejected.

### Negative

- `EngineRuntime` module gains a new intra-Engine dependency on `World`, one
  more module to reason about at the Engine layer, though it remains within
  the existing allowed-dependency set in kind (Engine-to-Engine), not degree.
- A temporary built-in triangle (`EngineRuntime/Private/BuiltinTriangle.*`)
  gives `EngineRuntime` transient GPU resource ownership it does not
  architecturally belong to, until a `Renderer` module exists. Recorded in
  `plan.md` Complexity Tracking with roadmap items 003.21-003.22 as the named
  removal strategy; marked temporary in source and in the `EngineRuntime`
  module README so it cannot become permanent by default.
- The deferred-release queue and the extraction/rendering phases ship with no
  production consumer until ADR-0008 (object model) and the Renderer feature
  land, respectively. This is a deliberate seat, not dead code, per `research.md`
  R5, but it is structure whose consumer does not exist yet.
- Renaming the only game contract (`IGameRuntimeClient` -> `IGameInstance`) is
  one-time churn against the only project in the repository today; deferring
  it would mean breaking the contract a second time later.

### Follow-up work

- [x] Record affected-owner approval for this ADR (Core Engine, Framework,
  Projects, Windows build, Android build, architecture/test infrastructure).
  This was a human review step, tracked as `tasks.md` T002.
- [x] Change this ADR's status to `Accepted` only after that approval is
  recorded.
- [ ] Synchronize `02-module-map.md`, `03-dependency-rules.md`, and
  `04-runtime-lifecycle.md` with the accepted three-tier design
  (`tasks.md` T066-T068).
- [ ] Implement the module move, the `WorldContext`, the split lifecycle
  state, and the contract rename only after acceptance (`tasks.md` T005
  onward is gated on this ADR; only T002, T003, and T004 may proceed before
  acceptance).

## Validation

- The existing architecture boundary scanner is extended to enforce that the
  Engine `World` module owns identity, lifecycle phase, accumulated time,
  object storage, and dispatch only — no game mode, controller, pawn, camera,
  or other gameplay rule may enter it, the same way the scanner already
  enforces the foundation boundary.
- A headless host (`Engine/Tests/HeadlessHost` + a non-rendering graphics
  stand-in) drives a full session — startup, at least two World transitions,
  updates, surface load/loss, shutdown — with no GPU, proving `EngineRuntime`
  does not depend on the foundation application host.
- Transition-table tests assert every invalid operation from every disallowed
  `SessionState`/`SurfaceState` pair returns a named failure and mutates no
  observable state.
- Phase-order tests assert a World is created or destroyed only in the
  transition phase and a World-owned object is released only in the release
  phase, using a recording diagnostic harness.
- Lifetime-identity tests assert play-session identity is unchanged and World
  identity/generation differ across sequential transitions.
- Existing Android surface-recreation integration validation is extended to
  assert World identity and play-session identity survive a surface
  replacement.
- The existing public-contract compile target confirms `IGameInstance`
  exposes no graphics device, frame, command-recording, or render-surface
  type.
- Both authored build manifests (`Scripts/Build/Windows/JetEngineBuild.psd1`,
  `Scripts/Build/Android/JetEngineAndroidBuild.psd1`) add the new `World`
  module and its test target in the same contribution; both generated graphs
  are regenerated and built before any task touching them is considered done.

## Revisit conditions

- ADR-0008 (object model) lands and the deferred-release queue gains a real
  producer — revisit whether `World`'s storage shape still fits.
- A `Renderer` module is introduced — the temporary `BuiltinTriangle` ownership
  in `EngineRuntime` must be removed per its recorded removal strategy, not
  left in place.
- A second game project is added — confirms or contradicts the assumption
  that renaming the game contract once, now, was cheaper than deferring it.
- Play-session survival across a Windows device reset becomes a real
  requirement — the tier model this ADR relies on becomes meaningful in a way
  `08-core-lifecycle-design.md` explicitly leaves open.
- Render extraction (the next feature) needs World data the Engine `World`
  module does not yet expose publicly — confirms Option 1 over Option 2 was
  the right call rather than a coincidence of timing.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
- [ADR-0001](0001-separate-engine-framework-and-projects.md)
- [ADR-0006](0006-public-forge-math-gateway.md) (style and governance-gate
  precedent for a narrow, ordered ADR)
- [Core Lifecycle Design](../08-core-lifecycle-design.md)
- [Core Lifecycle Architecture spec](../../../specs/004-core-lifecycle-architecture/spec.md)
- [Core Lifecycle Architecture plan](../../../specs/004-core-lifecycle-architecture/plan.md)
- [Core Lifecycle Architecture research — R1](../../../specs/004-core-lifecycle-architecture/research.md)
- [Core Lifecycle Architecture tasks](../../../specs/004-core-lifecycle-architecture/tasks.md)
