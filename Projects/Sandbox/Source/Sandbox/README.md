# Sandbox

Implemented first project module. It implements `IGameInstance`
(`SandboxGameInstance`), the play-session contract hosted by `EngineRuntime`,
and owns the Sandbox World's startup/open/close gameplay hooks.

Sandbox has no graphics, frame, command-recording, or presentation-surface
dependency (US6, 004-core-lifecycle-architecture): `IGameInstance` is a
graphics-free contract, so Sandbox contains no GraphicsRHI or The Forge type
or include. Drawing is engine-owned (`Renderer::SceneRenderer`,
006-render-scene-boundary); Sandbox contributes only game rules -- it marks
its two sample entities drawable and reports which entity the world is seen
through (`CurrentViewpoint`). The triangle shaders under `Content/Shaders`
are project content and stay here.
