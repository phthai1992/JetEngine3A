# Research: Forge Math Foundation

## Decision 1: Amend governance before exposing math

**Decision**: Draft ADR-0006 from the repository ADR template with dependency
direction/lifetime, alternatives, consequences, verification, and migration;
prepare the complete proposed Constitution 3.0.0 diff while it remains
non-authoritative; obtain approval from every affected module or product-area
owner for both actual proposed documents; only then accept ADR-0006, make the
constitution amendment authoritative, and synchronize authoritative architecture
documents before the public math gateway implementation is allowed to merge.
ADR-0006 partially supersedes only
the absolute public-Forge-type prohibitions in ADR-0002, ADR-0004, and ADR-0005;
their graphics, host, Android, lifecycle, and ownership decisions remain active.

**Rationale**: Constitution Principle II currently guarantees that only two
private paths may include Forge headers and that no Forge type may enter a public
contract. Allowing public math aliases incompatibly narrows that guarantee, so
the constitution's semantic-versioning rule requires a major revision. Principle
IV and Governance require the ADR and constitution amendment before dependent
implementation.

**Alternatives considered**:

- Treat the change as a 2.1.0 minor expansion: rejected because it redefines an
  explicit existing guarantee rather than merely adding compatible guidance.
- Change dependency rules without changing the constitution: rejected because
  lower-authority documents cannot override the constitution.
- Rewrite accepted ADR history: rejected; only lineage metadata may change and
  ADR-0006 records the new decision.

## Decision 2: Expose one Core-owned alias gateway

**Decision**: Add one public gateway at
`Engine/Source/Runtime/Core/Public/Math.h`. Its sole foundation include is
`Common_3/Utilities/Math/MathTypes.h`. It exposes these aliases under
`JetEngine::Math`:

| JetEngine name | Pinned foundation type |
|---|---|
| `Vec2` | `::vec2` |
| `Vec3` | `::vec3` |
| `Vec4` | `::vec4` |
| `Quaternion` | `::Quat` |
| `Mat3` | `::mat3` |
| `Mat4` | `::mat4` |
| `MatrixTransform` | `::Transform3` |
| `Transform` | `::AffineTransform` |

The aliases are type-identical to the foundation types. The gateway adds no
storage, conversion layer, or general math helper API.

**Rationale**: Aliases satisfy the requested reuse and zero-conversion goal while
providing one auditable include and stable JetEngine-facing spellings. The pinned
math implementation is header-only for the selected operations and requires no
FoundationRenderer or FoundationOS link dependency.

`MathTypes.h` transitively exposes more global declarations because its root
header imports ModifiedSonyMath namespaces. The allowlist is therefore a
supported semantic surface enforced by documentation, contracts, and architecture
checks; it cannot be C++ symbol hiding without wrapper types or an upstream
change.

**Alternatives considered**:

- JetEngine-owned wrapper/storage types: rejected because they duplicate
  representation and require routine conversions.
- Direct `MathTypes.h` includes throughout modules: rejected because they make
  coupling unauditable and weaken future migration.
- Extract or fork ModifiedSonyMath: rejected because it creates new ownership,
  licensing, patch, and update work outside this feature.
- Include the submodule through a relative path from `Math.h`: rejected because
  it couples the public header to a brittle repository-depth assumption.

## Decision 3: Treat the Forge include root as an authored build capability

**Decision**: Record the pinned foundation math include root once in each
authored platform manifest and have generated projects attach it only to
JetEngine targets that compile the gateway or a gateway consumer. Do not edit
generated Visual Studio, CMake, Gradle, or Ninja outputs.

**Rationale**: `MathTypes.h` requires the The Forge include root and transitively
includes foundation configuration. Windows project references do not propagate
include directories, while Android CMake public includes do. Manifest-driven
inclusion keeps both generated graphs deterministic and makes each consumer
explicit without copying a physical relative include into source.

Windows uses C++17 with MSVC v142 and selects the SSE implementation on x64.
Android uses C++17, API 31 ARM64, NDK r21e, and the existing
`ANDROID_ARM_NEON` definition selects NEON. Both use pinned The Forge commit
`7443530ef7e888771f307de74b7872becfd64450`.

**Alternatives considered**:

- Add the Forge root globally to every project: rejected because it unnecessarily
  broadens source visibility.
- Depend on project-reference include propagation: rejected because the Windows
  generator writes only each target's explicit include list.
- Manually edit generated projects: rejected by the generated-output constitution
  principle.

## Decision 4: Pin one convention profile

**Decision**: Document and validate this convention profile:

- angles are radians;
- matrices store columns and multiply column vectors as `matrix * vector`;
- TRS composition is `translation * rotation * scale`, with the rightmost
  operation applied first;
- hierarchy composition is `parentWorld * childLocal`;
- Windows and Android deterministic convention tests compare scalar elements
  against one shared expected-value table with absolute epsilon `1e-5f`;
- all values are explicitly initialized; identity values use the type's
  `identity()` operation;
- inverse tests use well-conditioned, non-singular transforms.

**Rationale**: These rules follow the selected Matrix4/Quat implementation and
the pinned foundation's glTF node composition. A single explicit profile prevents
later World and Renderer work from inventing incompatible conventions.

Translation validation uses a homogeneous four-component value with `w = 1` or
the matrix translation accessor. Matrix multiplication by a three-component
vector treats it as a direction and intentionally omits translation.

**Alternatives considered**:

- Exact floating-point equality: rejected because SSE and NEON may differ in the
  least-significant bits.
- `1e-4f` tolerance: retained as a revisit option only if physical NEON evidence
  proves `1e-5f` too strict for the bounded cases.
- JetEngine-specific multiplication order: rejected because it would undermine
  direct foundation reuse.

## Decision 5: Make initialization and persistence caveats contractual

**Decision**: Public guidance and tests must not read default-constructed math
values, assume `Vec3` occupies 12 bytes, or treat SIMD in-memory layout as a
persistent representation. Future scene, save, and network formats must encode
named scalar components.

**Rationale**: The pinned vector, quaternion, matrix, and matrix-transform default
constructors intentionally do not initialize storage. SSE and NEON math values
use aligned storage; `Vec3` occupies a four-scalar SIMD lane in the pinned
implementation. Raw layout is revision- and platform-coupled.

**Alternatives considered**:

- Add zero-initializing wrappers: rejected because wrappers violate type identity.
- Static-assert concrete sizes: rejected because it would promote an incidental
  upstream layout to a JetEngine persistence guarantee.

## Decision 6: Enforce an exact-file boundary exception

**Decision**: Extend `verify-foundation-boundary.ps1` to detect every direct
`TheForge`, `Common_3/**`, and bare `MathTypes.h` include. Permit the exact
`MathTypes.h` include only in the exact `Core/Public/Math.h` file. Retain the two
existing private directory exceptions for ForgeBackend and FoundationHost.

Add a valid gateway fixture and negative fixtures for a direct math include and
a public consumer that includes the gateway but exposes a raw or non-allowlisted
upstream math spelling. Add a repeatable governance audit for the Constitution,
ADR, dependency rules, module map, and affected module documentation. Existing
graphics, native-symbol, Android-native, and exactly-one-entry checks remain
unchanged.

**Rationale**: The current regex does not detect `Common_3/Utilities/Math`, so a
direct math include could evade the gate. Exact file-plus-header matching keeps
the gateway from becoming a general Forge escape hatch.

**Alternatives considered**:

- Rely on review: rejected because this boundary is mechanically testable.
- Permit a complete Core directory: rejected because another Core public header
  could silently expand the exception.

## Decision 7: Reuse Windows tests and add a standalone Android validator

**Decision**: Share two Core test sources across platforms:

- `ForgeMathConventionTests.cpp` covers the six behavior groups;
- `MathPublicContractCompile.cpp` covers all eight aliases, type identity,
  explicit initialization, and header-only consumption.

Windows adds them to the existing `JetEngineTests` and public-contract compile
targets. Android generates `JetEngineCoreMathTests` as a native executable, builds
it alongside `ForgeGame`, copies it to an ignored stable binary path, and runs it
on an API-31-or-newer ARM64 device by pushing the executable and
`libc++_shared.so` to a temporary device directory.

**Rationale**: Existing Windows tests already provide a portable registry and
failing exit code, so a new Windows executable is unnecessary. Android compile
coverage proves NEON selection but does not prove behavior; a standalone device
executable supplies behavioral evidence without coupling test code to
`JetEngineApp`, graphics startup, or production modules.

**Alternatives considered**:

- Android compile-only validation: rejected because it cannot satisfy the
  cross-platform behavior criterion.
- Invoke tests from `JetEngineApp`: rejected because it couples Core math
  verification to application and graphics lifecycle.
- Create a second test APK: rejected as larger than a pushed native executable.

## Decision 8: Revalidate on every foundation revision change

**Decision**: A pinned foundation commit change must rerun public-contract type
identity, convention, boundary, generated-output, Windows regression, Android
compile, and Android device math validation before acceptance.

**Rationale**: The feature deliberately accepts source and layout coupling to a
pinned upstream revision. Revalidation is the migration cost that keeps the
small gateway safe.

**Alternatives considered**:

- Promise a stable ABI across arbitrary foundation updates: rejected because the
  upstream types and compile-time selection are not owned by JetEngine.
