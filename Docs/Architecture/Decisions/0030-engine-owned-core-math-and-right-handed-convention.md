# 0030: Adopt engine-owned pure C++ Core math and Right-Handed coordinate convention

- Status: Accepted
- Accepted: 2026-11-20 by the repository owner / task requester for all listed affected scopes
- Date: 2026-11-20
- Decision owners: Repository owner; Core, World, RenderCore, Renderer, EngineRuntime, GameFramework, SceneFramework, WorldLevelTool, Sandbox, ContentValidation, Windows/Android build, validation and architecture owners
- Scope: Engine-owned pure C++ `JetEngine::Math` in `Engine/Source/Runtime/Core/Public/Math.h`, removal of `FoundationMath` / `Common_3/Utilities/Math/MathTypes.h` and legacy math spellings, and migration of view/projection and project scenes from Left-Handed Reverse-Z to Right-Handed (`+X` right, `+Y` up, `-Z` forward) with OpenGL NDC `z in [-1, 1]`
- Supersedes: ADR-0006 (full), ADR-0010 (partial) — see exact scopes below
- Superseded by: none
- Acceptance prerequisite: Satisfied on 2026-11-20 by the accepted [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md), authoritative in [Constitution 5.0.0](../../../.specify/memory/constitution.md). Implementation and Windows/Android Vulkan device evidence remain separate gates.

## Approval gate

The repository owner / task requester recorded explicit full-scope acceptance of this ADR alongside Constitution 5.0.0 and ADRs 0029, 0031, and 0032 on `2026-11-20`:

> Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.

This acceptance authorizes the target contracts below; M2 `Core/Math` and `ViewMatrices` implementation, call-site migration, `FoundationMath` removal, and Windows/Android verification remain separate gates. Current source still implements predecessor `FoundationMath` / Left-Handed Reverse-Z behavior until M2 lands.

| Affected owner scope | Approver | Approval state | Evidence |
| --- | --- | --- | --- |
| `Core` public math contract (`Engine/Source/Runtime/Core/Public/Math.h`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `World`, `RenderCore`, `Renderer`, `EngineRuntime` | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `GameFramework`, `SceneFramework`, `WorldLevelTool` | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Sandbox` & `ContentValidation` consumers & camera fixtures | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Windows & Android build manifests (removal of `FoundationMath`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Validation & architecture governance | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |

### Exact accepted supersessions

This accepted decision applies the following exact supersessions while preserving all historical accepted ADR bodies untouched:

- [ADR-0006](0006-public-forge-math-gateway.md) **(full)**: withdraws the `FoundationMath` build capability, the `#include "Common_3/Utilities/Math/MathTypes.h"` exception in [Core/Public/Math.h](../../../Engine/Source/Runtime/Core/Public/Math.h), the eight global-namespace aliases (`::vec2`, `::vec3`, `::vec4`, `::Quat`, `::mat3`, `::mat4`, `::Transform3`, `::AffineTransform`), and coupling to The Forge commit `7443530ef7e888771f307de74b7872becfd64450`. Replaces them with an engine-owned, pure C++17/20 STL-only `JetEngine::Math` implementation directly in `Engine/Source/Runtime/Core/Public/Math.h` (and retires `MatrixTransform`). Preserves ADR-0006's mathematical invariants: angles in radians, column-major matrices multiplying column vectors on the right (`matrix * vector`), local TRS composition `translation * rotation * scale`, hierarchy composition `parentWorld * childLocal`, `1e-5f` float comparison tolerance in convention tests, and named-scalar persistence (never raw struct memory dumps).
- [ADR-0010](0010-depth-buffer-reverse-z.md) **(partial)**: supersedes Left-Handed Reverse-Z (`z in [1, 0]`) projection generation in `RenderCore::TryMakePerspective` ([ViewMatrices.h](../../../Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h)) and its `ModifiedSonyMath` `perspectiveLH_ReverseZ` / `ForgeBackend` GreaterEqual depth-clear reference. Replaces them with the **Right-Handed coordinate convention (`+X` right, `+Y` up, `-Z` camera forward)** and **OpenGL clip-space NDC `z in [-1, 1]`** (`-near -> -1`, `-far -> +1`) compatible with `filament::Camera::setCustomProjection`, delegating Vulkan depth-range mapping and depth-precision management internally to `FilamentBackend` / Google Filament. Preserves ADR-0010's structural guarantees: surface-owned depth buffer (no separate caller-owned depth target), depth-resolved opaque overlap independent of submission order, NV1 checked domain validation (`0 < verticalFov < pi`, `aspect > 0`, `0 < near < far`, unchanged output on rejection), and strict private backend ownership of depth format and depth compare/clear configuration (`FilamentBackend/Private/**`).

*(Explicitly preserves [ADR-0018](0018-reject-invalid-runtime-time-and-view-values.md): all NV1 finite/domain/conditioning checks in `TryMakeViewFromWorld` and `TryMakePerspective` remain authoritative.)*

## Context

Under Constitution 3.0.0/4.0.0 and ADR-0006, [Engine/Source/Runtime/Core/Public/Math.h](../../../Engine/Source/Runtime/Core/Public/Math.h) is an alias-only gateway over The Forge's `Common_3/Utilities/Math/MathTypes.h` (`ModifiedSonyMath` / `vectormath`). This creates two structural obstacles as JetEngine migrates to Google Filament ([filament-migration-plan.md](../../Plans/filament-migration-plan.md)):

1. **External math dependency across the entire dependency graph**: `Core`, `World`, `RenderCore`, `Renderer`, `EngineRuntime`, `GameFramework`, `SceneFramework`, `WorldLevelTool`, `Launcher`, `Sandbox`, and `ContentValidation` all require `FoundationMath` include roots pointing into `Engine/Foundation/TheForge`. This blocks deleting The Forge at M6, forces every consumer to tolerate uninitialized SIMD default constructors (documented in [EntityTransform.h](../../../Engine/Source/Runtime/World/Public/EntityTransform.h) and `EntityTransformTests.cpp`), and leaks `vectormath` spellings (`getX()`, `getElem(c, r)`, `rotationZ(...)`, `::Transform3`) across ~383 call-sites.
2. **Coordinate-system and NDC mismatch with Google Filament**: Google Filament uses a **Right-Handed (`+X` right, `+Y` up, `-Z` forward)** world/view frame and expects OpenGL-convention projection matrices (`z in [-1, 1]`, mapping view-space `z = -near` to `-1` and `z = -far` to `+1`) in `filament::Camera::setCustomProjection`, handling Vulkan clip-space Y orientation and Reverse-Z precision internally. JetEngine's current `TryMakePerspective` emits a Left-Handed Reverse-Z matrix (`z = +near -> 1`, `z = +far -> 0`, `col2.w = +1`), and existing `Sandbox` / `ContentValidation` scenes position cameras looking along `+Z`.

Converting handedness or math types on every frame item inside `FilamentBackend` would add ongoing translation overhead and sign-inversion hazard instead of establishing one clean engine convention.

## Decision drivers

- Restore `Core` (L1) to **zero external dependencies** (pure C++17/20 STL-only) and eliminate `FoundationMath` / `UsesFoundationMath` completely in M2.1.
- Guarantee binary layout equivalence between `JetEngine::Math::Mat4` and `filament::math::mat4f` (`sizeof(Mat4) == 64 && alignof(Mat4) == 16`, column-major) so `FilamentBackend/Private/FilamentMathBridge.h` can convert transforms via zero-overhead `std::memcpy` + `static_assert` without exposing Filament headers in `Core`.
- Eliminate uninitialized-memory hazards by giving every `JetEngine::Math` value type deterministic safe default initialization.
- Establish one consistent Right-Handed (`+X` right, `+Y` up, `-Z` forward) convention across `Core`, `World`, `RenderCore`, `FilamentBackend`, `GameFramework`, `SceneFramework`, `Sandbox`, and `ContentValidation`.
- Preserve `Translation * Rotation * Scale` local composition, `parentWorld * childLocal` hierarchy composition, NV1 binary64 view inversion (`rcond > 2^-17`) and domain rejection ([ADR-0018](0018-reject-invalid-runtime-time-and-view-values.md)), and private backend ownership of GPU depth state ([ADR-0010](0010-depth-buffer-reverse-z.md)).

## Considered options

1. **Vendor/extract The Forge's `ModifiedSonyMath` into `Core` and keep Left-Handed Reverse-Z with per-frame Z/winding flips in `FilamentBackend`.**
   Rejected: preserves uninitialized SIMD default constructors and `vectormath` legacy spellings, complicates `FilamentSceneSync` with handedness-conversion bugs across camera matrices/winding/normals, and retains non-standard math APIs.
2. **Include `<math/mat4.h>` (`filament::math`) directly inside `Core/Public/Math.h`.**
   Rejected: leaks Filament Foundation headers into L1 `Core` and every public Engine/Framework/Project header, violating Constitution II and III.
3. **Implement engine-owned pure C++ `JetEngine::Math` directly in `Core/Public/Math.h` and standardize on Right-Handed (`+X` right, `+Y` up, `-Z` forward) with OpenGL NDC `z in [-1, 1]` in `RenderCore::ViewMatrices`.**
   Selected.

## Decision

Choose **Option 3**. All specifications below describe **accepted target contracts** for Milestone M2; source implementation, call-site migration, `FoundationMath` removal, and verification remain separate M2/M6 gates.

### D1 — Pure C++ `JetEngine::Math` in `Core` (M2.1)

`Engine/Source/Runtime/Core/Public/Math.h` removes `#include "Common_3/Utilities/Math/MathTypes.h"` and depends solely on standard C++17/20 STL headers (`<cmath>`, `<cstdint>`, `<cstddef>`, `<algorithm>`, `<type_traits>`). It introduces zero dependencies on other JetEngine modules, OS headers, Filament, or The Forge.

`namespace JetEngine::Math` defines exactly the supported pure C++ math value types with **deterministic safe default initialization**:

| Type | Alignment & layout | Safe default state | Notes |
| --- | --- | --- | --- |
| `Vec2` | `float x = 0.0f, y = 0.0f;` | Zero `(0, 0)` | 2D vector arithmetic, dot, length, normalize |
| `Vec3` | `float x = 0.0f, y = 0.0f, z = 0.0f;` | Zero `(0, 0, 0)` | 3D vector arithmetic, dot, cross (`X x Y = +Z`), length, normalize |
| `Vec4` | `alignas(16)`, `float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;` | Zero `(0, 0, 0, 0)` | 16-byte aligned homogeneous vector (`sizeof == 16`, `alignof == 16`) |
| `Quaternion` | `alignas(16)`, `float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;` | Identity `(0, 0, 0, 1)` | Unit quaternion rotation (`RotationX/Y/Z`, `RotationAxisAngle`, `Rotate(q, v)`, composition `q1 * q2`, conjugate/normalize) |
| `Mat3` | 3 column `Vec3`s (column-major) | `3x3` Identity | Upper-linear matrix / rotation basis (`Mat3::Rotation(q)`, `m * v`, `m1 * m2`) |
| `Mat4` | `alignas(16)`, 4 column `Vec4`s (`float[4][4]`, column-major) | `4x4` Identity | `static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16)` matching `filament::math::mat4f` binary layout (`col * 4 + row`; column 3 stores `(tx, ty, tz, 1)`); `Translation`, `Rotation`, `Scale`, `Inverse`, `m * v`, `m1 * m2` |
| `Transform` | `Vec3 translation{0,0,0}`, `Quaternion rotation{}`, `Vec3 scale{1,1,1}` | Identity (`T=0, R=I, S=1`) | Deterministic identity on default construction; replaces `::AffineTransform` |

Key API and cleanup rules in M2.1:
- **Retire `MatrixTransform` (`::Transform3`)**: removed cleanly; `Mat4` and `Transform` cover all runtime and authoring transforms.
- **Clean engine-owned API**: replace legacy `vectormath` spellings (`getX()`/`getY()`/`getZ()`/`getW()`, `getElem(col, row)`/`setElem(col, row, val)`, `getCol(...)`, `rotationX/Y/Z(...)`, etc.) across ~383 call-sites in `World`, `RenderCore`, `Renderer`, `GameFramework`, `SceneFramework`, `WorldLevelTool`, `Sandbox`, `ContentValidation`, and unit tests atomically in M2.1.
- **Preserve composition order**: [World/Public/EntityTransform.h](../../../Engine/Source/Runtime/World/Public/EntityTransform.h) (`ToWorldMatrix(local) = Mat4::Translation(local.translation) * Mat4::Rotation(local.rotation) * Mat4::Scale(local.scale)`) and [World/Private/PlacementReparent.cpp](../../../Engine/Source/Runtime/World/Private/PlacementReparent.cpp) (`parentWorld * childLocal`, binary64 `KeepWorldLocal` orthonormal basis + quaternion reconstruction) keep identical algebraic order and conditioning semantics.
- **Remove `FoundationMath`**: delete `'FoundationMath'` capabilities and `'UsesFoundationMath'` flags from `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/ResolveJetEngineBuildGraph.ps1`, `Scripts/Build/Windows/JetEngineBuild.psd1`, and `Scripts/Build/Android/JetEngineAndroidBuild.psd1`.

### D2 — Right-Handed coordinate convention and OpenGL NDC `[-1, 1]` projection (M2.2)

- **World & View Coordinate System**: **Right-Handed (`+X` right, `+Y` up, `-Z` camera forward)**:
  - Basis right-hand rule holds everywhere: `cross(+X, +Y) = +Z`, and a camera at identity orientation looks along `-Z` with `+X` to the right and `+Y` upward.
  - Angles remain **radians**; positive rotation about an axis follows the right-hand curl rule (`Quaternion::RotationZ(+pi/2)` rotates `+X` toward `+Y`; `Quaternion::RotationX(+angle)` rotates `+Y` toward `+Z` and `-Z` toward `+Y`).
- **`RenderCore::TryMakeViewFromWorld` ([ViewMatrices.h](../../../Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h))**:
  - Preserves the exact binary64 partial-pivot Gauss-Jordan affine inverse solver and NV1 validation (`rcond > 2^-17`, excluding translation from conditioning, supporting valid non-uniform scale, returning `InvalidArgument` with `output` unchanged on non-affine, singular, or non-finite inputs).
- **`RenderCore::TryMakePerspective` ([ViewMatrices.h](../../../Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h))**:
  - Preserves all NV1 domain checks verbatim: finite inputs, `0 < verticalFovRadians < pi`, `aspectRatio > 0`, `0 < nearPlane < farPlane`, binary64 intermediate arithmetic to prevent spurious intermediate overflow, finite float32 output check, and `InvalidArgument` with unchanged `output` on failure.
  - Replaces Left-Handed Reverse-Z `[1, 0]` with **Right-Handed OpenGL NDC `z in [-1, 1]`** matching `filament::Camera::setCustomProjection`:
    Given $f = 1 / \tan(\text{verticalFovRadians} / 2)$, $a = \text{aspectRatio}$, $n = \text{nearPlane}$, $F = \text{farPlane}$ (computed in `double`):
    - `col[0][0]` = $f / a$
    - `col[1][1]` = $f$
    - `col[2][2]` = $-(F + n) / (F - n)$
    - `col[2][3]` = $-1.0$
    - `col[3][2]` = $-2 \cdot F \cdot n / (F - n)$
    - All remaining entries = $0.0$.
    Accordingly, a view-space point at $z = -n$ produces clip $w = +n$, $z_{\text{clip}} = -n$, and NDC $z = -1$; a point at $z = -F$ produces clip $w = +F$, $z_{\text{clip}} = +F$, and NDC $z = +1$.
- **Backend depth ownership**: `FilamentBackend` passes the camera world matrix (`setModelMatrix`) and RH `[-1, 1]` projection (`setCustomProjection`) privately to `filament::Camera`, delegating Vulkan clip-space adaptation and internal Reverse-Z depth precision / compare / clear policy to Filament. No public depth-convention enum or graphics backend type enters `RenderCore`, `World`, or Projects.

### D3 — Consumer, fixture, and test migration (M2.1 & M2.2)

- **Core tests (`M2.1`)**: remove `Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp`; add `Engine/Source/Runtime/Core/Tests/CoreMathConventionTests.cpp` validating identity, translation, right-handed rotation (`X`, `Y`, `Z` right-hand rule), TRS (`T * R * S`), matrix inverse, parent-child (`parentWorld * childLocal`), deterministic default construction, and `static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16)`. Update `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp` to remove `::vec*`/`::Transform3`/`::AffineTransform` identity `static_assert`s and verify pure `JetEngine::Math` usage.
- **RenderCore tests (`M2.2`)**: update `Engine/Source/Runtime/RenderCore/Tests/ViewMatrixConventionTests.cpp` to verify the hand-computed Right-Handed OpenGL NDC `[-1, 1]` matrix and assert `(0.37f, -0.21f, -nearPlane, 1.0f)` -> `w = nearPlane, ndcZ = -1.0f` and `(-1.9f, 4.5f, -farPlane, 1.0f)` -> `w = farPlane, ndcZ = +1.0f`, while preserving all NV1 `TryMakeViewFromWorld`, `rcond > 2^-17`, overflow-avoidance, and invalid-domain tests.
- **Project camera & scene fixtures (`M2.2`)**: update `Sandbox` (`SandboxGameInstance.cpp`, `SandboxPlayGame.cpp`, `SandboxComponentProbe.cpp`) and `ContentValidation` (`ContentValidationGameInstance.cpp`, `ContentValidationPlayGame.cpp`) and authored Level fixtures from `+Z` forward to **`-Z` forward** (e.g., `SandboxGameInstance::SteerViewpoint` computes `forward = Rotate(orientation, Vec3(0, 0, -1))` with RH pitch sign, and default test scenes place drawables along `-Z` relative to the viewpoint so overlapping depth tests preserve identical visual framing and nearer-object occlusion).

### D4 — Ownership, value lifetime, and persistence invariants

- All `JetEngine::Math` types are self-contained stack/value objects with deterministic default values, zero heap allocation, zero callbacks, zero thread affinity, and zero runtime lifecycle coupling.
- `Mat4` layout (`64` bytes, `16`-byte aligned, column-major) is a checked cross-module binary contract between `Core` and `FilamentBackend/Private/FilamentMathBridge.h` via `static_assert`.
- Persistent scene, model, Level, and save formats MUST continue serializing named scalar fields (`tx`, `ty`, `tz`, `rx`, `ry`, `rz`, `rw`, `sx`, `sy`, `sz`), never raw `Math` struct memory bytes.

## Consequences

### Positive

- Eliminates `FoundationMath` and `Common_3/Utilities/Math/MathTypes.h` entirely, returning `Core` (L1) to pure C++17/20 STL-only independence with zero external headers.
- Eliminates uninitialized SIMD constructor hazards across `World`, Framework, Projects, and tests.
- Unifies `Core`, `World`, `RenderCore`, `FilamentBackend`, `GameFramework`, `SceneFramework`, `Sandbox`, and `ContentValidation` on one Right-Handed (`-Z` forward) coordinate convention compatible directly with Google Filament and zero-overhead `std::memcpy` transform transfer.

### Negative

- Breaking API change for math accessors and removal of `MatrixTransform` requires an atomic ~383 call-site cleanup across Engine, Framework, Projects, and Tests in M2.1.
- Switching `TryMakePerspective` to Right-Handed `[-1, 1]` changes hand-computed projection expectations and requires migrating default scene/camera Z signs in `Sandbox` and `ContentValidation` in M2.2.
- Pure C++ scalar `Mat4`/`Vec4` operations (without hand-written SSE/NEON intrinsics initially) rely on compiler auto-vectorization until profiling motivates optional private SIMD specializations behind the same pure C++ public contract.

## Validation

- **`Core` & `World` headless suites (M2.1)**: `CoreMathConventionTests`, `MathPublicContractCompile`, and `WorldTests` (`EntityTransformTests`, `EntityHierarchyTests`, `EntityReparentTests`) compile and pass identically on MSVC `x64` (Debug/Release/Automation) and Android NDK clang `arm64-v8a` (Debug/Release) within `1e-5f` tolerance, confirming deterministic default values and `sizeof(Mat4) == 64 && alignof(Mat4) == 16`.
- **`RenderCore` view/projection suite (M2.2)**: `ViewMatrixConventionTests` passes on both `x64` and `arm64-v8a`, proving `TryMakePerspective` produces the exact RH OpenGL `[-1, 1]` matrix (`-near -> -1`, `-far -> +1`), `TryMakeViewFromWorld` satisfies `rcond > 2^-17` and non-uniform scale round-trips, and all NV1 invalid inputs return `InvalidArgument` with unchanged output.
- **Governance & boundary gates (M2.1 & M6.3)**: `verify-foundation-boundary.ps1` and `verify-foundation-governance.ps1` (successor to [verify-forge-math-governance.ps1](../../../Tests/Architecture/verify-forge-math-governance.ps1)) verify zero `Common_3/` / `MathTypes.h` / raw `vectormath` symbols, zero `FoundationMath` / `UsesFoundationMath` entries in build manifests, and 0 external dependencies in `Core`.
- **Visual & integration parity (M6)**: `gpu-production-windows.ps1`, `mesh-model-production-windows.ps1`, and Android Vulkan APK validation confirm `Sandbox` and `ContentValidation` depth-overlapping scenes resolve nearer `-Z` objects over farther objects and `WASD` + look steering match Right-Handed orientation.

## Migration or removal strategy

1. **M1 (Accepted `2026-11-20`)**: Recorded acceptance of [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md) and ADR-0030 alongside companion ADRs `0029`, `0031`, and `0032`; synchronized maintained architecture documentation (distinguishing accepted target contracts from current pre-M2 code).
2. **M2.1**: Implement `JetEngine::Math` in `Core/Public/Math.h`, migrate all ~383 call-sites across Engine/Framework/Projects/Tests atomically, replace `ForgeMathConventionTests.cpp` with `CoreMathConventionTests.cpp`, update `MathPublicContractCompile.cpp`, and remove `FoundationMath` / `UsesFoundationMath` from `JetEngineModules.psd1` and build resolvers.
3. **M2.2**: Update `RenderCore/Private/ViewMatrices.cpp`, `ViewMatrices.h`, `ViewMatrixConventionTests.cpp`, and `Sandbox` / `ContentValidation` camera/fixture coordinates to Right-Handed (`-Z` forward, OpenGL NDC `[-1, 1]`). *(During transitional M2–M5 prior to M6 retirement of `ForgeBackend`, headless tests validate RH contracts independently while `FilamentBackend` consumes RH matrices natively in M5–M6.)*
4. **Rollback**: After Phase 1B acceptance, rollback requires reverting any M2–M6 changes and recording a superseding ADR; accepted ADR history is never edited semantically.

## Revisit conditions

- Large-world coordinates requiring double-precision position/matrix types (`Vec3d` / `Mat4d`).
- Measured transform/math hot-path profiling motivating explicit SSE2 / ARM64 NEON intrinsics inside `Core/Public/Math.h` (preserving pure C++ STL-only public signatures and layout guarantees).
- Two independent implemented consumers requiring additional `Core/Public/Math.h` primitives (e.g., `Ray`, `Plane`, `AABB`).
- Infinite-far projections or non-standard camera projection modes extending `TryMakePerspective`'s NV1 domain.

## References

- [Constitution](../../../.specify/memory/constitution.md) and [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md)
- [Filament Migration Plan](../../Plans/filament-migration-plan.md)
- [ADR index](README.md), [ADR-0006](0006-public-forge-math-gateway.md), [ADR-0010](0010-depth-buffer-reverse-z.md), [ADR-0018](0018-reject-invalid-runtime-time-and-view-values.md)
- [Errors and numerics contract](../Contracts/errors-and-numerics.md), [Architecture overview](../01-architecture-overview.md), [Module map](../02-module-map.md), [Dependency rules](../03-dependency-rules.md)
- [Core Math header](../../../Engine/Source/Runtime/Core/Public/Math.h), [ViewMatrices header](../../../Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h), [EntityTransform header](../../../Engine/Source/Runtime/World/Public/EntityTransform.h)
