# Contract: Engine Session Lifecycle

**Feature**: `004-core-lifecycle-architecture`
**Supersedes**: the session portions of `specs/001-engine-entry-lifecycle/contracts/engine-runtime-lifecycle.md`

## Purpose

Define the engine session that a host drives: its two independent state axes, its
ordered frame, its time, and who owns the decision to shut down. This contract
contains no foundation application, window, input, renderer, command, or reload
type.

## Participants and Ownership

| Participant | Owns | Must not own |
|---|---|---|
| Host (production or test-only) | The process run, the graphics device, the decision to start and to finalize a session, and the choice of whether to keep pumping updates | Game rules, world storage, frame ordering, lifecycle state |
| Engine session | Session and surface state, the world slot, frame phases, time, diagnostics, and calls into public graphics contracts | The native entry point, the host loop, game rules, the decision to terminate itself |
| Play session | Game behavior and state that outlives a world | Lifecycle sequencing, world creation or destruction, process exit |
| Graphics contracts | Engine-owned GPU contracts and their private translation | World traversal, game policy |

## State Axes

Session readiness and presentation-surface readiness are **independent**. No
operation may infer one from the other.

- `CanTick()` depends only on the session axis.
- `CanRender()` requires both axes.

A host may legitimately drive updates while no surface exists. Whether it chooses to
is the host's decision, not the engine's.

## Required Operations

| Operation | Preconditions | Guarantees | Failure behavior |
|---|---|---|---|
| `Initialize` | Session constructed; launch descriptor usable | Engine services, play session, and the startup world are ready; the session is running | Releases only the stages that reported success, in reverse order, leaves the session constructed, and **returns without finalizing itself** |
| `RequestOpenWorld` | Session initialized or running | A pending request is recorded and applied in the next transition phase | A second request in the same frame replaces the pending one and is reported |
| `LoadRenderSurface` | Session initialized or running; surface extent drawable | Surface resources match the new surface generation; session, play session, and world are unaffected | Releases resources created during the failed load and reports a named stage |
| `Tick` | Session running; delta finite and non-negative | The world tick and the game update complete before any render work is constructed; `tickIndex` and world time advance | Reports a named failure with severity. The engine does **not** begin shutdown on its own |
| `RenderFrame` | Session running; surface loaded | One frame is submitted or explicitly skipped; `frameIndex` advances only on submission | A skipped frame is a success. A failed acquire reports a named diagnostic and leaves no lease outstanding |
| `UnloadRenderSurface` | Surface loaded or partially loaded | All resources for the current surface generation are invalidated; session, play session, and world survive unless the reason is shutdown | Safe after a partial load |
| `BeginShutdown` | Any state except terminated | World play ends; no new world may open; no new frame may begin | Idempotent and safe after partial startup |
| `FinalizeShutdown` | Any state | Everything is released in reverse order exactly once | Idempotent; returns the first failure encountered while still completing teardown |

## Frame Ordering

```text
BeginFrame -> Input -> WorldTransition -> Tick -> DeferredRelease
           -> Extract -> Render -> Present -> EndFrame
```

1. A world is created or destroyed **only** in `WorldTransition`.
2. A world-owned object is released **only** in `DeferredRelease`, and a release
   requested during `Tick` is honored in the same frame.
3. `Extract` and `Render` must not modify engine, world, or game state. They are
   reserved and empty in this feature.
4. `Present` may skip on an unusable surface without reporting an error, and a
   skipped presentation must not stall `tickIndex`.
5. All phases execute serially on the application main thread.

## Time

The engine produces one frame-time value per frame and lends it to the world tick
and the game update for the duration of that callback. It carries the scaled and
unscaled deltas, accumulated world time, both counters, and the paused flag.

- Accumulated world time resets when a world begins play.
- It does not reset for a surface change or a pause.
- The two counters advance independently.

## Failure Ownership

1. Every failure carries a named stage, a code, a message, and a severity.
2. `Recoverable` leaves the session alive and further operations accepted.
3. `Fatal` releases what succeeded, in reverse order, and returns. The engine never
   finalizes itself from inside an operation.
4. The host is the only caller of final teardown, in every path, including a failed
   startup.
5. Final teardown is idempotent and completes exactly once.

## Threading

Single-threaded. All operations and all callbacks execute serially on the
application main thread. Thread affinity is validated in development builds and
compiled out of release builds, unchanged from the existing behavior.

## Unchanged Behavior

Resize preservation, zero-extent skip, Android surface replacement, and the desktop
device-reset session restart behave exactly as they do today. This feature changes
how the session is structured, not how surfaces behave.
