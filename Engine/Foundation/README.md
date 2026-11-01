# Engine Foundation

`TheForge` is pinned at upstream commit
`7443530ef7e888771f307de74b7872becfd64450`, with no JetEngine source patches.
Restore it with `git submodule update --init --recursive`. Native input uses
JetEngine-owned private SDK adapters under accepted ADR0019; no local branch,
source bundle or custom foundation input API is required.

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

## Accepted target and implementation status

The original upstream IInput remains polling-only and is not used for ordered
input acquisition. Windows subclassing and public Android native-app-glue
callback composition preserve upstream host/loop ownership. Earlier fork
experiments remain historical evidence, not validation of this producer.
The accepted FoundationHost role also includes the private read-only cooked-byte
adapter through public IFileSystem. It owns no asset policy or GPU resources.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.
