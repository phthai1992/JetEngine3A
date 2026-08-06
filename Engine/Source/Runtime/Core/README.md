# Core

- Status: planned
- Layer: Engine
- Owns: fundamental types, diagnostics, memory policy, serialization primitives, job contracts, and the exact public math gateway
- Allowed dependencies: standard library; the pinned foundation math header only through `Public/Math.h`; explicitly approved foundational libraries
- Forbidden dependencies: other JetEngine runtime modules, graphics, renderer/resource/command/swapchain APIs, application hosts, windows, Android-native types, assets, Framework, Projects, wrapper math storage, and math conversion layers

Core must remain the lowest JetEngine-owned runtime module.

ADR-0006 authorizes exactly one public foundation exception:
`Engine/Source/Runtime/Core/Public/Math.h` may include only
`Common_3/Utilities/Math/MathTypes.h` and expose exactly
`JetEngine::Math::Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` as same-type aliases. Every consumer includes
that gateway and uses the JetEngine names. No other Core file may directly
include The Forge or `Common_3/**`, and this exception grants no graphics,
platform, host, resource, command, swapchain, window, or Android-native surface.

## Public math gateway

Consumers use the authored runtime include root and include the gateway by its
qualified path so the project header cannot shadow the C runtime `<math.h>`:

```cpp
#include "Core/Public/Math.h"

JetEngine::Math::Vec3 position(0.0f, 0.0f, 0.0f);
JetEngine::Math::Quaternion rotation = JetEngine::Math::Quaternion::identity();
JetEngine::Math::Mat4 world = JetEngine::Math::Mat4::identity();
```

The only supported names are `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`,
`Mat4`, `MatrixTransform`, and `Transform`. Initialize every value explicitly;
do not depend on default-constructor contents. These are direct aliases to The
Forge math types pinned at commit `7443530ef7e888771f307de74b7872becfd64450`,
not JetEngine storage or conversion wrappers. Raw Forge spellings and all Forge
graphics, renderer, resource, command, swapchain, OS/window, Android-native,
application-host, helper, point, SOA, integer, double-precision, and additional
math types remain unsupported in public contracts. A foundation revision or
surface expansion requires a separately reviewed contract and governance change.
