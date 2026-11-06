# Runtime Lifecycle

## Status

- Maturity: implemented and validation-backed
- Scope: `EngineRuntime`, `World`, `GameFramework`, and `Projects`
- Last reviewed: 2026-11-05
- Related: [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md), [ADR-0009](Decisions/0009-render-scene-boundary.md), [08-core-lifecycle-design.md](08-core-lifecycle-design.md)

`JetEngineApp` owns the application run and one current `EngineRuntime`. The
runtime owns three nested lifetimes -- the play session (`IGameInstance`), the
current `World`, and the frame -- and borrows the host-owned graphics device.
All callbacks run serially on the application main thread. Debug and
Automation validate that thread affinity; Release trusts the private host
contract and compiles the thread-id tracking out.

## Lifetime tiers

### Implemented Level-centric lifecycle (ADR-0026)

[ADR-0026](Decisions/0026-level-centric-management.md) was accepted for all affected
scopes on 2026-11-05; [Feature013](../../specs/013-level-centric-management/tasks.md)
tracks final acceptance. Phases 1-8 implement and verify the Level-root lifecycle;
the ADR-0025 path below remains the explicit World-root compatibility mode.
Tagged boot/open values distinguish a Level root from an authored World; old World
fields/defaults and eager profiles retain their meanings. No Level ID is fabricated
as an authored World identity.

OpenLevel preflights a direct main-Level descriptor and at most three required
initial populations before old close. Safe preflight failure preserves the playing
World. Once close starts, all old additive Stop passes (reverse admission order)
precede all Release passes, persistent last. Only certified member/native/CPU-scope
drain permits native World release. Then create a fresh World, configure/Prepare,
BeginPlay once, Start/settle/Ready and atomically publish the required initial set.
Same-main reopen and additive-as-main both restart; session PlayGame/ObjectTable
survive. Post-close failure cannot restore old content; unsafe cleanup retains owners.

Included AssetIds admit into at most sixteen concurrent slots including persistent
zero, without authored World declarations. Native Level handles are explicitly
mapped, not assumed equal to admission indices. Reuse waits for all acknowledged
obligations; current unadmitted status is Unloaded, with terminal outcomes retained
in the one session-wide 64-record history until eviction. History owns no plan;
old cancellation and destination preparation share the same four-owner/4 MiB bound.
Streaming/preload ignores validated main-only opening settings.

The one L6 manager is an invocation-bound arena borrow: exact session/epoch/outer
issuer and inherited candidate ceiling, reacquired per callback, never rebound to
a new World. Safe worldless game frames allow open/status/statistics only; Configure,
cleanup, construction and outside-invocation access grant no usable manager.
Candidate intents stage until commit; own-only lookup/visibility does not authorize
peer/global effects. Surface recreation preserves gameplay; session reset expires
access and drains obligations. L3 packets/fences retire without native World pointers.

Before shared extraction, generic native driver and leased forwarding tests support
two actual project-owned v1-Level proofs with fixed entries and no World wrappers.
Those historical proofs precede the now implemented Level-v2/manager/dynamic
admission and guarded production migration. Final same-source acceptance is
recorded separately from implemented ownership in the feature evidence.

### LevelStreaming lifecycle (ADR-0025; implemented)

[ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md), accepted
2026-11-03, adds Level instances inside the one World. The eager Legacy/PlayObjects
sequences below keep their successful-Initialize ready-World guarantee.
LevelStreaming is an explicit opt-in profile with deferred initial startup.

Deferred Initialize reports session initialized/Startup Preparing with no current
World. GetStartupStatus copies Preparing/Ready/Failed separately from Initialize.
Prepare all required plans (at most four including persistent) without
constructors. At WorldTransition own one candidate World, construct/configure
all native groups and managed Level scopes before the first constructor, then
persistent/declaration cohorts, Prepare, native BeginPlay once, Start/settle,
candidate Ready notifications, then publish all required populations together.
Safe Preparing/Failed continues session-only OnFrame and host startup observation.
The gameplay request/status/OpenWorld recovery facade is session-scoped and works
without a published World. Unsafe retained cleanup suppresses ordinary frames. Source/config/codec
preflight never constructs gameplay objects; required activation failure rolls back
all initial populations, preserving every Stop before any Release.

Later activation prepares while survivors play, activates one bounded cohort and
publishes its Level atomically without another World BeginPlay. Per-slot desired
revisions/tokens reconcile round-robin; a failed revision never retries implicitly.
Candidate-origin requests wait for a later transition after successful commit.
Logical unload commits only at WorldTransition after callbacks unwind: expire the
affected Level views/bindings, notify closing, reverse Stop before reverse Release.
Object/entity disposal and transform settlement remain DeferredRelease. Unloaded
requires certified native/group/CPU-scope teardown and dropped residency claims;
real GPU fence/pin obligations may remain lower-service-owned and budget-charged.

Travel preflights destination plans before closing the old World. Whole-World
cleanup preserves all Stops before any Release, streamed populations in reverse
declaration order and persistent last in each pass. Uncertified cleanup retains
all backing owners and blocks unsafe apply/publication/replacement. Close clears
provider slots before generation reuse; supported copied-view use ends at root
destruction. Surface recreation preserves logical Level/object identity.
No source parser, extra host loop, new worker authority or incremental constructor
protocol is added. See the [complete sequencing contract](../../specs/012-world-level-streaming/contracts/runtime-integration.md).

Preload retains a validated Loaded plan without native groups or gameplay hooks.
It never downgrades Active/pending Active, and rejects pending unload. Cancellation
remains charged until acknowledgement, even if a newer Active target is accepted.
Queued Level visibility commits at WorldTransition and only gates extraction;
object visibility, update permission and viewpoint selection remain independent.
Four retained owners and the source's 4 MiB reservation are aggregate limits.
Windows/MuMu evidence is distinct from physical-device/OS-window-loss acceptance;
see [feature validation](../../specs/012-world-level-streaming/contracts/validation-contract.md).

```mermaid
flowchart TD
    Host["Host process — JetEngineApp / HeadlessHost"]
    Host --> Engine["EngineRuntime — engine session"]
    Engine --> Instance["IGameInstance — play session"]
    Instance -.RequestOpenWorld.-> Ctx
    Engine --> Ctx["WorldContext — current world slot"]
    Ctx --> World["World — persistent and required initial Levels"]
```

| Tier | Owner | Created | Destroyed | Survives |
|---|---|---|---|---|
| Host | process entry | process start | process exit | everything |
| `EngineRuntime` | host | host `Init` | host `Exit` / device reset | world transitions, surface loss |
| `IGameInstance` | `EngineRuntime` | `EngineRuntime::Initialize` | `FinalizeShutdown` | world transitions, surface loss |
| `World` | `EngineRuntime`, via `WorldContext` | applied `RequestOpenWorld` | applied `RequestOpenWorld` / shutdown | surface loss only |

The rule this document exists to state precisely:

> **`IGameInstance` survives the destruction of a `World`.** Any state that
> must outlive a whole World belongs to the game instance. A persistent Level
> survives additive Level changes, but closes with its owning World.

`World` (`Engine/Source/Runtime/World`) is an Engine module, not a Framework
one -- moved there by [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md)
so that `EngineRuntime` can sequence transitions, guarantee ordering, and own
deferred destruction without depending on Framework. `GameFramework` builds
gameplay semantics on top of the public `World` contract. Legacy project
modules implement `IGameInstance` directly.
[ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md) supersedes
the earlier project-only adapter restriction: the accepted PlayObjects target
places a private `IGameInstance` adapter in GameFramework, with project-owned
PlayGame specializations. Both checked project sources are implemented as
opt-in PlayObjects composition.

### Accepted managed lifetime extension (ADR-0024)

Accepted on 2026-11-02 and implemented by Feature011. These managed sequences
coexist with the default Legacy path below; [tasks](../../specs/011-playobject-lifecycle/tasks.md)
record actual native and device acceptance.

Launcher bootstrap owns the checked application source across native Init/Exit
resets. EngineRuntime borrows it and owns each created session adapter. The
Framework source owns a fixed 64-slot/64-KiB no-reference-count validation arena;
PlayGame belongs to the session adapter, and each PlayObject has one native
ObjectId and one association with the existing simulation World. The source
outlives every supported arena-bearing value use. Views reject closed World or
session bindings while that source lives; invoking after root destruction is
outside the native borrow contract. Surface changes preserve gameplay bindings.

Opening is an owned candidate transaction: asset scope/opening callback,
Prepare cohort, native BeginPlay and settlement, new OnWorldReady/Start,
settlement again, then publication. Constructor/binder work has no gameplay
authority. An opening failure rolls back the candidate while its backing World
still exists. Candidate-origin level requests are buffered until a later
committed callback and discarded on rollback.

Closing denies normal admission/mutations, begins asset-scope close, ends play,
and invokes OnWorldClosingChecked with an expiring owner-issued close capability.
Framework marks the full population Ending, runs manager closing, all required
reverse-admission Stops, then all required reverse-admission Releases. Stop has
cleanup-only access; Release and saved normal views cannot issue World commands.
Hooks latch attempts before invocation and never replay on internal cleanup retry.
Only fully cleaned native instances can be disposed before the World disappears.

GameCleanupResult carries both a result and releaseReady. A completed callback
failure is reported after safe teardown; incomplete cleanup retains candidate,
World/provider/native ownership and denies Tick, extraction, replacement, native
flush and DestroyAll. OnShutdownChecked similarly gates adapter/session teardown.
Completed errors remain observable through Terminated. Host drops Runtime/device/
worker ownership or starts another session only after safe Terminated state.
The existing destructor still terminates if safe finalization is impossible.

Successful managed OnTick certifies safe logical cleanup before Runtime's native
release point. A failed OnTick keeps the existing early return and cannot trigger
an unconditional flush; failed gameplay/transition ticks suppress new frame
publication. Existing initial post-open rendering remains supported. Ending cause
is write-once: removal followed by an update failure retains Removed and reports
the failure separately. SessionEnded covers shutdown/reset without inventing
host provenance. Native destructors dispatch no author lifecycle.

Default ready and checked-close/shutdown seats preserve legacy callbacks exactly
once; the captureless factory path remains supported. These source/ABI extensions
require same-source Windows and Android rebuilds, with no mixed-binary guarantee.

### Generations

Three independent monotonic counters, each answering one question:

| Generation | Advances when | Answers |
|---|---|---|
| `SessionGeneration` | a new `EngineRuntime` is initialized | "is this the same engine session?" |
| `WorldGeneration` | a World is successfully opened | "is this the same World instance?" |
| Level slot generation | a new native Level instance is admitted | "is this the same Level population?" |
| `SurfaceGeneration` | a surface is successfully loaded | "are these GPU resources still valid?" |

## Build-profile instrumentation

| Capability | Debug | Release | Automation |
|---|---:|---:|---:|
| Lifecycle state correctness | yes | yes | yes |
| Compiler/linker debug symbols | yes | no | yes (optimized) |
| Main-thread validation | yes | no | yes |
| In-memory lifecycle diagnostics | yes | no | yes |
| Failure injection, finite runs, screenshots | no | no | yes |

`BuildConfig.h` is the single C++ view of these authored build switches. Release
retains state validation and human-readable returned failures, but allocates no
diagnostic event vector and emits no lifecycle JSON or automation screenshot code.
JetEngine currently has no separate verbose logger; operational failures remain
explicit `RuntimeResult` values in every profile instead of hidden log-only errors.

## Session state model

State is split into two independent axes plus the `World`'s own phase. A
`Running` session means "a world may be playing", not "a surface exists" --
this is what lets gameplay continue while an Android window is gone, and what
lets the host decide whether to keep ticking in the background.

```cpp
enum class SessionState : std::uint8_t {
    Constructed, Initialized, Running, ShuttingDown, Terminated,
};

enum class SurfaceState : std::uint8_t {
    None,   // no window bound
    Bound,  // window bound, no GPU surface resources
    Loaded, // drawable
};
```

Every operation is validated against one data table
(`EngineRuntime/Private/LifecycleTransitionTable.h`) rather than a scattered
`if (state_ != X)` check per method, so adding a state is a data change:

| Operation | Required `SessionState` | Required `SurfaceState` | Result |
|---|---|---|---|
| `Initialize` | `Constructed` | any | eager: opens the startup World; deferred: admits startup preparation |
| `RequestOpenWorld` | `Initialized`, `Running` | any | queued; applied in the next `WorldTransition` phase |
| `LoadRenderSurface` | `Initialized`, `Running` | `None`, `Bound` | → `SurfaceState::Loaded` |
| `Tick` | `Running` | any | gameplay advances |
| `RenderFrame` | `Running` | `Loaded` | one frame submitted or skipped |
| `UnloadRenderSurface` | any except `Terminated` | `Loaded` | → `None` |
| `BeginShutdown` | any except `Terminated` | any | → `ShuttingDown`; current World ends play |
| `FinalizeShutdown` | any | any | → `Terminated`; idempotent |

An operation whose preconditions fail returns a named `InvalidTransition`
failure and mutates nothing observable.

## Startup

```mermaid
sequenceDiagram
    participant Launcher
    participant EngineRuntime
    participant Game as IGameInstance
    participant World

    Launcher->>EngineRuntime: Initialize(launch)
    EngineRuntime->>Game: OnInit(context)
    EngineRuntime->>Game: StartupWorld()
    EngineRuntime->>World: create (phase Created)
    EngineRuntime->>Game: OnWorldOpening(world, desc)
    EngineRuntime->>World: BeginPlay()  (phase Playing)
    Note over EngineRuntime: SessionState = Running
```

A failed `Initialize` releases, in reverse order, only the stages that
reported success, and leaves `SessionState` at `Constructed` -- it does not
call `FinalizeShutdown` itself. Automation exposes deterministic `Initialize`
and `LoadRenderSurface` injection seams for this contract.

## Foundation host and device reset

The private Launcher FoundationHost is the only non-ForgeBackend source that adapts
the The Forge IApp lifecycle. It owns no game rules or World storage. For normal
resize, the host unloads and reloads only surface-dependent resources, so the
current game session and World survive.

For a The Forge device reset, the upstream Windows host performs a full lifecycle:

```text
Unload(all) -> Exit -> recreate window -> Init -> Load
```

JetEngine treats that sequence as the end of one runtime session followed by the
start of a new one. During the full Unload callback, JetEngine first ends gameplay
and World state, then releases surface resources. Exit finalizes durable services.
The new Init creates a new World. JetEngine does not add a second device-recovery
loop.

## Replaceable Android presentation surface

Android separates the process/runtime session from the native presentation
window. The private foundation host initializes one `JetEngineApp`, graphics
device, EngineRuntime, Sandbox game, and World before a window is necessarily
available. A valid window is borrowed only around one surface generation:

```text
Runtime Constructed -> Initialized
  -> bind window -> Load(InitialLoad) -> Running
  -> Unload(SurfaceRecreated) -> clear window -> Initialized
  -> bind replacement -> Load(SurfaceRecreated) -> Running
  -> FinalizeShutdown -> Terminated
```

`SurfaceRecreated` is platform-neutral and means presentation resources are
replaced without ending gameplay. It preserves the EngineRuntime session
generation, game-instance identity, and World identity. The surface generation is
zero before the first committed surface and advances once after each successful
surface load; it does not advance for bind, unload, clear, skipped cleanup, or a
failed load.

The pinned Android foundation callback map is:

| Android/foundation event | Host/runtime action | Ownership effect |
|---|---|---|
| `Init()` | Create graphics without a window and initialize EngineRuntime | Session/game-instance/World created once; surface absent |
| first `APP_CMD_INIT_WINDOW` -> `Load(RELOAD_TYPE_ALL)` | Bind current window and load `InitialLoad` | First surface generation becomes drawable |
| `APP_CMD_TERM_WINDOW` -> `Unload(RELOAD_TYPE_ALL)` | Mark non-drawable, unload `SurfaceRecreated`, then clear binding | Window-dependent resources end; session/game-instance/World survive |
| later `APP_CMD_INIT_WINDOW` -> `Load(RELOAD_TYPE_ALL)` | Bind replacement and load `SurfaceRecreated` | Later surface generation becomes drawable |
| pause/focus loss without window loss | Follow foundation scheduling; the host publishes an input interruption for every frame focus is absent (see [Frame phases](#frame-phases)) | No ownership transition |
| `Exit()` | Idempotent final shutdown and reverse-order release | Session/game-instance/World terminate exactly once |

The observable pinned-foundation evidence for `APP_CMD_TERM_WINDOW` is logcat tag
`the-forge-app` with exact message `term window`; it is not a literal callback
token in the log. A bounded device run that never observes that marker and the
correlated `SurfaceRecreated` sequence is inconclusive rather than passing.

No tick, extraction, acquire, submit, or present may occur while the host has no
committed drawable surface. Duplicate unload/clear and final shutdown are safe,
but a missing required load is never converted into a successful no-op.

## Frame phases

Nine named, ordered phases run every frame, recorded by `EnterPhase`/`ClearPhase`
around each step (`EngineRuntime/Public/FramePhase.h`):

| Phase | Runs | Invariant |
|---|---|---|
| `BeginFrame` | advance clock, apply dilation/pause | no gameplay state changes |
| `Input` | **copy** the host-supplied `InputSnapshot` into session-owned storage, before any game update of this frame | every reader in the frame sees the session's copy, not the caller's argument, so input cannot change underneath the frame |
| `WorldTransition` | advance World/Level preparation and queued intent; commit publication, close and visibility | no mid-callback graph mutation |
| `Tick` | `World::Tick`, then `IGameInstance::OnTick` | World-owned object destruction is only ever queued here, never applied |
| `DeferredRelease` | flush the World's pending-release queue, then settle transforms with `World::UpdateTransforms()` | the only phase where a World-owned object is actually released; the World is fully settled when it ends |
| `Extract` | build the render snapshot: the game reports its viewpoint, `EngineRuntime` resolves it into view and projection matrices, then `World::ExtractRenderScene` appends one item per drawable entity into the engine-owned buffer | read-only over world state |
| `Render` | `Renderer` records declared pipelines/geometry from the leased snapshot | no World/Level handle or gameplay access |
| `Present` | acquire, submit | may skip without affecting gameplay's own tick count |
| `EndFrame` | diagnostics, statistics | no state changes |

**What commitment means.** The phase does not merely mark input
immutable by convention -- it takes a copy. `EngineRuntime` holds an
`Application::InputSnapshot` member and assigns the tick's argument to it by
value during `Input`; the game update context then points at *that member*.
After the assignment, nothing the host does to its own value is observable by
any reader in the frame, and every reader in the frame -- `IGameInstance::OnTick`,
`CurrentViewpoint()`, anything else that asks -- observes identical values.

`EngineRuntime::CurrentInput()` returns a const reference to the committed
sample, and the free `SessionInput(EngineRuntime&)` in `IGameInstance.h` reaches
it from a game module that cannot include `EngineRuntime.h` without acquiring a
graphics include path the boundary scanner denies it -- the same shape
`SessionObjects` and `SessionClasses` already use. The reference is owned by the
session, valid for the frame that committed it, never to be retained past it,
and frame-thread only. Before the first commitment it is the default snapshot:
nothing held, no edges, zero deltas, sequence zero.

Input is committed whether or not a World is playing, and interpreting it
requires no World. The engine interprets none of it: which button means "move"
and what a drag does to a viewpoint are game decisions.

**A frame is a call to `EngineRuntime::Tick`, not a call to `IApp::Update`.**
Three things drive one, and every one of them runs the *whole* phase list above
-- `BeginFrame` through `DeferredRelease`, advancing `tickIndex` -- rather than
some reduced form:

| Driver | When | Delta |
|---|---|---|
| `IApp::Update` | every frame the host updates, which excludes frames with no drawable surface | the real frame delta |
| `IApp::Unload`, via the host's `PublishInputInterruption` | once per classified unload -- resize, device reset, Android backgrounding, shutdown -- before any teardown, so the release edge reaches the game while the session can still tick | `0.0` |
| `IApp::Update` while focus is absent | every frame from the one focus is lost to the one it returns; the frame's sample is an interruption rather than a poll, because the platform layer keeps reporting the last key state | the real frame delta |

The middle row is the one a reader is most likely to miss: it is a full frame the
run loop never asked for, driven from a callback whose name says nothing about
ticking. A zero delta is finite and non-negative, and the sample
it carries releases everything and holds nothing, so a game that writes only on
accumulated change performs no world write in it -- which is what keeps the
reload gates' payloads byte-identical across an unload. The host's side of all
three is described in
[Launcher/README.md](../../Engine/Source/Programs/Launcher/README.md#the-host-as-the-input-producer)
and [08-core-lifecycle-design.md](08-core-lifecycle-design.md).

Two rules carry most of the value:

1. **A World is only created or destroyed in `WorldTransition`.**
2. **A World-owned object is only released in `DeferredRelease`.**

The `DeferredRelease` settle, the `Extract` pass, and the `Render` consumer
are decided by [ADR-0009](Decisions/0009-render-scene-boundary.md) and
implemented by 006-render-scene-boundary: `Renderer::SceneRenderer` consumes
the snapshot, the `WorldContext` additionally settles a world it has just
opened so the first game update reads current placements, and the deleted
`BuiltinTriangle` path is gone (see
[Renderer/README.md](../../Engine/Source/Runtime/Renderer/README.md) for the
one residue that remains).

The read-only rule for `Extract` and `Render` is not a convenience: it is what
keeps a future render thread possible without changing the gameplay API. ADR-0009
turns it into a property of the data by requiring the snapshot to be a value with
no pointer, no `EntityId`, and nothing that needs `World` to interpret.

## World transition protocol

```mermaid
stateDiagram-v2
    [*] --> NoWorld
    NoWorld --> Opening: WorldTransition applies request
    Opening --> Playing: OnWorldOpening -> BeginPlay
    Playing --> Closing: WorldTransition applies request / BeginShutdown
    Closing --> NoWorld: EndPlay -> OnWorldClosing -> destroy
    Opening --> NoWorld: open failed
```

`RequestOpenWorld` never applies immediately -- it records a request that the
next `WorldTransition` phase applies, so a world can be requested from inside
gameplay code without destroying the object graph currently being iterated. A
second request recorded before the pending one is applied replaces it.

The legacy eager sequence below is distinct from deferred destination preflight
and checked cleanup described above; it is not a substitute for that protocol:

1. If a world is playing: `World::EndPlay()`.
2. `IGameInstance::OnWorldClosing(world)`.
3. Destroy the world; `CurrentWorld()` is null from here.
4. Create the replacement world; `WorldGeneration` advances.
5. `IGameInstance::OnWorldOpening(world, desc)`.
6. `World::BeginPlay()`.

The game instance object is untouched by all six steps -- that is the property
the whole tier model exists to establish. A failure at step 4 or 5 leaves
`CurrentWorld()` null and `SessionState` at `Initialized`; the engine does not
retry and does not fall back to the previous world, since that world is already
gone. The host receives a named failure and decides whether to open another
world or shut down.

## Shutdown

```text
BeginShutdown -> World EndPlay/destroy -> graphics idle
-> UnloadRenderSurface(Shutdown) -> FinalizeShutdown
-> destroy platform application -> process exit
```

On Android, `Exit()` is the final-shutdown authority even when a prior
`SurfaceRecreated` transition already removed the native window. It begins
shutdown when needed, unloads any remaining surface with `Shutdown`, clears a
residual binding only after dependent resources are gone, and releases
EngineRuntime before its graphics dependency. Windows retains ADR-0004's full
unload/device-reset session restart.

## Failure model

`RuntimeResult` carries an explicit `RuntimeResultSeverity`, set by the
operation that fails (the same `RuntimeResultCode` can be `Fatal` in one stage
and `Recoverable` in another):

| Severity | Meaning | Engine reaction |
|---|---|---|
| `Recoverable` | the operation failed; the session is intact | report to host; keep the session |
| `Fatal` | an invariant required by the session is broken | host performs ordered teardown |

`EngineRuntime` does not shut itself down from inside `Initialize`, and a
failed `Tick` or `RenderFrame` does not force shutdown from inside the
runtime -- both return the failure and let the host decide, based on
`Severity()`. Policy belongs to the host (`JetEngineApp`), not the engine.
Partial-initialization teardown releases, in reverse order, exactly the
stages that reported success.

## Threading policy

No module may create a long-lived thread without documenting:

- owner and shutdown signal;
- data ownership and synchronization;
- whether callbacks execute on that thread;
- how startup failure and shutdown join are handled;
- which public methods are thread-safe.

Threading is an implementation choice made after correctness and ownership are
established, not a default property of a module. The engine, world, and game
callbacks are single-threaded today; `JETENGINE_ENABLE_THREAD_VALIDATION` keeps
validating main-thread affinity in Debug and Automation and compiles out in
Release. The frame phase list is the mechanism by which threading can be
introduced later without touching gameplay contracts: `Extract` would produce a
snapshot, and only `Render`/`Present` would move off the main thread.

## Accepted remediation authority of 2026-10-31

ADR0012–0018 are Accepted with repository-owner approval, and Constitution4.0.0 incorporates the exact read-only cooked-byte role. [Feature010](../../specs/010-architecture-remediation/plan.md) distinguishes the accepted target from current source; no production migration is claimed by this documentation sync. Current API examples above describe legacy implementation where the accepted target has not landed.

The accepted target restricts session object clients to request/resolve access, reserves apply authority to the sequencer and expires close access before World release. A documented ObjectRuntime-only atomic dispenser issues nonreused domains; it owns no object graph. World:Object stage3 and EntityId widening remain deferred.

Compile direction is `ForgeBackend -> GraphicsRHI`, with Launcher choosing the device; RHI never depends on its implementation. `Asset -> Core`, `AssetCooker -> Asset/Core`, `RenderCore -> Asset/GraphicsRHI`, and `EngineRuntime -> Asset` are the accepted content edges. Host injects the Asset-owned public byte source; Runtime never depends on Programs. The private source may use only public `Common_3/Utilities/Interfaces/IFileSystem.h` for read-only cooked bytes, with native types and source-content writes prohibited from public/runtime consumers.

[Session/World demand lifecycle](../../specs/010-architecture-remediation/contracts/asset-session-lifecycle.md) requires service initialization before OnInit, scope closure before World release, owner-thread completion after transition/before Tick, and cancellation/drain before service/host teardown. New worker behavior, input event integration, generic bindings and checked view results remain source tasks with native PC/Android and physical-device gates. Current same-frame snapshot and reverse-Z rules survive; jobs/publication/retention changes still need their separate later decisions.

## Feature010 lifetime authority

Games receive `ObjectAccess` values; session ownership/control is private. `OnWorldClosing(World&, ObjectCloseAccess)` receives a store/thread/epoch-bound borrow. Its copies expire on callback return, before object flush and World release, in normal transition, failed opening and shutdown. Close/apply/shutdown refuse creation before constructor/factory side effects. Existing-object destructor chains drain in the same flush. Full session reconstruction receives a new ObjectId domain; World and EntityId storage are unchanged. Surface unload waits for confirmed GPU completion before destroying renderer pipelines; failed waits retain resources for explicit retry. The implemented NV1 time/view checks reject invalid input before frame state mutation and skip invalid viewpoints.

## Native input acquisition (ADR0019)

Launcher/Private/FoundationHost owns NativeInputAdapter on the native owner
thread. Windows subclasses the borrowed host window; Android composes public
native-app-glue callbacks and delegates a thin native entry through public
RUN_APPLICATION_MAIN. The Forge still owns the window, loop, queue consumption
and host lifecycle. Detach callbacks before session teardown; no native types or
IDs enter Application/Runtime/game contracts. The upstream pin is unmodified.
This is platform adaptation at L4, not a new Core or Runtime dependency.

## Feature013 Phase 3-4 source checkpoint (2026-11-06)

Phase 3 direct-Level v2 startup/tool/boot/closure/provider behavior is verified in
[US1 evidence](../../specs/013-level-centric-management/evidence/us1-startup.md).
Phase 4 implements the L6 invocation-bound manager and identical game/object
getters, verified across the final compiler/platform checkpoint in
[US2 evidence](../../specs/013-level-centric-management/evidence/us2-manager.md).
The accepted target paragraphs above include later work: full replacement/fault
acceptance, dynamic AssetId admission, source migration and final production
resource/lifecycle acceptance remain subsequent tasks. Older foundation-checkpoint
paragraphs are historical and do not override this later source checkpoint.

The manager adds no owner, pool, native public include, Core responsibility or
upward edge. One application arena records the exact outer callback/object issuer;
manager values capture its epoch/qualification/permission ceiling without allocating
validation slots. Candidate intents reuse native staging/history; lookup and
visibility remain restricted to that candidate. Copied Level status reports an
included unadmitted asset as Unloaded without admitting a slot. Dynamic load/preload
of such assets is still a later increment. Existing eager/World-root paths retain
their original identities and semantics; no production content migration is implied.

## Feature013 Phase 5-6 source checkpoint (2026-11-06)

Direct replacement is verified in [US3 evidence](../../specs/013-level-centric-management/evidence/us3-open-level.md).
Dynamic admission/selective-close source and its final verification status are
recorded in [US4 evidence](../../specs/013-level-centric-management/evidence/us4-stream-level.md).
This supersedes the earlier Phase 3-4 delivery limits above; production migration,
P2 preparation/presentation acceptance and final resource workloads remain later.

L4 reuses its sixteen-record membership table and one 64-record session history.
Included AssetIds receive nonwrapping admission rank/generation; native LevelIds
remain separate stored mappings for L6 membership and L3 scope/extraction routing.
Terminal association reclamation waits for native/member/CPU/preparation and staged
intent drain, preserves terminal token outcomes and never retries content itself.
L6 prepares only the requested population/technical demands for streams. World
replacement keeps the session game, closes in reverse admission order with persistent
last and all Stop before Release, and distinguishes safe preflight preservation
from worldless post-close recovery and retained unsafe cleanup. Same-main candidate
opens reserve independent commit/rollback tokens. No new owner, pool, Core/Forge
role, public manager dependency or layer edge is introduced. Native World/Level handles
remain in L4/L6; L3 packets receive only existing technical scope/resource values.
## Feature013 Phase 7 source migration (2026-11-06)

Both project consumers now select Level-root data and use the checked manager for
Level-centric operations, with explicit old World-root compatibility confined to
legacy fixture paths. Session-owned score/cycle data survives fresh main opens;
population references are rebound after each publication. Original authored
World/Common/leaf files and identities are preserved. Host-only migration plans,
real-codec receipts and per-file journals gate source publication and recovery.
This adds no Runtime parser, Core/Forge capability, new pool or dependency edge.
Windows production workloads now observe 120 stream cycles, 12 Worlds and 81
historical visual tuples per project with real packet/fence/upload and exact trim
witnesses. [Migration](../../specs/013-level-centric-management/evidence/migration.md)
and [resource/package evidence](../../specs/013-level-centric-management/evidence/us6-resources-packaging.md)
record current platform status; full P2/final acceptance remains separate.

## Current Feature013 source and final verification (2026-11-06)

The earlier phase checkpoints are historical. Phases 1-8 now verify direct roots,
the unified checked manager, dynamic membership, guarded migration and retained
preload/presentation in both real consumers. Preload is minimum Loaded data only;
activation consumes retained configuration, discard acknowledges ownership drain
and hide/show changes extraction without rewriting flags or stopping Update.

The final verification harness uses existing opt-in diagnostics. FoundationHost
can retain actual pending preparation over a real render-target reload, process a
native reset and request normal checked shutdown. Windows has an explicit debug
control file; Android uses the existing selected-device debug property channel.
These remain private host lifecycle controls, not Runtime/source-content IO APIs.
The application arena owns an expired manager/token pair solely for negative
reset qualification; it confers no authority and its bytes stay in the existing
metadata reservation. Every ordinary gameplay callback still reacquires access.
Per-project probe-only members demonstrate updates while hidden. Normal game
populations and the source/metadata/CPU/GPU limits are unchanged.

Final source/profile-bound native, real production, lifecycle, measurements and
quickstart gates passed in Phase 9; [closure](../../specs/013-level-centric-management/closure.md)
and [traceability](../../specs/013-level-centric-management/evidence/traceability.md)
bind the current observations. Earlier phase receipts remain historical.
No accepted ADR history or deferred World:Object stage is changed.
