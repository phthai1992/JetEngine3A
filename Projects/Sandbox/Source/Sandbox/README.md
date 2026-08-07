# Sandbox

Implemented first project module. It implements `IGameInstance`
(`SandboxGameInstance`), the play-session contract hosted by `EngineRuntime`,
and owns the Sandbox World's startup/open/close gameplay hooks.

Sandbox has no graphics, frame, command-recording, or presentation-surface
dependency (US6, 004-core-lifecycle-architecture): `IGameInstance` is a
graphics-free contract, so Sandbox contains no GraphicsRHI or The Forge type
or include. The sample triangle formerly rendered here now lives temporarily
in `EngineRuntime/Private/BuiltinTriangle.*` pending a `Renderer` module; see
that module's README for the removal strategy.
