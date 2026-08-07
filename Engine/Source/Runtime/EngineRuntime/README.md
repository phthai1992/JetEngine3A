# EngineRuntime

- Status: implemented for the core lifecycle milestone (004-core-lifecycle-architecture)
- Layer: Engine
- Owns: engine session lifecycle, the World slot (`WorldContext`), the nine named frame phases, session/surface state, diagnostics, and the `IGameInstance` play-session contract
- Allowed dependencies: `Core`, `Application`, `World`, `GraphicsRHI`
- Forbidden dependencies: Framework implementations and project modules

EngineRuntime hosts `IGameInstance`, the game-facing play-session contract
(renamed from `IGameRuntimeClient` per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)).
Framework builds gameplay semantics on top of the public `World` contract that
EngineRuntime's `WorldContext` sequences; Framework does not implement
`IGameInstance` directly today (only the Sandbox project does).

`IGameInstance` temporarily still carries `OnRenderSurfaceLoaded`,
`OnRenderFrame`, `OnRenderSurfaceUnloading`, and a graphics device in
`GameInstanceContext`. These are removed once a `Renderer` module exists
(roadmap 003.21-003.22); until then the sample content is drawn through this
seam rather than by engine-owned code.
