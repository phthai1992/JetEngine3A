# Contract: Android Foundation Host Lifecycle

## Status and scope

This contract defines how the existing private `JetEngineApp` maps the pinned The Forge Android application callbacks to JetEngine runtime and render-surface ownership. It is an implementation contract between the private Foundation host, EngineRuntime, and ForgeBackend. It does not make The Forge Android types part of a public engine API.

Normative words `MUST`, `MUST NOT`, `SHOULD`, and `MAY` express requirements for this feature.

## Participants

| Participant | Ownership/responsibility |
|---|---|
| Android framework | Owns the process, Activity lifecycle, and native-window availability |
| `ForgeBaseActivity` | Foundation-provided Java bootstrap; loads `ForgeGame` and delegates to `NativeActivity` |
| The Forge Android OS layer | Owns native-app-glue loop and maps Android commands to `IApp` callbacks |
| `JetEngineApp` | Sole engine-owned `IApp`; private composition/lifecycle coordinator |
| ForgeBackend graphics device | Owns foundation renderer/device and render-surface resources; borrows current native window |
| EngineRuntime | Owns engine session, Sandbox game, world, and platform-neutral state transitions |

## Entry contract

1. The Android manifest MUST launch `com.forge.unittest.ForgeBaseActivity`.
2. The Activity MUST load the native library named `ForgeGame` (`libForgeGame.so`).
3. Native-app-glue MUST retain the `ANativeActivity_onCreate` symbol and call the foundation `android_main` path.
4. Exactly one compiled source MUST own `DEFINE_APPLICATION_MAIN(JetEngineApp)`.
5. No Java/JNI code MAY construct or own EngineRuntime, Sandbox game, or world state.
6. Android arguments are empty for this MVP. The host MUST NOT depend on the Windows `argc/argv` bootstrap contract.

## Host state

The host MUST track at least:

- whether `Init()` completed;
- whether a surface has ever loaded;
- whether a surface is currently loaded;
- a monotonically increasing surface generation;
- the owned graphics device and runtime;
- the last named failure, if any.

The flags are diagnostic/ordering state; EngineRuntime remains the authority for engine ownership state.

## Callback contract

### `Init()`

`Init()` represents process/session initialization, not surface initialization.

The host MUST:

1. run on the foundation application thread;
2. create the Forge graphics device without requiring a native window;
3. construct EngineRuntime and initialize the Sandbox game/world exactly once;
4. leave the runtime in `Initialized` state with no loaded presentation surface;
5. log a named initialization stage on failure and clean up partial ownership safely.

The host MUST NOT:

- dereference or persist `pWindow->handle.window` during Android `Init()`;
- attempt swapchain/render-target creation;
- mark shutdown started;
- create a second app/runtime session during a later surface recreation.

### First `Load(RELOAD_TYPE_ALL)`

The foundation calls `Load()` after `APP_CMD_INIT_WINDOW` provides a valid current `ANativeWindow`.

The host MUST:

1. validate that initialization succeeded and no surface is loaded;
2. read the current window value from the foundation window state;
3. bind that non-zero value to the owned ForgeBackend device;
4. call EngineRuntime surface load with `ReloadReason::InitialLoad`;
5. set `HasEverLoadedSurface=true`, `SurfaceLoaded=true`, and advance the generation only after all load steps succeed;
6. emit a named “surface loaded/presentation ready” diagnostic usable from logcat.

If binding or loading fails, the host MUST NOT enter the loaded state. It MUST clear any safe-to-clear binding after partial resource cleanup and return the existing foundation-compatible failure result.

### `Update()` and `Draw()`

The host MUST delegate update/draw only while initialization succeeded and the runtime has an active loaded surface. It MUST NOT synthesize update or draw calls from Java callbacks.

When Android is paused, lacks focus, or has no ready window, The Forge controls callback scheduling. If a defensive call reaches the host while no surface is loaded, the host MUST skip it safely and emit at most a throttled diagnostic; it MUST NOT access released presentation resources.

### Android surface unload: `Unload(RELOAD_TYPE_ALL)`

For the Android target, a full foundation unload paired with `APP_CMD_TERM_WINDOW` represents native-surface destruction while the process may continue. In the pinned foundation, the observable logcat evidence for that callback is the exact tag `the-forge-app` and exact message `term window`; the foundation does not emit the literal text `APP_CMD_TERM_WINDOW`. Device validators MUST map that tag/message pair to the semantic callback event and MUST correlate it with the subsequent JetEngine `SurfaceRecreated` records in the same PID and captured lifecycle slice. They MUST NOT modify the foundation submodule or accept a standalone `SurfaceRecreated` record as proof that the Android callback itself was observed.

The host MUST perform this order:

1. stop considering the current generation drawable;
2. unload EngineRuntime render resources with `ReloadReason::SurfaceRecreated`;
3. confirm that all resources which reference the native window are destroyed;
4. clear the ForgeBackend native-window binding;
5. set `SurfaceLoaded=false`;
6. retain initialized EngineRuntime, Sandbox game, and world ownership.

The host MUST NOT call `BeginShutdown()` for this transition. It MUST NOT destroy/recreate the runtime session or Sandbox world.

Duplicate unload after the surface is already absent MUST be harmless. It MAY return the existing no-op/success result and emit a diagnostic, but MUST NOT trigger shutdown.

### Subsequent `Load(RELOAD_TYPE_ALL)`

After a new `APP_CMD_INIT_WINDOW`, the host MUST:

1. obtain the new current native-window value;
2. bind it to the same live graphics device;
3. load EngineRuntime surface resources with `ReloadReason::SurfaceRecreated`;
4. increment the surface generation on success;
5. resume update/draw only after load completes.

The runtime game/world identity MUST match the identity from before surface unload. GPU/swapchain/render-target resources MAY be newly created and have new identities.

### Resize/render-target reload

Existing resize and render-target semantics remain session-preserving. On Android, if the foundation reload sequence requires window rebinding, the same unload-then-clear and bind-then-load ordering MUST be used. The host MUST distinguish these reasons from final shutdown and MUST preserve the runtime game/world.

### Pause, lost focus, resume, and gained focus

- Pause/lost focus MUST NOT by itself destroy the EngineRuntime session.
- If the window remains valid and loaded, the host simply follows the foundation's inactive scheduling.
- If pause is accompanied by `APP_CMD_TERM_WINDOW`, the surface-unload contract above applies.
- Resume/gained focus MUST NOT initialize a second runtime. Surface resources are loaded only when a valid window callback is available.

### Final `Exit()`

`Exit()` is the Android final process/session cleanup authority.

The host MUST:

1. call the runtime's idempotent `FinalizeShutdown()`; this operation begins shutdown itself if needed;
2. safely unload any still-loaded surface as shutdown according to the runtime's existing finalization behavior;
3. clear any residual backend window binding after dependent resources are released;
4. release graphics device and runtime ownership in dependency-safe order;
5. leave the host in a terminal state where repeated cleanup is harmless.

`Exit()` MUST work whether the Android window is loaded, already destroyed, or initialization/load previously failed.

## Reload-reason mapping

| Foundation input/context | Engine-owned reason | Session effect |
|---|---|---|
| First successful surface load | `InitialLoad` | Create presentation resources for initialized session |
| Resize | `Resize` | Recreate affected presentation resources; preserve session |
| Render-target format/count change | `RenderTargetChange` | Recreate affected presentation resources; preserve session |
| Android `TERM_WINDOW` / later `INIT_WINDOW` pair | `SurfaceRecreated` | Destroy/recreate all window-bound resources; preserve session/world |
| Final host/process shutdown | `Shutdown` | End session and release all ownership |

The Windows mapping of its existing full unload/device-reset/final path MUST remain unchanged by the Android-specific context mapping.

## Threading contract

1. All host-to-runtime and host-to-ForgeBackend lifecycle calls MUST execute on the foundation application thread.
2. The Java UI thread MUST NOT call the runtime or graphics device directly.
3. Surface bind/load/unload/clear MUST execute on the same owning thread.
4. Existing JetEngine thread-validation policy remains enabled for Android Debug and disabled for Android Release.
5. This feature introduces no new worker thread and no cross-thread native-window transfer.

## Ownership and lifetime contract

```text
Android framework owns ANativeWindow
           │ borrows during valid callback window
           ▼
The Forge window state
           │ copied non-owning value
           ▼
JetEngineApp → ForgeBackend binding → swapchain/render targets

JetEngineApp owns GraphicsDevice before EngineRuntime surface use
JetEngineApp owns EngineRuntime and its Sandbox game/world
EngineRuntime session outlives zero or more presentation surfaces
```

- The native window MUST remain valid for the complete bind/load/use/unload interval guaranteed by the foundation.
- ForgeBackend MUST release all objects that refer to it before the host clears the binding and before the Android framework destroys the usable window interval.
- `JetEngineApp` MUST release EngineRuntime before releasing dependencies it still needs during final shutdown.

## Error contract

Every fatal stage MUST provide a non-empty engine-owned stage/code/message suitable for logcat. At minimum:

- graphics device initialization;
- runtime initialization;
- missing/invalid current native window;
- surface binding;
- renderer/swapchain/render-target surface load;
- shader/resource load;
- first presentation;
- surface unload/clear;
- final shutdown.

Errors MUST NOT include an unconditional Win32/D3D12 diagnosis on Android. A failed step MUST leave enough state for idempotent final cleanup and MUST NOT continue to Update/Draw with an invalid surface.

Android Debug lifecycle evidence MUST NOT depend on `JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS` or the desktop file-report sink. Each Debug machine-readable record MUST be one UTF-8 logcat line whose message starts with the exact literal `JetEngineLifecycle ` followed by compact valid JSON. The JSON MUST contain integer `schema` equal to `1`, string `stage`, string `reason` (empty when not applicable), string `outcome`, and unsigned numeric `sessionGeneration`, `surfaceGeneration`, and `worldId`. Strings MUST be JSON-escaped and the record MUST contain no embedded newline.

Android Release MUST compile out this structured lifecycle producer and its `JetEngineLifecycle ` marker string. Release validation therefore relies on package/native inspection and basic platform/foundation fatal reporting, not on the Debug lifecycle parser. The physical surface-recreation acceptance procedure remains a Debug-only workflow.

Schema 1 uses the following closed vocabulary. Producers MUST emit these values with the exact spelling and case shown; validators MUST reject unknown values rather than silently reinterpret them.

| Field | Allowed values | Meaning |
|---|---|---|
| `stage` | `session.init`, `surface.bind`, `surface.load`, `presentation.first`, `surface.unload`, `surface.clear`, `session.shutdown` | The lifecycle operation whose result is recorded |
| `reason` | empty string, `InitialLoad`, `Resize`, `RenderTargetChange`, `SurfaceRecreated`, `Shutdown` | Empty only for `session.init`; otherwise the exact engine-owned reload reason associated with the operation |
| `outcome` | `success`, `failure`, `skipped` | Completed successfully, failed without advancing committed lifecycle state, or was intentionally unnecessary because the corresponding resource was already absent |

Only terminal results are logged; schema 1 has no `begin` outcome. A `failure` record MUST be the last record for that attempted transition until cleanup or a new host callback begins, and MUST retain the last committed generation and world values. A `skipped` result is permitted only for idempotent cleanup of an already-unloaded surface, cleared binding, or already-finalized session; it MUST NOT be used to turn a missing required load or presentation into success.

`sessionGeneration` advances only after a successful `session.init` and remains stable until final shutdown. `worldId` identifies the initialized Sandbox world and remains stable for the same session. `surfaceGeneration` is zero before the first committed surface, advances by exactly one on every `surface.load` with outcome `success`, and never advances at bind, unload, clear, failure, or skipped cleanup. The matching `presentation.first` record MUST carry the generation committed by its preceding successful load.

The canonical successful initial-load sequence is:

```text
session.init        reason=""             outcome=success
surface.bind        reason=InitialLoad    outcome=success
surface.load        reason=InitialLoad    outcome=success
presentation.first  reason=InitialLoad    outcome=success
```

The canonical successful native-surface recreation sequence, after `APP_CMD_TERM_WINDOW` and before the next presented frame, is:

```text
surface.unload      reason=SurfaceRecreated  outcome=success
surface.clear       reason=SurfaceRecreated  outcome=success
surface.bind        reason=SurfaceRecreated  outcome=success
surface.load        reason=SurfaceRecreated  outcome=success
presentation.first  reason=SurfaceRecreated  outcome=success
```

`sessionGeneration` and `worldId` MUST remain unchanged across this sequence. `surfaceGeneration` MUST retain its previous committed value on `surface.unload` and `surface.clear`, advance by exactly one on `surface.load success`, and retain that new value on `presentation.first`. No `presentation.first success` record may occur between unload and the next successful load.

Final shutdown emits `surface.unload` and `surface.clear` with reason `Shutdown` when those resources still exist, followed by exactly one effective `session.shutdown` with reason `Shutdown` and outcome `success`. Already-absent resources may instead produce the narrowly allowed `skipped` cleanup records. Final shutdown MUST NOT emit a later `surface.bind`, `surface.load`, or `presentation.first` in the same session. These sequences distinguish a recreated surface from a recreated runtime/world and make temporary surface loss independently testable from final shutdown.

## Observable acceptance

The contract is satisfied when the Debug lifecycle workflow proves the following and Release package inspection proves the structured producer is absent:

1. initialization occurs once per process;
2. the triangle is visible after initial load;
3. backgrounding that destroys the native surface produces a `SurfaceRecreated` unload without `BeginShutdown`;
4. resume binds a current window and displays the triangle again;
5. Sandbox world identity remains stable across that cycle;
6. final exit performs exactly one effective session shutdown;
7. no crash, use-after-free, stale-window access, or draw-without-surface appears in logcat/tests.
8. the physical-device result observes `APP_CMD_TERM_WINDOW`, a `SurfaceRecreated` unload/load pair, and a later surface generation in the same PID/session/world. If a bounded short Home, longer Home, and foreground-Settings escalation does not produce those markers, the result is `Inconclusive` and does not satisfy acceptance.
