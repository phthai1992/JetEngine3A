# Framework

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-07.

GameFramework and SceneFramework implement reusable managed lifecycle, checked Level access, schemas/codecs and retained preparation. CharacterFramework and ScriptingFramework are planned. Concrete gameplay and content stay in Projects.

Read the [documentation index](../Docs/README.md) for contracts, build and validation commands.

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.
