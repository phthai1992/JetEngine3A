# Engine Runtime Modules

Status: foundational runtime implemented; approved remediation target not yet implemented.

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

## Accepted target and implementation status

Core, Application values, ObjectRuntime, World, EngineRuntime, GraphicsRHI, ForgeBackend, RenderCore and Renderer have source today. Asset/cooker implementation and the accepted remediation API migrations are still pending; Platform/PhysicsCore/AudioCore and Framework boundaries are not thereby implemented.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.
