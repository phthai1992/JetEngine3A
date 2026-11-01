# Core Engine Lifecycle Design

## Document metadata

- Status: Accepted
- Maturity: Implemented (004-core-lifecycle-architecture)
- Scope: `EngineRuntime`, the World lifetime seat, and the game-side entry contract
- Last reviewed: 2026-08-22
- Related modules: `EngineRuntime`, `Core`, `Application`, `GameFramework`, `Launcher/FoundationHost`
- Related ADRs: ADR-0001, ADR-0004, ADR-0005; requires new ADR-0007 and ADR-0008
- Supersedes in part: the lifetime assumptions in `04-runtime-lifecycle.md`

## Summary

This document redesigns the core engine lifecycle around **three nested lifetimes**
(Engine, GameInstance, World) and an **ordered frame phase list**, replacing the
current design in which the engine session, the game client, and the World are
created and destroyed as one unit.

Unreal Engine is used as a reference for *lifetime shapes and ordering guarantees*
only. JetEngine deliberately does not adopt Unreal's global singletons, UObject
system, garbage collector, or reflection-by-default.

The redesign is deliberately narrow. It adds no subsystem framework, no renderer,
no asset system, and no object model. It establishes the seats those systems will
later occupy so that adding them does not require reopening the lifecycle.

## Context and problem

The implemented lifecycle (`Docs/Architecture/04-runtime-lifecycle.md`) is correct
for what it covers, and its separation of session generation from surface
generation is sound. Four problems block growth:

1. **The three lifetimes are collapsed into one.** `EngineRuntime`, the game
   client, and `World` are all created in `Initialize` and destroyed in
   `FinalizeShutdown`. There is no object that survives the destruction of a World.
2. **There is no way to change World.** `04-runtime-lifecycle.md` describes a
   seven-step scene transition, but no public operation implements it. The game
   client owns the World privately, so no engine-owned code can sequence a
   transition.
3. **Session state and surface state are encoded in one enum.**
   `RuntimeSessionState::Running` means "initialized *and* holding a usable
   surface", which forces gameplay ticking to depend on presentation.
4. **Frame ordering is implicit.** The order of input, tick, extraction, and
   submission exists in prose and in the body of two methods, with no named phases
   that a future system can attach to.

Each problem is cheap to fix now (`World` is 15 lines, there is one game project)
and expensive to fix after gameplay code exists.

## Goals

- One object per lifetime tier, with an explicit rule for what survives what.
- A World can be destroyed and replaced while the engine and the game session live.
- Gameplay ticking is independent of presentation-surface availability.
- Frame ordering is a named, testable sequence rather than call-site convention.
- Object destruction is deferred to one defined point in the frame.
- The full lifecycle is exercisable headless, with no GPU and no The Forge host.
- Adding a subsystem framework later requires no change to these contracts.

## Non-goals

- A subsystem/service framework. Deferred by decision; this design reserves its seat.
- The object model (Actor/Component vs entity storage). Requires ADR-0008.
- Renderer, RenderScene extraction, asset loading, physics, audio, scripting.
- Multithreaded tick, job system, or a render thread.
- Reflection, garbage collection, serialization, or level streaming.
- Preserving game state across a Windows device reset (see Open questions).

## Design principles

1. **Lifetime tiers are the architecture.** Every future system is placed on a
   tier; it never invents its own lifetime.
2. **Ordering is a contract, not a convention.** Named phases with stated
   invariants, verified by tests.
3. **Nothing is destroyed while it is being iterated.** Destruction is deferred to
   one phase.
4. **The engine owns lifetime; the game owns behavior.** The game never sequences
   startup, shutdown, or transitions.
5. **No hidden globals.** No `GEngine`, no `GWorld`, no service locator.
6. **Failures are values with a named stage.** Keep `RuntimeResult`; extend it with
   severity, not with exceptions or logging side effects.

## Lifetime tier model

```mermaid
flowchart TD
    Host["Host process — JetEngineApp / HeadlessHost"]
    Host --> Engine["EngineRuntime — engine session"]
    Engine --> Instance["GameInstance — play session"]
    Instance -.selects.-> Ctx
    Engine --> Ctx["WorldContext — current world slot"]
    Ctx --> World["World — one level"]
    World --> Objects["World objects (ADR-0008)"]
```

| Tier | Owner | Created | Destroyed | Survives |
|---|---|---|---|---|
| Host | process entry | process start | process exit | everything |
| `EngineRuntime` | host | host `Init` | host `Exit` / device reset | world transitions, surface loss |
| `IGameInstance` | `EngineRuntime` | `EngineRuntime::Initialize` | `FinalizeShutdown` | world transitions, surface loss |
| `World` | `EngineRuntime` via `WorldContext` | `OpenWorld` | `OpenWorld` / shutdown | surface loss only |
| World objects | `World` | during world open / gameplay | with the World | nothing |

The single new rule, and the reason for this document:

> **`IGameInstance` must survive the destruction of a `World`.**
> Any state that must outlive a level belongs to the game instance, never to the World.

Note the deliberate difference from the current implementation: `World` moves from
game ownership to engine ownership. The game instance *populates* a World; it does
not create, destroy, or sequence one.

### Generations

Three independent monotonic counters, each answering one question:

| Generation | Advances when | Answers |
|---|---|---|
| `SessionGeneration` | a new `EngineRuntime` is initialized | "is this the same engine session?" |
| `WorldGeneration` | a World is successfully opened | "is this the same level instance?" |
| `SurfaceGeneration` | a surface is successfully loaded | "are these GPU resources still valid?" |

`SurfaceGeneration` behavior is unchanged from the implemented design.

## Module decomposition

| Module | Public responsibility | Dependencies |
|---|---|---|
| `Core` | `RuntimeResult`, `Owned`/`Borrowed`, `BuildConfig`, diagnostics, math gateway | none |
| `Application` | `ApplicationLaunchDesc`, `InputSnapshot`, `ReloadReason`, **`FrameTime`** | `Core` |
| **`World` (new, Engine)** | `WorldId`, `World` container, lifetime phases, deferred destruction, tick dispatch | `Core` |
| `EngineRuntime` | session lifecycle, `WorldContext`, frame phases, `IGameInstance` contract | `Core`, `Application`, `World`, `GraphicsRHI` |
| `GameFramework` (Framework) | gameplay semantics built on the engine World: game mode, controller, pawn | `EngineRuntime`, `World` public contracts |
| `Sandbox` (Project) | one `IGameInstance` implementation and game content | public Engine/Framework contracts |

### Required boundary change — ADR-0007

`World` currently lives in `Framework/Source/GameFramework`. Dependency rule 4
forbids Engine from depending on Framework, which is precisely why `EngineRuntime`
cannot own a World today.

**Proposal:** move the World *container and lifetime* into a new Engine runtime
module `Engine/Source/Runtime/World`. Framework keeps **gameplay semantics** —
game mode, game state, controller, pawn, character — built on top of it.

| Option | Advantages | Rejected because |
|---|---|---|
| **A. World container moves to Engine** | Engine can sequence transitions, guarantee ordering, own deferred destruction, and later extract render data without traversing gameplay types. Matches how Unreal places `UWorld` in the Engine module. | — (selected) |
| B. Engine owns an abstract `IWorld` interface implemented by Framework | Preserves the current boundary with no ADR. | Puts a virtual dispatch layer on the hottest object in the engine, and the interface would have to grow every time the engine needs world data. |
| C. Keep World in the game instance; add `IGameInstance::OnOpenWorld` | No module change at all. | Every game reimplements world lifetime, ordering, and deferred destruction. The engine cannot guarantee the invariants this design exists to guarantee. |

Option A narrows an accepted rule and therefore requires an ADR before
implementation, per Constitution principle IV.

### Deferred, but seated

| Future system | Seat reserved by this design | Not built now |
|---|---|---|
| Subsystems (`EngineSubsystem`, `GameInstanceSubsystem`, `WorldSubsystem`) | the three lifetime tiers + the frame phase list | registration, discovery, dependency ordering |
| Renderer / RenderScene | the `Extract` and `Render` phases | any renderer code |
| Object model | `World` owns storage; `PostTick` owns destruction | **Delivered, in two tiers.** ADR-0008 chose handle-based entity storage; feature 005-world-entity-transform implemented `EntityId`, the per-entity transform record, hierarchy, and destruction through the `DeferredRelease` safe point, and removed the synthetic `ReleaseToken` seam. ADR-0011 then added the L2 `ObjectRuntime` tier above it — typed objects, one generation-checked identity each, an explicitly owned table, class-level type, and construction from a type name — with **no garbage collector**, and feature 008-object-runtime-core implemented its stages 1 and 2. Entity storage stays slot-based and no entity is an `Object`. A gameplay object layer (Actor/Component) remains Framework's, and is still not built; ADR-0011 records the five lifetime constraints it must satisfy. |
| Asset system | `WorldDesc` carries an opaque identifier today, an asset reference later | loading, cooking, streaming |

## Public contracts

Sketches, not final signatures. Types live in the modules named above.

### Time — `Application/Public/FrameTime.h`

Engine-owned. Introduced now because it appears in every gameplay signature and is
expensive to change later, even while dilation and pause remain unused.

```cpp
struct FrameTime final {
    double deltaSeconds     = 0.0;  // after pause and dilation; 0.0 while paused
    double realDeltaSeconds = 0.0;  // unscaled, always advances
    double worldTimeSeconds = 0.0;  // accumulated deltaSeconds since world BeginPlay
    std::uint64_t tickIndex  = 0;   // advances every gameplay tick
    std::uint64_t frameIndex = 0;   // advances every submitted frame — NOT the same counter
    bool paused = false;
};
```

`tickIndex` and `frameIndex` are separate. A skipped presentation must not stall
the gameplay counter, which is a defect in the current implementation.

### World — `World/Public/World.h`

```cpp
enum class WorldPhase : std::uint8_t {
    Created,      // storage exists; game instance may populate it
    Playing,      // BeginPlay dispatched; ticking
    EndingPlay,   // EndPlay dispatched; no new objects, no ticking
    Destroyed,
};

class World final {
public:
    [[nodiscard]] WorldId Id() const noexcept;
    [[nodiscard]] WorldGeneration Generation() const noexcept;
    [[nodiscard]] WorldPhase Phase() const noexcept;
    [[nodiscard]] double TimeSeconds() const noexcept;

    // Object creation/destruction API arrives with ADR-0008. Destruction is
    // always a request; it takes effect in the PostTick phase.

private:
    friend class WorldContext;   // only the engine drives these
    Core::RuntimeResult BeginPlay();
    void Tick(const Application::FrameTime& time);
    void FlushPendingDestruction();
    void EndPlay() noexcept;
};
```

`BeginPlay` is dispatched **after** every startup object exists, never during
construction. This is stated as a contract now so that the object model cannot
violate it later.

### Game entry — `EngineRuntime/Public/IGameInstance.h`

Replaces `IGameRuntimeClient`. Narrower, and free of graphics.

```cpp
struct GameInstanceContext final {
    RuntimeSessionGeneration sessionGeneration;
    EngineRuntime& engine;   // for OpenWorld requests; borrowed for OnInit..OnShutdown
    // No IGraphicsDevice. The game does not own GPU resources.
};

class IGameInstance {
public:
    virtual ~IGameInstance() = default;

    // Play session — brackets every world this instance opens.
    [[nodiscard]] virtual Core::RuntimeResult OnInit(const GameInstanceContext&) = 0;
    virtual void OnShutdown() noexcept = 0;

    // Which world the engine opens first.
    [[nodiscard]] virtual WorldDesc StartupWorld() const = 0;

    // Populate the world before BeginPlay. Called once per world, in phase Created.
    [[nodiscard]] virtual Core::RuntimeResult OnWorldOpening(World&, const WorldDesc&) = 0;

    // Called after EndPlay, before the world is destroyed. Must be idempotent.
    virtual void OnWorldClosing(World&) noexcept = 0;

    // Optional game-global update, after the world tick. Runs even with no world.
    [[nodiscard]] virtual Core::RuntimeResult OnTick(const Application::FrameTime&) {
        return Core::RuntimeResult::Success();
    }
};

using GameInstanceFactory = Core::Owned<IGameInstance> (*)();
```

Removed from the current interface: `OnRenderFrame`, `OnRenderSurfaceLoaded`,
`OnRenderSurfaceUnloading`, and the graphics device in the startup context.
Surface events become an engine concern once the Renderer exists; until then the
Sandbox triangle is carried by a temporary engine-side path, not by the game
contract.

### Engine — `EngineRuntime/Public/EngineRuntime.h`

```cpp
class EngineRuntime final {
public:
    EngineRuntime(GraphicsRHI::IGraphicsDevice&, GameInstanceFactory,
                  RuntimeSessionGeneration, RuntimeFailureInjection = {});

    // Session
    [[nodiscard]] Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc&);
    [[nodiscard]] Core::RuntimeResult BeginShutdown();
    [[nodiscard]] Core::RuntimeResult FinalizeShutdown();

    // Presentation surface — unchanged semantics
    [[nodiscard]] Core::RuntimeResult LoadRenderSurface(Application::ReloadReason,
                                                        GraphicsRHI::RenderSurfaceDesc);
    [[nodiscard]] Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason);

    // Frame
    [[nodiscard]] Core::RuntimeResult Tick(double realDeltaSeconds,
                                           const Application::InputSnapshot&);
    [[nodiscard]] Core::RuntimeResult RenderFrame();

    // World — the new operation
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(WorldDesc);  // applied in PreTick
    [[nodiscard]] World* CurrentWorld() noexcept;                   // null between worlds

    // Time control
    void SetPaused(bool) noexcept;
    [[nodiscard]] Core::RuntimeResult SetTimeDilation(double);

    // Observation
    [[nodiscard]] SessionState  Session() const noexcept;
    [[nodiscard]] SurfaceState  Surface() const noexcept;
    [[nodiscard]] bool CanTick() const noexcept;    // session running && world playing
    [[nodiscard]] bool CanRender() const noexcept;  // CanTick && surface loaded
};
```

`RequestOpenWorld` never executes immediately. It records a request that the next
`PreTick` applies, so a world can be opened from inside gameplay code without
destroying the object graph currently being iterated.

## Lifecycle state model

State is split into two independent axes, plus the world phase owned by
`WorldContext`. Collapsing them was the source of problem 3.

```cpp
enum class SessionState : std::uint8_t {
    Constructed, Initialized, Running, ShuttingDown, Terminated
};

enum class SurfaceState : std::uint8_t {
    None,    // no window bound
    Bound,   // window bound, no GPU surface resources
    Loaded,  // drawable
};
```

### Transition table

Validation moves from scattered `if (state_ != X)` checks into one table, so that
adding a state later is a data change rather than an edit in seven methods.

| Operation | Required `SessionState` | Required `SurfaceState` | Result |
|---|---|---|---|
| `Initialize` | `Constructed` | any | → `Initialized`; opens the startup world |
| `RequestOpenWorld` | `Initialized`, `Running` | any | queued; applied in `PreTick` |
| `LoadRenderSurface` | `Initialized`, `Running` | `None`, `Bound` | → `SurfaceState::Loaded` |
| `Tick` | `Running` | any | gameplay advances |
| `RenderFrame` | `Running` | `Loaded` | one frame submitted or skipped |
| `UnloadRenderSurface` | any except `Terminated` | `Loaded` | → `None`; session and world unaffected unless reason is `Shutdown` |
| `BeginShutdown` | any except `Terminated` | any | → `ShuttingDown`; world `EndPlay` |
| `FinalizeShutdown` | any | any | → `Terminated`; idempotent |

`SessionState::Running` now means "a world is playing", not "a surface exists".
This is what allows gameplay to continue while an Android window is gone, and what
lets the host decide whether to keep pumping ticks in the background.

### Session sequence

```mermaid
sequenceDiagram
    participant Host
    participant Engine as EngineRuntime
    participant Game as IGameInstance
    participant World

    Host->>Engine: Initialize(launch)
    Engine->>Game: OnInit(context)
    Engine->>Game: StartupWorld()
    Engine->>World: create (phase Created)
    Engine->>Game: OnWorldOpening(world, desc)
    Engine->>World: BeginPlay()  (phase Playing)
    Note over Engine: SessionState = Running

    loop each frame
        alt focused
            Host->>Host: poll device, assemble one InputSnapshot
        else focus lost (mSettings.mFocused false)
            Host->>Host: Interrupt() -- release everything held, no poll
        end
        Host->>Engine: Tick(realDelta, input)
        Engine->>Engine: phase Input: copy the snapshot into session storage
        Engine->>Game: OnTick(context) -- context.input is the session's copy
        Host->>Engine: RenderFrame()
    end

    opt surface lost or backgrounded (IApp::Unload)
        Host->>Host: Interrupt() -- release everything held
        Host->>Engine: Tick(0, releasedSample)
    end

    Host->>Engine: BeginShutdown()
    Engine->>World: EndPlay()
    Engine->>Game: OnWorldClosing(world)
    Engine->>World: destroy
    Engine->>Game: OnShutdown()
    Host->>Engine: FinalizeShutdown()
```

**The host's half of the loop.** The snapshot the host passes is assembled from
a *poll* of current device state, once per frame the host updates, never from an
event queue of its own. Press and release edges are derived by the host against
its own previous published sample, so a frame the host skips leaves no backlog
and a reader never has to retain a previous snapshot. An interruption publishes
a sample releasing everything held; the first sample after it is a baseline that
reports what is genuinely held and emits no press edges. All of this lives in
`Engine/Source/Programs/Launcher/Private/FoundationHost` and none of it is
visible to the engine, which receives a plain value.

**The three interruption triggers do not arrive the same way.** Surface loss and
backgrounding arrive at `IApp::Unload`, and the host answers them with the extra
`Tick(0, releasedSample)` the diagram shows -- a full frame, run outside the run
loop's own `Update`; see
[04-runtime-lifecycle.md](04-runtime-lifecycle.md#frame-phases). Focus loss
arrives at neither callback: the pinned foundation assigns `mSettings.mFocused`
on `WM_KILLFOCUS` and schedules no reload, and its Windows input layer never
clears its value array, so the run loop keeps calling `Update` with a poll that
still reports the last key state. The host therefore reads that flag in `Update`
and, for every frame focus is gone, makes that frame's own sample an interruption
instead of a poll -- no extra frame, and no window in which a stale poll can move
the game. It is one interruption per excursion rather than per frame in the sense
that matters: the assembler stays in its baseline state throughout, so the first
sample after focus returns emits no press edge.

## Frame phase model

The frame becomes a named sequence with stated invariants. This is the extension
point that makes a subsystem framework additive later.

> As implemented, `PreTick` and `PostTick` below are named `WorldTransition` and
> `DeferredRelease` (`EngineRuntime/Public/FramePhase.h`) — clearer names for the
> same two invariants. See [04-runtime-lifecycle.md](04-runtime-lifecycle.md) for
> the authoritative, current phase list and names.

| Phase | Runs | Invariant |
|---|---|---|
| `BeginFrame` | advance clock, apply dilation/pause, bump `tickIndex` | no gameplay state changes |
| `Input` | **copy** the host-supplied `InputSnapshot` into session-owned storage, before any game update of this frame | every reader in the frame sees the session's copy, not the caller's argument |
| `PreTick` | **apply a pending world transition** | the only point where a World is created or destroyed |
| `Tick` | `World::Tick`, then `IGameInstance::OnTick` | creation is queued; destruction is queued; nothing is deleted |
| `PostTick` | flush pending destruction, then pending creation | the only point where world objects are deleted |
| `Extract` | *(reserved)* build the render snapshot | read-only over world state |
| `Render` | *(reserved)* renderer records commands | no world access at all |
| `Present` | acquire, submit, bump `frameIndex` | may skip without affecting `tickIndex` |
| `EndFrame` | diagnostics, statistics | no state changes |

Three rules carry most of the value:

1. **A World is only created or destroyed in `PreTick`.**
2. **A world object is only deleted in `PostTick`.**
3. **`Extract` and `Render` never mutate world state.**

Rule 3 is what keeps a future render thread possible without changing gameplay
APIs; rules 1 and 2 are what keep the object graph safe to iterate.

### The safe points

A **safe point** is a moment when nothing is traversing object or entity
storage, and therefore the only kind of moment at which storage may be
released. This document originally named one; [ADR-0011](Decisions/0011-object-runtime-and-owned-object-model.md)
observed that there have always been two *in the frame*, and named the second
rather than adding it.

| Where | Runs | Applies |
|---|---|---|
| `WorldTransition` | before `Tick` | World creation and destruction ([ADR-0007](Decisions/0007-engine-owned-world-lifetime.md)), and immediate object destruction — the case where an owner must destroy what it owns before something those objects borrow disappears in the same phase |
| `DeferredRelease` | after `Tick`, before `Extract` | the ordinary pending-destroy flushes |
| Closing a World **outside** the frame loop — `BeginShutdown`, and the startup-failure rollback | between frames, with no phase executing | the same two things `WorldTransition` applies, for the last World a session ever has |

`Extract`, `Render`, and `Present` are **never** safe points: they read state
that must not change under them.

**Why the third row is not a third kind of thing.** It applies exactly what
`WorldTransition` applies — end play, notify closing, destroy — to the last
World, reached from a callback rather than from a phase. The game is given
`IGameInstance::OnWorldClosing` there just as it is at a world switch, so what
it may ask for there has to be the same: an immediate destruction is legal, and
a deferred request is applied. It qualifies as a safe point more plainly than
either frame phase does, because no phase is executing at all.

The flush on that path is not optional bookkeeping. `Destroy` is a request, and
requests are applied only by `FlushPendingDestroy`; inside a frame that runs
during `DeferredRelease`, but no frame follows shutdown. Without it every
ordinary shutdown would reach `~ObjectTable` still holding what the game asked
to release — nothing lost in memory terms, since teardown destroys what it
holds, but the live count is the guard that replaces the collector, and a guard
that trips on every clean run reports nothing.

`DeferredRelease` performs three steps, in this pinned order:

```text
DeferredRelease:
  1. ObjectTable::FlushPendingDestroy()            (L2, ADR-0011)
  2. WorldContext::FlushCurrentWorldRelease()      (L5)
  3. WorldContext::SettleCurrentWorldTransforms()  (L5, ADR-0009)
```

Step 1 precedes step 2 so that an object destroyed in the flush, whose
destructor releases an entity it owned, has that release applied in the **same**
frame rather than the next. Step 3 stays last because the World must be fully
settled before `Extract` reads it. `EngineRuntime` records a diagnostic marker
for each step, so the order is observable in a trace rather than only in the
source.

The object table sits at L2 and frame phases live at L4, so the table cannot
identify a safe point itself. The engine session declares one by opening an
`ObjectControl::OpenApplyScope` / `OpenCloseScope` — in the two phases above, on the out-of-frame
world-closing path, and nowhere else. The table knows only *that* a safe point
is open, never where it is.

## World transition protocol

```mermaid
stateDiagram-v2
    [*] --> NoWorld
    NoWorld --> Opening: PreTick applies request
    Opening --> Playing: OnWorldOpening -> BeginPlay
    Playing --> Closing: PreTick applies request / BeginShutdown
    Closing --> NoWorld: EndPlay -> OnWorldClosing -> destroy
    Opening --> NoWorld: open failed
```

Ordered steps applied in one `PreTick`:

1. If a world is playing: `World::EndPlay()`.
2. `IGameInstance::OnWorldClosing(world)`.
3. Destroy the world; `CurrentWorld()` is null from here.
4. Create the replacement world; `WorldGeneration` advances.
5. `IGameInstance::OnWorldOpening(world, desc)`.
6. `World::BeginPlay()`.

The game instance object is untouched by all six steps. That is the property the
whole design exists to establish.

**Failure at step 4 or 5** leaves `CurrentWorld()` null and `SessionState` at
`Initialized`. The engine does not retry and does not fall back to the previous
world — that world is already gone. The host receives a named failure and decides
whether to open another world or shut down.

## Failure model

`RuntimeResult` is kept as-is and gains an explicit severity so that not every
failure kills the session:

| Severity | Meaning | Example | Engine reaction |
|---|---|---|---|
| `Recoverable` | the operation failed; the session is intact | world open failed, surface temporarily unusable | report to host; keep the session |
| `Fatal` | an invariant required by the session is broken | graphics init failed, game instance init failed | ordered teardown in reverse order |

Two behaviors in the current implementation are corrected:

- **`EngineRuntime` no longer shuts itself down from inside `Initialize`.** A
  failed `Initialize` releases only what it created, leaves `SessionState` at
  `Constructed`, and returns. The host is the only caller of `FinalizeShutdown`.
- **A failed gameplay tick no longer forces shutdown from inside the runtime.** It
  returns a `Fatal` result; the host decides. Policy belongs to the host.

Partial-initialization teardown keeps the existing rule: release, in reverse order,
exactly the stages that reported success.

## Threading and synchronization

Single-threaded by design. All engine, world, and game callbacks execute serially
on the application main thread.

`JETENGINE_ENABLE_THREAD_VALIDATION` keeps validating thread affinity in Debug and
Automation and compiles out in Release, unchanged from the current design.

The frame phase list is the mechanism by which threading can be introduced later
without touching gameplay contracts: `Extract` produces a snapshot, and only
`Render`/`Present` would move off the main thread. No design in this document
assumes a single thread beyond that.

## Observability

Extend the existing `DiagnosticRecorder` with the phase and the world generation:

```cpp
struct RuntimeDiagnostic final {
    std::uint64_t sequence;
    FramePhase    phase;              // new
    const char*   stage;
    DiagnosticOutcome outcome;
    std::uint64_t sessionGeneration;
    std::uint64_t worldGeneration;    // new
    std::uint64_t surfaceGeneration;
    std::string   message;
};
```

The existing `Lifecycle/entry-lifecycle.json` automation artifact gains
`worldGeneration` and a `world.open` / `world.close` event pair, so that world
transitions become externally verifiable the same way surface transitions are today.

Unchanged: Release allocates no event storage and emits no JSON.

## Verification strategy

The most valuable addition is a **headless host**, which is also the proof that
`EngineRuntime` does not depend on The Forge `IApp`.

| Test level | Covers |
|---|---|
| `HeadlessHost` + `NullGraphicsDevice` | full session: init → open world → N ticks → open second world → shutdown, with no GPU |
| Transition table tests | every invalid operation from every state returns `InvalidTransition` and mutates nothing |
| Lifetime tests | game instance identity is unchanged across `OpenWorld`; `WorldId` and `WorldGeneration` change |
| Phase-order tests | a recording harness asserts the exact phase sequence, including "no destruction outside `PostTick`" |
| Existing surface tests | unchanged; plus "world keeps ticking with `SurfaceState::None`" |
| Android integration | surface recreation preserves `WorldGeneration` and game instance identity |

The headless host must live in `Engine/Tests` and use only public contracts. If it
cannot drive the whole lifecycle, the lifecycle is over-coupled to the host.

## Migration plan

Each step leaves Windows and Android buildable and is independently reviewable.

| # | Step | Touches |
|---|---|---|
| 1 | ADR-0007: move the World container to Engine; Framework keeps gameplay semantics | Docs, constitution check |
| 2 | ADR-0008: choose the object model (Actor/Component vs entity storage) | Docs; supersedes roadmap 003.06–003.13 |
| 3 | Add `FrameTime`; split `tickIndex` from `frameIndex` | `Application`, `EngineRuntime` |
| 4 | Split `SessionState` / `SurfaceState`; introduce the transition table | `EngineRuntime` |
| 5 | Move `World` to `Engine/Source/Runtime/World`; add `WorldPhase`, `WorldGeneration` | `World`, `GameFramework`, build manifests |
| 6 | Add `WorldContext` + `RequestOpenWorld`; engine opens the startup world | `EngineRuntime` |
| 7 | Rename `IGameRuntimeClient` → `IGameInstance`; move world ownership out of Sandbox | `EngineRuntime`, `Sandbox` |
| 8 | Add the named frame phases and the phase-recording diagnostic | `EngineRuntime`, `Core` |
| 9 | Add `HeadlessHost` + `NullGraphicsDevice`; port lifecycle tests onto it | `Engine/Tests` |
| 10 | Remove `IGraphicsDevice&` from the game contract; carry the triangle engine-side | `EngineRuntime`, `Sandbox` |
| 11 | Correct failure ownership: no self-teardown in `Initialize`, no self-shutdown on tick failure | `EngineRuntime`, `JetEngineApp` |
| 12 | Add deferred destruction to `World` (empty queue until ADR-0008 lands) | `World` |

Steps 3, 4, and 11 are independent of the ADRs and can start immediately. Steps 5–7
are the substance and depend on ADR-0007. Step 12 depends on ADR-0008.

## Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| ADR-0007 narrows an accepted dependency rule | Governance rework | Present option B/C trade-offs in the ADR; keep the Engine `World` free of gameplay semantics so the rule change stays minimal |
| Renaming the game contract breaks the only project | One-time churn | Do it while exactly one project exists; steps 7 and 10 are contiguous |
| Phase list becomes a dumping ground | Frame logic sprawls | Phases are fixed by this document; adding one requires an ADR |
| Engine `World` accumulates gameplay concepts | The Engine/Framework split erodes | `World` owns identity, lifetime, storage, and dispatch only. Game mode, pawn, and controller stay in Framework, enforced by the existing boundary scanner |
| Two build manifests drift during step 5 | Android build breaks late | Step 5 changes both manifests in the same commit and runs the Android build gate |

## Open questions

- [ ] Should `IGameInstance` survive a Windows device reset? ADR-0004 currently
      ends the whole session. With this tier model, preserving it becomes
      meaningful. Resolve when persistent game state exists — not before.
- [ ] Does `World` tick objects directly, or through a registration list? Depends
      on ADR-0008. Do not decide here.
- [ ] Should the host be allowed to tick while `SurfaceState::None` on Android, or
      should the engine force pause? Resolve with the first real Android gameplay test.

## Change history

| Date | Change | Author |
|---|---|---|
| 2026-08-06 | Initial proposal | — |
| 2026-08-15 | The two phases this document left reserved are now decided. [ADR-0009](Decisions/0009-render-scene-boundary.md) gives `Extract` its content — `World::ExtractRenderScene` appends one item per drawable entity into an `EngineRuntime`-owned `RenderScene` buffer, after the runtime resolves the game's reported viewpoint into matrices — and `Render` its consumer, the new `Renderer` module, which retires `BuiltinTriangle`. Layer placement follows [09-runtime-layers.md](09-runtime-layers.md): the simulation calls down into the render service. It also places `World::UpdateTransforms()` at the end of `DeferredRelease`, so the World is fully settled before anything reads it. The "future render thread" this document justified rule 3 with is now backed by a data rule: the snapshot may hold no pointer, no `EntityId`, and nothing requiring `World` to interpret. Implemented by 006-render-scene-boundary on the same date. | Thai Pham |
| 2026-08-07 | Accepted. Implemented in full by 004-core-lifecycle-architecture (US1-US6): ADR-0007 accepted and the `World` container moved to `Engine/Source/Runtime/World`; `SessionState`/`SurfaceState` split with a data-driven transition table; the nine frame phases shipped as `BeginFrame, Input, WorldTransition, Tick, DeferredRelease, Extract, Render, Present, EndFrame` (`PreTick`/`PostTick` above renamed `WorldTransition`/`DeferredRelease`); `IGameInstance` replaced `IGameRuntimeClient` and is free of every graphics/frame/surface type, with the sample triangle carried temporarily by `EngineRuntime::Private::BuiltinTriangle` pending the `Renderer` module; a `HeadlessHost` proves the full lifecycle runs with no GPU. ADR-0008 (the object model) remains unwritten and out of scope for this feature. | Thai Pham |

## Accepted remediation authority of 2026-10-31

ADR0012–0018 are Accepted with repository-owner approval, and Constitution4.0.0 incorporates the exact read-only cooked-byte role. [Feature010](../../specs/010-architecture-remediation/plan.md) distinguishes the accepted target from current source; no production migration is claimed by this documentation sync. Current API examples above describe legacy implementation where the accepted target has not landed.

The accepted target restricts session object clients to request/resolve access, reserves apply authority to the sequencer and expires close access before World release. A documented ObjectRuntime-only atomic dispenser issues nonreused domains; it owns no object graph. World:Object stage3 and EntityId widening remain deferred.

Compile direction is `ForgeBackend -> GraphicsRHI`, with Launcher choosing the device; RHI never depends on its implementation. `Asset -> Core`, `AssetCooker -> Asset/Core`, `RenderCore -> Asset/GraphicsRHI`, and `EngineRuntime -> Asset` are the accepted content edges. Host injects the Asset-owned public byte source; Runtime never depends on Programs. The private source may use only public `Common_3/Utilities/Interfaces/IFileSystem.h` for read-only cooked bytes, with native types and source-content writes prohibited from public/runtime consumers.

[Session/World demand lifecycle](../../specs/010-architecture-remediation/contracts/asset-session-lifecycle.md) requires service initialization before OnInit, scope closure before World release, owner-thread completion after transition/before Tick, and cancellation/drain before service/host teardown. New worker behavior, input event integration, generic bindings and checked view results remain source tasks with native PC/Android and physical-device gates. Current same-frame snapshot and reverse-Z rules survive; jobs/publication/retention changes still need their separate later decisions.

## Feature010 lifetime authority

Games receive `ObjectAccess` values; session ownership/control is private. `OnWorldClosing(World&, ObjectCloseAccess)` receives a store/thread/epoch-bound borrow. Its copies expire on callback return, before object flush and World release, in normal transition, failed opening and shutdown. Close/apply/shutdown refuse creation before constructor/factory side effects. Existing-object destructor chains drain in the same flush. Full session reconstruction receives a new ObjectId domain; World and EntityId storage are unchanged. Surface unload waits for confirmed GPU completion before destroying renderer pipelines; failed waits retain resources for explicit retry. The implemented NV1 time/view checks reject invalid input before frame state mutation and skip invalid viewpoints.
