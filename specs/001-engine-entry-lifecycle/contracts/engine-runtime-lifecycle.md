# Contract: Engine Runtime Lifecycle

## Purpose

Define the engine-owned lifecycle that the private application host delegates to. This contract deliberately contains no foundation application, window, input, renderer, command, or reload type.

## Participants and Ownership

| Participant | Owns | Must not own |
|---|---|---|
| `JetEngineApp` / ApplicationRun (private host) | The long-lived host run, private automation state, current EngineRuntime session, and conversion of host input/surface values. | Game rules, World storage, public foundation types. |
| `EngineRuntime` | Subsystem order, game-session lifecycle, lifecycle diagnostics, render-scene extraction, and calls to public graphics contracts. | Native entry point, native window, host-loop implementation, `World` storage or headers. |
| Game module | Game instance/world creation and game behavior through public contracts. | Foundation lifecycle, native graphics resource, process exit. |
| GraphicsRHI / ForgeBackend | Engine-owned GPU contracts and private translation. | World traversal and game policy. |

## Required Operations

| Operation | Preconditions | Guarantees | Failure behavior |
|---|---|---|---|
| `Initialize` | Host window/settings exist; no live runtime session. | Durable engine services and game session are available. | Releases every successfully initialized stage in reverse order before returning failure. |
| `LoadRenderSurface(reason, surface)` | Runtime initialized; surface dimensions usable. | Renderer resources match `surface.generation`; game/world remain alive. | Releases resources created during the failed load and reports a named failure. |
| `Tick(deltaTime, input)` | State is `Running`. | Game update completes before render work is constructed. | A fatal runtime error requests ordered shutdown; it does not render a partial frame. |
| `RenderFrame` | State is `Running`; a usable surface can be acquired. | One completed frame is submitted/presented or explicitly skipped. | The Forge handles presentation/device loss internally. JetEngine subsequently receives full `Unload`/`Exit` callbacks and releases the old session; test injection may record the reset privately. |
| `UnloadRenderSurface(reason)` | Surface state may be loaded or partially loaded. | All resources for the current surface generation are invalidated; durable runtime and World remain for Resize/RenderTargetChange only. | Safe to call after a partial load; full teardown uses `BeginShutdown` before this operation and `FinalizeShutdown` afterward. |
| `BeginShutdown` | May be called after any prior stage. | Stops game callbacks and ends World/game state; no new frame may begin. It does not release surface/device resources. | Idempotent and safe after partial startup. |
| `FinalizeShutdown` | `BeginShutdown` has completed, or no session started. | Releases surface-independent rendering and durable engine services after game state has ended. | Idempotent; returns control to the host after recording available diagnostics. |

## Normal Host Mapping

| Private host callback | Engine action |
|---|---|
| `Init` | `Initialize` |
| `Load` | Convert host reload request to `ReloadReason`; create/load the render surface; call `LoadRenderSurface` |
| `Update` | Convert input to `InputSnapshot`; call `Tick` |
| `Draw` | Acquire an engine frame, call `RenderFrame`, submit/present or skip safely; allow The Forge to initiate its supported full reset after device loss |
| `Unload` | For resize, stop surface use and call `UnloadRenderSurface(Resize)`. For a full unload, call `BeginShutdown` first, then release the render surface with `UnloadRenderSurface(Shutdown)`. |
| `Exit` | Call `FinalizeShutdown` even after partial initialization; release host-owned graphics state last. |

## Ordering Rules

1. Initialization and surface loading succeed before the first game update or render.
2. Each normal frame processes input, game update, render extraction, renderer work, submission, and presentation in that order.
3. A resize unloads then loads surface state; it does not reconstruct the active game module or world.
4. A minimized/zero-sized surface skips presentation until it becomes usable.
5. Full shutdown order is `BeginShutdown` (game EndPlay/World end), then
   `UnloadRenderSurface(Shutdown)`, then `FinalizeShutdown` and host release.
6. All callbacks run on the main application thread in v1. No callback may retain a frame command list or surface handle beyond its documented validity.
7. A The Forge device reset is not a resize: its `Unload(RELOAD_TYPE_ALL)` and
   `Exit` end the current game session/World; the following host `Init`/`Load`
   creates a new session/World.
