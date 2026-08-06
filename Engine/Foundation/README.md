# Engine Foundation

`TheForge` is pinned as a Git submodule at
`7443530ef7e888771f307de74b7872becfd64450` and treated as upstream source.
JetEngine-owned code must not be added inside the submodule.

ADR-0006 designates the pinned header-only math capability as an approved Core
foundation. The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway may
include `Common_3/Utilities/Math/MathTypes.h` and expose only its eight approved
same-type aliases: `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` under `JetEngine::Math`. The separately accepted private `ForgeBackend` and
`FoundationHost` trees retain their graphics and application-host permissions;
all other direct foundation includes and public graphics, renderer, resource,
command, swapchain, window, Android-native, application-host, and non-math
exposure remain forbidden.

Changing the pinned commit requires revalidating alias identity, conventions on
Windows/SSE and an explicitly authorized Android/NEON device, boundary and
governance checks, generated outputs, platform public-contract builds, Windows
regressions, Android Debug/Release packages, and lifecycle/package evidence
before the revision is accepted.
