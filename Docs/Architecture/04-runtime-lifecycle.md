# Runtime Lifecycle

## Status

- Maturity: implemented and validation-backed
- Scope: EngineRuntime, Framework, and Projects
- Last reviewed: 2026-08-03

`JetEngineApp` owns the application run and one current `EngineRuntime`; each
runtime owns one game client/World session and borrows the host-owned graphics
device. All callbacks run serially on the application main thread. Debug and
Automation validate that thread affinity; Release trusts the private host contract
and compiles the thread-id tracking out.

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

## Startup

```mermaid
sequenceDiagram
    participant Launcher
    participant EngineRuntime
    participant Systems as Engine Subsystems
    participant Game as Project Game Module
    participant World as Game Framework World

    Launcher->>EngineRuntime: Provide project descriptor
    EngineRuntime->>Systems: Initialize Core, Platform, Asset, Graphics
    EngineRuntime->>Game: Load and start project module
    Game->>World: Create game instance and initial world
    World->>World: Load startup scene
    World->>Game: Begin play
```

Startup failure returns its named stage, stops frame processing, and tears down only
the services whose ownership flags show successful initialization. Automation exposes deterministic
`Initialize` and `LoadRenderSurface` injection seams for this contract.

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
generation, game-client instance, and World identity. The surface generation is
zero before the first committed surface and advances once after each successful
surface load; it does not advance for bind, unload, clear, skipped cleanup, or a
failed load.

The pinned Android foundation callback map is:

| Android/foundation event | Host/runtime action | Ownership effect |
|---|---|---|
| `Init()` | Create graphics without a window and initialize EngineRuntime | Session/game/World created once; surface absent |
| first `APP_CMD_INIT_WINDOW` -> `Load(RELOAD_TYPE_ALL)` | Bind current window and load `InitialLoad` | First surface generation becomes drawable |
| `APP_CMD_TERM_WINDOW` -> `Unload(RELOAD_TYPE_ALL)` | Mark non-drawable, unload `SurfaceRecreated`, then clear binding | Window-dependent resources end; session/game/World survive |
| later `APP_CMD_INIT_WINDOW` -> `Load(RELOAD_TYPE_ALL)` | Bind replacement and load `SurfaceRecreated` | Later surface generation becomes drawable |
| pause/focus loss without window loss | Follow foundation scheduling | No ownership transition |
| `Exit()` | Idempotent final shutdown and reverse-order release | Session/game/World terminate exactly once |

The observable pinned-foundation evidence for `APP_CMD_TERM_WINDOW` is logcat tag
`the-forge-app` with exact message `term window`; it is not a literal callback
token in the log. A bounded device run that never observes that marker and the
correlated `SurfaceRecreated` sequence is inconclusive rather than passing.

No tick, extraction, acquire, submit, or present may occur while the host has no
committed drawable surface. Duplicate unload/clear and final shutdown are safe,
but a missing required load is never converted into a successful no-op.

## Frame phases

The current runtime is single-threaded and explicit:

1. The private host converts foundation input to `InputSnapshot`.
2. EngineRuntime invokes game tick (and records the phase only when diagnostics are enabled).
3. EngineRuntime begins render extraction and acquires a call-scoped frame lease.
4. The game/renderer records commands through `ICommandList`.
5. The graphics backend submits and presents, invalidating the lease.

The renderer must operate on extracted render data, not directly on Actor or component storage. This keeps a future render thread possible without changing the gameplay API.

## Scene transition

1. Request a scene change through the game instance or world context.
2. Mark the current world as leaving play.
3. Stop gameplay systems in a documented order.
4. Release world-owned asset references.
5. Load the target scene and required assets.
6. construct the new world state.
7. begin play after required resources are ready.

Persistent data belongs to the game instance or an explicitly persistent subsystem, not to the old world.

## Shutdown

```text
BeginShutdown -> graphics idle -> Game EndPlay/destroy World
-> UnloadRenderSurface(Shutdown) -> FinalizeShutdown
-> destroy platform application -> process exit
```

On Android, `Exit()` is the final-shutdown authority even when a prior
`SurfaceRecreated` transition already removed the native window. It begins
shutdown when needed, unloads any remaining surface with `Shutdown`, clears a
residual binding only after dependent resources are gone, and releases
EngineRuntime before its graphics dependency. Windows retains ADR-0004's full
unload/device-reset session restart.

## Threading policy

No module may create a long-lived thread without documenting:

- owner and shutdown signal;
- data ownership and synchronization;
- whether callbacks execute on that thread;
- how startup failure and shutdown join are handled;
- which public methods are thread-safe.

Threading is an implementation choice made after correctness and ownership are established, not a default property of a module.
