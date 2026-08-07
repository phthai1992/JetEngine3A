# EngineRuntime

- Status: implemented for the core lifecycle milestone (004-core-lifecycle-architecture)
- Layer: Engine
- Owns: engine session lifecycle, the World slot (`WorldContext`), the nine named frame phases, session/surface state, diagnostics, the `IGameInstance` play-session contract, and (temporarily) the sample's built-in triangle rendering
- Allowed dependencies: `Core`, `Application`, `World`, `GraphicsRHI`
- Forbidden dependencies: Framework implementations and project modules

EngineRuntime hosts `IGameInstance`, the game-facing play-session contract
(renamed from `IGameRuntimeClient` per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)).
Framework builds gameplay semantics on top of the public `World` contract that
EngineRuntime's `WorldContext` sequences; Framework does not implement
`IGameInstance` directly today (only the Sandbox project does).

`IGameInstance` is free of every graphics, frame, command-recording, and
presentation-surface type (US6, 004-core-lifecycle-architecture). The public
game contract cannot accumulate a rendering dependency the architecture
intends to remove.

## TEMPORARY: `Private/BuiltinTriangle.*`

`EngineRuntime/Private/BuiltinTriangle.h/.cpp` owns the sample triangle's GPU
resources (a vertex buffer and a pipeline) and is driven directly from
`LoadRenderSurface`, the `RenderFrame`/Render phase, `UnloadRenderSurface`,
and `FinalizeShutdown`. This is **not** where GPU resources architecturally
belong -- `EngineRuntime` is not a renderer. It exists only because moving the
graphics device out of the public game contract was cheapest to do now, while
exactly one project exists, and no `Renderer` module exists yet to own actual
rendering.

**Removal strategy**: roadmap items 003.21-003.22 relocate this code into the
`Renderer` module once it exists. Do not add scope to `BuiltinTriangle` in the
meantime (no new draw calls, no configurability) -- it must stay exactly what
`Projects/Sandbox/Source/Sandbox/Private/TriangleRenderer.*` already did
before the move, so it stays trivial to delete.
