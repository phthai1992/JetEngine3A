# Foundation

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-07.

The Forge is pinned upstream third-party source. Read-only here; integration belongs to private ForgeBackend graphics and Launcher FoundationHost lifecycle/input/cooked-byte boundaries. No general native IO/public type authorization follows.

Read the [documentation index](../../Docs/README.md) for contracts, build and validation commands.

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.
