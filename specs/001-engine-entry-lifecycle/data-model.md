# Data Model: Engine Entry Lifecycle

## RuntimeSession

Represents one launched game from entry through fully completed shutdown.

| Field | Meaning | Validation / ownership |
|---|---|---|
| `project` | The selected project descriptor and game factory. | Owned by Launcher for the session; fixed to Sandbox in v1. |
| `stage` | Current lifecycle stage. | Changed only on the application main thread by the private host or EngineRuntime. |
| `runtime` | Engine-owned subsystem and game-session coordinator. | Owned by `JetEngineApp`; invalid after shutdown completes. |
| `surface` | Current presentation-surface description. | Valid only between successful surface load and unload. |
| `world` | Sandbox-owned `GameFramework::World`. | Its `WorldId` remains stable for the runtime session and through resize. |
| `failure` | Named failed stage returned by the failing operation. | Returned immediately; Automation may also record it as test evidence. |

### Lifecycle States

```text
Constructed
  → Initialized
  → Running
  → Initialized                    (surface unloaded for resize/minimize)
  → Running
  → ShuttingDown
  → Terminated

Constructed / Initialized / Running
  → ShuttingDown
  → Terminated
```

- `Update` and `Draw` are legal only in `Running`.
- `Draw` is suppressed while no usable surface exists.
- Surface unload/load may occur multiple times within one runtime session without
  adding transient states to the stored runtime state.
- The game world is created during `Initialize` and remains alive during a successful surface reload.
- A resize does not replace `WorldId`, reset play state, or call `BeginPlay`/`EndPlay`.
- A The Forge device reset ends the current session and World. The next successful
  host `Init` creates a new session generation and WorldId.

## ApplicationRun

Represents the long-lived private `JetEngineApp` host instance, from its first
`Init` until the process exits. It may own more than one sequential RuntimeSession.

| Field | Meaning | Validation / ownership |
|---|---|---|
| `sessionGeneration` | Monotonic generation for the current/new RuntimeSession. | Owned by ApplicationRun; increment only when a new session is created after a successful host `Init`. |
| `currentSession` | The active EngineRuntime session, if any. | Owned by ApplicationRun; finalized before replacement. |
| `automationRunState` | Progress for a finite automated host run. | Owned by ApplicationRun; survives a The Forge `Exit -> Init` reset. |

Host-run transitions: ApplicationRun creates RuntimeSession generation N; a device
reset completes BeginShutdown, UnloadRenderSurface(Shutdown), and FinalizeShutdown;
ApplicationRun then creates RuntimeSession generation N+1. An ordinary close ends
the ApplicationRun instead of creating another session.

## RenderSurface

Describes a presentable engine surface without carrying native or foundation pointers.

| Field | Meaning | Validation |
|---|---|---|
| `width`, `height` | Current drawable dimensions. | Both must be greater than zero before rendering is allowed. |
| `colorFormat` | Engine-owned render format identifier. | Set by the graphics device at surface load. |
| `imageCount` | Available presentation images. | Positive for a usable surface. |
| `generation` | Monotonically increasing surface version. | Render resources created for an earlier generation cannot be used after unload. |

## ReloadReason

Explains why surface-dependent state is being removed or rebuilt.

| Value | Runtime effect |
|---|---|
| `InitialLoad` | Create initial surface-dependent resources. |
| `Resize` | Preserve runtime and world; rebuild surface-dependent resources. |
| `RenderTargetChange` | Preserve runtime and world; rebuild target-dependent resources. |
| `Shutdown` | Release surface state as part of full teardown. |

The Forge does not expose device loss as a distinct `IApp::Unload` reload reason on
Windows; it supplies a full unload and `Exit`, then restarts the host. The private
host maps that old-session teardown to `Shutdown`. Device-reset identity is only
available to private test injection/diagnostics and is not a public `ReloadReason`.

## FrameContext

Represents the valid render opportunity for one presentable frame.

| Field | Meaning | Ownership |
|---|---|---|
| `surfaceGeneration` | Surface version for the acquired image. | Created by GraphicsRHI; borrowed by renderer for one frame. |
| `frameNumber` | Monotonic runtime frame number. | Owned by EngineRuntime. |
| `commandList` | Engine-owned command recording interface. | Valid only until frame submission. |
| `renderTarget` | Engine-owned presentation target handle. | Valid only for the active frame and surface generation. |

## InputSnapshot

Immutable raw-input state for a frame, converted by the private host before `EngineRuntime::Tick`.

- Created after host event/input processing.
- Borrowed for the current tick only.
- Contains no host-specific input type or pointer.

## LifecycleEvent

Test-observable record of a stage transition.

| Field | Meaning |
|---|---|
| `sequence` | Strictly increasing sequence number. |
| `stage` | Engine-owned lifecycle stage name. |
| `surfaceGeneration` | Current surface generation when applicable. |
| `outcome` | Success, skipped, or failure. |
| `diagnostic` | Optional human-readable failure detail. |

The recorder is developer-only observation enabled in Debug and Automation. It is
compiled out of Release and never drives lifecycle transitions.

## Minimal `GameFramework::World`

| Field / operation | Rule |
|---|---|
| `WorldId` | Assigned when Sandbox creates the world; immutable for its lifetime. |
| `BeginPlay()` | Records that play began; called once after engine startup. |
| `EndPlay()` | Records that play ended; called once during ordered shutdown. |
| `IsPlaying()` | Read-only test and diagnostic query. |

This milestone deliberately defines no actors, entities, components, transforms,
scenes, or rendering data in `World`.

## Private `AutomationOptions` and `AutomationRunState`

`AutomationOptions` exists only in Launcher private source. It is immutable
command-line configuration, owned by `JetEngineApp` for one host run, and never
passed to Runtime, Framework, or Sandbox. `AutomationRunState` is mutable private
progress and survives a The Forge reset of the current RuntimeSession.

| Field | Rule |
|---|---|
| `enabled` | Enables a finite deterministic run instead of an interactive-only loop. |
| `script` | Fixed frame count and optional resize/minimize/reset actions. |
| `captureRequested` | Requests a generated screenshot/report for the scripted run. |
| `capturePredicate` | Fixed private validation rule: 1280x720 capture, rectangle from 12.5% to 87.5% of both image dimensions, and at least 1,024 saturated-red triangle pixels (`R >= 180`, `G <= 130`, `B <= 130`). |
| `faultInjection` | One of None, Initialize, LoadSurface, or DeviceReset; DeviceReset is injected after an initial present and follows The Forge reset. |

| Run-state field | Rule |
|---|---|
| `scriptProgress` | Advances once per completed scripted action and never rewinds after host `Init`. |
| `deviceResetInjected` | Starts false; changes to true before the one supported reset request and remains true across `Exit -> Init`. |
| `postResetFrameObserved` | Required before automation may capture final evidence and request ordinary exit. |
