# Data Model: Core Lifecycle Architecture

**Feature**: `004-core-lifecycle-architecture` | **Date**: 2026-08-06

All types below are engine-owned values or engine-owned objects. None contains a
foundation, native window, or backend pointer. All are created and consumed on the
application main thread.

---

## Identity and generations

| Entity | Module | Shape | Rules |
|---|---|---|---|
| `WorldId` | `World` | Wrapper over `std::uint64_t` | Explicit construction, equality, no arithmetic. Zero means "no world". Stable for one world's whole life. |
| `WorldGeneration` | `World` | `std::uint64_t` | Starts at zero. Advances once per **successfully opened** world. Never advances for a failed open, a surface change, or a pause. |
| `RuntimeSessionGeneration` | `EngineRuntime` | `std::uint64_t` | Unchanged from today. Advances per engine session. |
| `SurfaceGeneration` | `EngineRuntime` | `std::uint64_t` | Unchanged from today. Advances once per successfully loaded surface. |

**Invariant**: the three generations are independent. Asserting any one of them
tells nothing about the others. Tests assert each separately.

---

## `FrameTime` — `Application/Public/FrameTime.h`

Immutable value produced once per frame by `EngineRuntime` and borrowed by the world
tick and the game update for the duration of that callback only.

| Field | Type | Rules |
|---|---|---|
| `deltaSeconds` | `double` | Finite, non-negative. Zero while paused. Equals `realDeltaSeconds * dilation` otherwise. |
| `realDeltaSeconds` | `double` | Finite, non-negative. Never affected by pause or dilation. |
| `worldTimeSeconds` | `double` | Accumulated `deltaSeconds` since the current world began play. Resets on world begin-play. Does not reset for a surface change or a pause. |
| `tickIndex` | `std::uint64_t` | Advances once per accepted gameplay update. Monotonic within an engine session. |
| `frameIndex` | `std::uint64_t` | Advances once per submitted frame. Monotonic within an engine session. **Never coupled to `tickIndex`.** |
| `paused` | `bool` | True when the session is paused. |

**Validation**: a non-finite or negative delta is rejected before the tick phase
with a named invalid-argument failure; no gameplay callback observes it.

**Why both counters exist**: today a single counter advances only on successful
submission while also being reported to gameplay, so a skipped presentation makes
gameplay observe the same frame number across several updates. Splitting the counters
is a behavioral fix, not only a rename.

---

## Session and surface state — `EngineRuntime/Public/RuntimeLifecycleTypes.h`

```text
SessionState : Constructed -> Initialized -> Running -> ShuttingDown -> Terminated
SurfaceState : None <-> Bound <-> Loaded
```

| State | Meaning |
|---|---|
| `SessionState::Constructed` | Object exists; no engine service started |
| `SessionState::Initialized` | Services and play session ready; no world playing |
| `SessionState::Running` | A world is playing. **Says nothing about the surface.** |
| `SessionState::ShuttingDown` | Ordered teardown in progress; no new world may open |
| `SessionState::Terminated` | Teardown complete; all operations are idempotent no-ops |
| `SurfaceState::None` | No window bound |
| `SurfaceState::Bound` | Window bound; no GPU surface resources |
| `SurfaceState::Loaded` | Drawable |

**Derived predicates** (the only things callers should test):

- `CanTick()` = `SessionState::Running`. Independent of `SurfaceState`.
- `CanRender()` = `CanTick()` **and** `SurfaceState::Loaded`.

### Transition table

One constant table in `EngineRuntime/Private/LifecycleTransitionTable.h`. Adding a
state is a data change plus one test extension.

| Operation | Allowed `SessionState` | Allowed `SurfaceState` | Effect |
|---|---|---|---|
| `Initialize` | `Constructed` | any | → `Initialized`, then opens the startup world → `Running` |
| `RequestOpenWorld` | `Initialized`, `Running` | any | Records a pending request; no immediate effect |
| `LoadRenderSurface` | `Initialized`, `Running` | `None`, `Bound` | → `SurfaceState::Loaded`; advances surface generation |
| `Tick` | `Running` | any | Advances `tickIndex` and world time |
| `RenderFrame` | `Running` | `Loaded` | Submits or skips; advances `frameIndex` only on submission |
| `UnloadRenderSurface` | any except `Terminated` | `Loaded` | → `None`. Session and world unaffected unless the reason is shutdown |
| `BeginShutdown` | any except `Terminated` | any | → `ShuttingDown`; ends world play |
| `FinalizeShutdown` | any | any | → `Terminated`; idempotent |

**Rejection rule**: an operation whose preconditions fail returns a named
invalid-transition failure and mutates nothing observable — no state, no generation,
no counter, no diagnostic outcome other than the rejection itself.

---

## `World` — `World/Public/World.h`

Engine-owned object. Created and destroyed only by the world slot, only in the
transition phase.

| Field | Rules |
|---|---|
| `id` | `WorldId`, assigned at creation, immutable |
| `generation` | `WorldGeneration` at the time of a successful open |
| `phase` | `WorldPhase` |
| `timeSeconds` | Accumulated gameplay time since begin-play |
| pending-release queue | Empty until the object model decision; see [research.md](./research.md) R5 |

### `WorldPhase`

```text
Created -> Playing -> EndingPlay -> Destroyed
```

| Phase | Entered when | Permits |
|---|---|---|
| `Created` | Storage exists; the play session may populate it | Population only. No tick, no release, no render extraction |
| `Playing` | Begin-play dispatched | Tick, release requests, extraction |
| `EndingPlay` | End-play dispatched | Nothing new; only ordered cleanup |
| `Destroyed` | Storage released | Nothing. The reference is invalid |

**Ordering guarantees**:

- Begin-play is dispatched only after everything populated at world open exists.
  Nothing is populated after begin-play as part of world opening.
- End-play is dispatched before any world-owned object is released.
- A world never returns to an earlier phase. Reopening produces a new world with a
  new identity and a new generation.

---

## `WorldDesc` — `World/Public/WorldDesc.h`

Value describing which world to open. Copied by the request; never retained by
reference.

| Field | Rules |
|---|---|
| `name` | Non-empty; identifies the world for diagnostics and for the game's own dispatch |
| `userTag` | Opaque `std::uint64_t` owned by the game; the engine never interprets it |

**Forward compatibility**: when an asset system exists, `name` becomes an asset
reference. Nothing in this feature depends on its being a string, so the change is
contained.

---

## World slot — `EngineRuntime/Private/WorldContext.*`

Engine-private. Holds the current world and at most one pending request.

| Field | Rules |
|---|---|
| current world | Owned. Null between worlds and before the first open |
| pending request | At most one. A second request in the same frame replaces it and is reported |
| world generation counter | Advances only on successful open |

**Applied transition** — the six ordered steps, executed entirely within one
transition phase:

```text
1. End play on the current world, if any
2. Notify the play session that the world is closing
3. Destroy the world; the current world becomes null
4. Create the replacement; advance the world generation
5. Ask the play session to populate it
6. Begin play
```

The play session object is not touched by any of the six steps. Failure at step 4
or 5 leaves the slot empty, the session at `Initialized`, and the play session alive.

---

## Frame phases — `EngineRuntime/Public/FramePhase.h`

Ordered enumeration. Every phase runs every frame unless noted.

| Order | Phase | Invariant |
|---|---|---|
| 1 | `BeginFrame` | Clock advances. No gameplay state changes |
| 2 | `Input` | Input snapshot committed; immutable for the rest of the frame |
| 3 | `WorldTransition` | **The only phase where a world is created or destroyed** |
| 4 | `Tick` | World tick, then game update. Creation and release are queued, never applied |
| 5 | `DeferredRelease` | **The only phase where a world-owned object is released** |
| 6 | `Extract` | Reserved and empty. Read-only over world state |
| 7 | `Render` | Reserved and empty. No world access |
| 8 | `Present` | May skip on an unusable surface; advances `frameIndex` only on submission |
| 9 | `EndFrame` | Diagnostics only. No state changes |

Phases 3 and 5 are the safe points the whole design depends on. Phases 6 and 7 are
reserved so that render extraction attaches later without renegotiating the frame.

---

## Failure value — `Core/Public/RuntimeResult.h` and `EngineRuntime/Public/RuntimeFailure.h`

Existing value, extended.

| Field | Status | Rules |
|---|---|---|
| result code | Unchanged | Existing enumeration |
| stage | Unchanged | Named stage string |
| message | Unchanged | Human-readable in every build profile |
| **severity** | New | `Fatal` ends the engine session; `Recoverable` leaves it alive |

**Rules**:

- Severity is set by the operation that fails, not derived from the code. The same
  code is fatal during startup and recoverable during a resize.
- A `Recoverable` failure leaves the play session alive and further operations
  accepted.
- A `Fatal` failure releases, in reverse order, exactly the stages that reported
  success — and **returns**. It does not finalize the session itself. The host is
  the only caller of final teardown.

---

## Diagnostics — `Core/Public/RuntimeDiagnostic.h`

Existing recorder, extended. Development builds only; release builds allocate
nothing, unchanged.

| Field | Status |
|---|---|
| sequence, stage, outcome, message | Unchanged |
| session generation, surface generation | Unchanged |
| **phase name** | New. Supplied by the caller as `const char*` so `Core` gains no dependency |
| **world generation** | New. Plain integer |

The automation lifecycle artifact gains `worldGeneration` and a `world.open` /
`world.close` event pair, making world transitions externally verifiable the same
way surface transitions already are.

---

## Entity relationships

```text
EngineRuntime (engine session)
├── owns  IGameInstance          (play session — survives every world)
├── owns  WorldContext           (world slot)
│         └── owns World         (0 or 1 at a time)
├── owns  FrameTime              (rebuilt each frame, lent to callbacks)
├── holds SessionState + SurfaceState
└── borrows IGraphicsDevice      (owned by the host)

IGameInstance
├── selects  WorldDesc           (startup and subsequent worlds)
├── populates World              (borrowed for the callback only)
└── owns     game state that must survive a world change
```

**Borrowing rules**: every `World&` handed to a play-session callback is valid only
for that callback. `FrameTime` is a value. `WorldDesc` is copied on request. No
callback may retain any reference it receives.
