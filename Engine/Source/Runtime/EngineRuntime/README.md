# EngineRuntime

- Status: implemented through the render scene boundary milestone (006-render-scene-boundary)
- Layer: Engine (L4 -- see [09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md))
- Owns: engine session lifecycle, the World slot (`WorldContext`), the nine named frame phases, session/surface state, diagnostics, the `IGameInstance` play-session contract, and the session's single `RenderScene` snapshot buffer
- Allowed dependencies: `Core`, `Application`, `World`, `GraphicsRHI`, `RenderCore`, `Renderer`
- Forbidden dependencies: Framework implementations and project modules

EngineRuntime hosts `IGameInstance`, the game-facing play-session contract
(renamed from `IGameRuntimeClient` per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)).
Framework builds gameplay semantics on top of the public `World` contract that
EngineRuntime's `WorldContext` sequences; Framework does not implement
`IGameInstance` directly today (only the Sandbox project does).

`IGameInstance` is free of every graphics, frame, command-recording, and
presentation-surface type (US6, 004-core-lifecycle-architecture). Its whole
involvement in rendering is two game rules: marking entities drawable on
`World`, and answering `CurrentViewpoint` -- which entity the world is seen
through, with what field of view (ADR-0009).

Per frame, EngineRuntime settles the World's transforms at the end of
`DeferredRelease`, then in `Extract` asks the game for its viewpoint once,
resolves it into view and projection matrices against the current render
extent, and has `World` append one item per drawable entity into the
engine-owned `RenderScene`. `Renderer::SceneRenderer` consumes that snapshot
in the `Render` phase; its resources are released before the graphics device
shuts down. The built-in-triangle path ADR-0007 recorded as debt is gone --
see [Renderer/README.md](../Renderer/README.md) for the one residue that
remains.
