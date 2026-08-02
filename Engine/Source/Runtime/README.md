# Engine Runtime Modules

Status: planned; no source implementation.

Runtime is divided by responsibility rather than by platform or feature screen. Current planned boundaries are:

- `Core`
- `Platform`
- `Application`
- `Asset`
- `GraphicsRHI`
- `ForgeBackend`
- `RenderCore`
- `Renderer`
- `PhysicsCore`
- `AudioCore`
- `EngineRuntime`

See [Module Map](../../../Docs/Architecture/02-module-map.md) for ownership and [Dependency Rules](../../../Docs/Architecture/03-dependency-rules.md) for allowed references.
