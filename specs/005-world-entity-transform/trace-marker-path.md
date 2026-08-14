# T022 Decision Record: how game markers reach the lifecycle trace

**Feature**: 005-world-entity-transform | **Date**: 2026-08-08
**Task**: T022 (investigate-then-implement) — recorded here so T023/T024
assert against the real format rather than an assumed one.

## Finding

Records written to the engine's `Core::DiagnosticRecorder` did **not** reach
the automation lifecycle trace file. Two independent channels existed:

| Channel | Owner | Storage | Reaches `Lifecycle/entry-lifecycle.json`? |
|---|---|---|---|
| `Core::DiagnosticRecorder` | `EngineRuntime` (`diagnostics_`) | in-memory `std::vector<RuntimeDiagnostic>`, exposed read-only via `EngineRuntime::Diagnostics()` | **No** |
| `HostLifecycleEvent` list | `JetEngineApp` (`events_`) | in-memory `std::vector<HostLifecycleEvent>` | Yes — `WriteLifecycleReport()` serializes only this |

`WriteLifecycleReport()` iterated `events_` alone, so anything the engine
recorder held died with the runtime. In `Exit()`, `runtime_.reset()` runs
*before* `WriteLifecycleReport()`, so the recorder was already destroyed by
the time the report was written.

## Path taken

**The serialization was extended** (the second branch of T022).

1. `Core::RuntimeDiagnostic` gained a `gameAuthored` flag, set through a new
   defaulted `DiagnosticRecorder::Record(..., bool gameAuthored)` parameter.
   Without it the host cannot distinguish a game marker from an engine
   lifecycle stage without hardcoding a project-specific stage prefix.
2. `EngineRuntime::Impl::RecordGameDiagnostic` records with that flag set,
   stamping session generation, surface generation, world generation, and the
   executing frame phase from engine state — a game cannot claim a phase it
   did not run in.
3. `JetEngineApp::AppendGameDiagnostics()` drains new game-authored events
   from the engine recorder into a host-side list. It is cursor-based
   (idempotent across repeated calls) and is invoked at every point that
   writes the report, plus immediately before `runtime_.reset()` in `Exit()`
   so the final markers survive the runtime's destruction.

## Resulting trace format

The change is **purely additive**: the existing `events` array keeps its exact
shape, so every assertion inherited from feature 004 is untouched. Markers land
in a new sibling array:

```json
{
  "events": [ ... unchanged ... ],
  "gameDiagnostics": [
    {"sequence":123,"stage":"Sandbox.MarkerEntity","phase":"Tick",
     "sessionGeneration":1,"surfaceGeneration":3,"worldGeneration":1,
     "message":"worldId=1;entityWorld=1;entityIndex=0;entityGeneration=1;alive=1;tx=2.500000;..."}
  ],
  "firstTrianglePresentationMs": ...,
  "applicationElapsedMs": ...
}
```

`message` is flat `key=value;` pairs, deliberately not nested JSON: the same
string is emitted to Android logcat, where the device scripts grep it without a
JSON parser. Fields: `worldId`, `entityWorld`, `entityIndex`,
`entityGeneration`, `alive`, `tx/ty/tz`, `rx/ry/rz/rw`, `sx/sy/sz`, and
`w30/w31/w32` (the world matrix translation row).

## What T023/T024 assert against this

- Every `Sandbox.MarkerEntity` message is byte-identical across the whole run —
  identity, liveness, and placement never changed.
- Markers exist for at least two distinct `surfaceGeneration` values, which is
  what makes "identical **across the reload**" a measurement rather than a
  claim: the same entity state is observed on both sides of a surface
  replacement.
- `alive=1` in every marker.
- The `events` array still ends with the World being closed at shutdown.

## Correlation choice

Markers are emitted on a tick cadence (every 30th tick), not on surface
events. The game contract deliberately hides presentation state from the game,
so the game reports only what it owns; the `surfaceGeneration` the engine
stamps on each record supplies the reload correlation instead.
