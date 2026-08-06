# Contract: Forge Math Public Gateway

## Purpose

Define the complete public math surface JetEngine reuses from the pinned The
Forge revision. This contract provides names and semantic rules only; it does not
own math storage or algorithms.

## Entry contract

- Consumers include the JetEngine Core math gateway.
- The gateway alone may include
  `Common_3/Utilities/Math/MathTypes.h`.
- Consumers do not include a foundation math header directly.
- The gateway is usable without a graphics device, application host, native
  window, renderer, or game project.

## Supported type mappings

| `JetEngine::Math` name | Required underlying type | Initialization contract |
|---|---|---|
| `Vec2` | `::vec2` | Explicit scalar values |
| `Vec3` | `::vec3` | Explicit scalar values |
| `Vec4` | `::vec4` | Explicit scalar values |
| `Quaternion` | `::Quat` | Explicit values or `identity()` |
| `Mat3` | `::mat3` | Explicit values or `identity()` |
| `Mat4` | `::mat4` | Explicit values or `identity()` |
| `MatrixTransform` | `::Transform3` | Explicit values or `identity()` |
| `Transform` | `::AffineTransform` | `identity()` or all three TRS fields |

Every mapping is a same-type alias. A conforming gateway adds no wrapper object,
data member, allocation, implicit conversion, or ownership behavior.

## Supported semantics

- Angles are radians.
- Matrices contain columns and apply to column vectors as `matrix * vector`.
- A local transform matrix is composed as `translation * rotation * scale`.
- A child world transform is composed as `parentWorld * childLocal`.
- Calculated values in bounded validation cases use element-wise absolute epsilon
  `1e-5f`.
- Default construction is never an initialization guarantee.
- Raw memory layout is never a persistent scene, save, or network contract.

## Unsupported surface

The following remain outside this contract even if transitively declared by the
upstream header:

- two-dimensional matrices, integer vectors, unsigned vectors, double-precision
  vectors/matrices, points, SOA math, and helper/random/logging facilities;
- foundation renderer, command, resource, swapchain, application, OS/window, or
  Android-native types;
- additional aliases added by a future foundation revision until a reviewed
  contract update accepts them.

Public consumers must use the `JetEngine::Math` names. Including this gateway
does not authorize a public contract to expose a raw global upstream spelling,
even when that spelling is transitively visible to the compiler.

Unsupported does not mean the C++ compiler can hide every transitive global
declaration. It means JetEngine code may not rely on those declarations as a
supported public contract.

## Compatibility

- Compatibility is tied to the pinned foundation revision.
- A revision update must revalidate alias identity, platform mode, conventions,
  architecture boundaries, and public-contract compilation.
- Replacing the underlying math library is an architecture migration and may
  require a breaking JetEngine source/API change.
