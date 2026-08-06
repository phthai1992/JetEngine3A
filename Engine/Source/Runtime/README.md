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

All runtime modules consume public math through the exact Core gateway
`Engine/Source/Runtime/Core/Public/Math.h`. Only that file may include
`Common_3/Utilities/Math/MathTypes.h`, and its supported surface is limited to
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and
`Transform` under `JetEngine::Math`. No runtime consumer may directly include a
foundation math header or expose raw/non-allowlisted upstream spellings. Forge
graphics, renderer, resource, command, swapchain, window, Android-native,
application-host, lifecycle, and all other non-math types remain forbidden from
general public contracts.

See [Module Map](../../../Docs/Architecture/02-module-map.md) for ownership and [Dependency Rules](../../../Docs/Architecture/03-dependency-rules.md) for allowed references.
