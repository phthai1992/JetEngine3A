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

## The committed input sample

During `FramePhase::Input`, and before any game update of that frame, the
session **copies** the `Application::InputSnapshot` handed to `Tick` into a
member it owns, and `GameUpdateContext.input` points at that member rather than
at the caller's argument. That copy is the commitment: after it, nothing the
host does to its own value is observable by any reader in the frame, and every
reader in the frame observes identical values in every field.

`EngineRuntime::CurrentInput()` returns a const reference to the committed
sample. Games reach it through the free `SessionInput(EngineRuntime&)` in
`IGameInstance.h`, which exists for the same reason `SessionObjects` and
`SessionClasses` do: a game module cannot include `EngineRuntime.h` without
acquiring a graphics include path the boundary scanner denies it.

**Ownership and lifetime.** The committed sample is owned by the session for the
session's whole life and **borrowed** by every reader. A borrowed reference is
valid for the frame that committed it and must never be retained past that
frame; the value is copyable, so a reader that needs it longer copies it.
Reading, like everything else on this path, is frame-thread only.

Before the session's first commitment the sample is the default snapshot --
nothing held, no edges, zero deltas, sequence zero -- and never uninitialized
memory. It is committed and readable during any frame, including one in which no
World is playing, and interpreting it requires nothing from a World.

The session interprets none of it. `sampleSequence` is carried through
unchanged, so a frame running on a sample the producer did not refresh presents
it as exactly the sample it is and never as a newer one.
