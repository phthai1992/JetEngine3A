# Core Engine Roadmap

## Status

- Maturity: proposed implementation roadmap
- Scope: next core-engine vertical slice after Windows/Android lifecycle support
- Foundation policy: reuse The Forge capabilities instead of rebuilding equivalent systems
- Last reviewed: 2026-08-07

This document divides the next core-engine work into small, independently
buildable and testable steps. It is a roadmap, not an accepted architecture
decision. Any step that changes an existing dependency rule must first update or
supersede that rule through an ADR.

## Current baseline

| Area | Current state |
|---|---|
| Windows and Android hosts | Implemented |
| Runtime and presentation-surface lifecycle | Implemented and validation-backed; three lifetime tiers (`EngineRuntime`/`IGameInstance`/`World`), two independent state axes, and nine named frame phases (004-core-lifecycle-architecture) |
| Raw input snapshot | `InputSnapshot` contract type only. The production host constructs an empty snapshot every tick and does not yet translate real platform keyboard/mouse/pointer events into it (`JetEngineApp.cpp::Update`) |
| GraphicsRHI | Basic vertex buffer, pipeline, frame, and draw contracts implemented |
| ForgeBackend | Windows D3D12 and Android Vulkan surface integration implemented |
| `World` | Engine-owned module (moved from Framework per ADR-0007). Stable identity, `WorldPhase`, `BeginPlay`/`Tick`/`EndPlay`, and a deferred-release queue whose only producer is real entity destruction — the synthetic test token was removed by 005-world-entity-transform |
| Public math foundation | ADR-0006 and Constitution 3.0.0 accepted; gateway implementation gated on synchronized governance/boundary validation |
| Entity and transform storage | Implemented per ADR-0008 (005-world-entity-transform): generation-checked `EntityId` with a world tag, deferred destruction at the `DeferredRelease` safe point, one implicit transform record per entity, guarded parenting with cycle rejection, and dirty-subtree world-transform propagation. Verified headless on Windows and executed on Android arm64 (`JetEngineWorldTests`) |
| RenderCore and Renderer | Planned only |
| Asset, physics, and audio | Planned only |

The next vertical slice is:

```text
Forge Math
  -> World / Entity / Transform
  -> immutable RenderScene extraction
  -> engine-owned Renderer
  -> transformed triangle on Windows and Android
```

Asset loading, physics, audio, scripting, and editor work are outside this
slice. The slice ends when two World-owned entities render with different
transforms without project code directly owning RHI work.

## The Forge reuse policy

JetEngine treats The Forge as its native foundation. Reuse is controlled by an
allowlist so gameplay code can use foundational math without gaining access to
native graphics or platform objects.

Publicly approved math aliases through the exact
`Engine/Source/Runtime/Core/Public/Math.h` gateway:

- `JetEngine::Math::Vec2`, `Vec3`, and `Vec4` over `::vec2`, `::vec3`, and `::vec4`;
- `JetEngine::Math::Quaternion` over `::Quat`;
- `JetEngine::Math::Mat3` and `Mat4` over `::mat3` and `::mat4`;
- `JetEngine::Math::MatrixTransform` and `Transform` over `::Transform3` and `::AffineTransform`.

Foundation interfaces intended for later private adapters:

- `IFileSystem`;
- `ILog`;
- `IMemory`;
- `IThread`;
- `ITime`;
- `IResourceLoader`.

The gateway alone may include `Common_3/Utilities/Math/MathTypes.h`; consumers
must use the JetEngine aliases rather than raw or non-allowlisted upstream names.
The Forge graphics, renderer, resource, command, swapchain, OS window, Android
native, application-host, and lifecycle types remain restricted to their
accepted `ForgeBackend/Private` and `Launcher/Private/FoundationHost` roles.

## Sequence 1: adopt The Forge math in Core

### 003.01 Record the Forge Math decision

**Governance status (2026-08-06)**: ADR-0006 is accepted with affected-owner
approval, Constitution 3.0.0 is authoritative, and the exception is limited to
the exact gateway/header/eight aliases above. Architecture synchronization,
governance audit, and boundary fixtures must pass before 003.02 begins.

Create an ADR that establishes:

- ModifiedSonyMath is JetEngine's math foundation;
- `Core/Public/Math.h` is the sole public include gateway;
- angles use radians;
- matrix/vector layout and multiplication follow the pinned The Forge convention;
- TRS composition uses `translation * rotation * scale`;
- native graphics and platform types remain forbidden outside their existing
  private boundaries.

Done when the accepted ADR, Constitution 3.0.0, dependency rules, module map,
affected documentation, governance audit, and boundary validation describe and
enforce the same exception.

### 003.02 Add the public math gateway

Add `Engine/Source/Runtime/Core/Public/Math.h` with aliases rather than wrapper
storage:

```cpp
namespace JetEngine::Math {

using Vec2 = ::vec2;
using Vec3 = ::vec3;
using Vec4 = ::vec4;
using Quaternion = ::Quat;
using Mat3 = ::mat3;
using Mat4 = ::mat4;
using MatrixTransform = ::Transform3;
using Transform = ::AffineTransform;

} // namespace JetEngine::Math
```

Done when a Core public-contract translation unit can include the header and
construct explicitly initialized values.

### 003.03 Add Windows build plumbing

Expose the pinned The Forge include root to `JetEngineCore`, `GameFramework`, and
the relevant Windows test targets.

Done when the generated Windows solution compiles a public math contract test.

### 003.04 Add Android build plumbing

Expose the same include root to the corresponding Android modules without adding
a new graphics or Android-native dependency.

Done when Android project generation and native compilation accept the public
math header.

### 003.05 Pin math conventions with tests

Test:

- identity;
- translation;
- quaternion rotation;
- TRS-to-matrix composition;
- inverse;
- parent-by-child matrix composition.

Floating-point comparisons use an epsilon. Tests must not assume that `vec3` is
12 bytes. ModifiedSonyMath types must always be explicitly initialized because
several default constructors intentionally leave values uninitialized.

Scene, save, and network formats must serialize scalar fields rather than dump
the raw memory of SIMD-aligned math types.

Done when the same conventions pass on Windows/SSE and Android/NEON.

## Sequence 2: add World entities and transforms

> **Authorized by ADR-0008 (accepted 2026-08-08).** The prior supersession
> notice is lifted:
> [ADR-0008](Decisions/0008-handle-based-entity-core.md) selected exactly this
> object model — a generation-checked `EntityId` with an implicit per-entity
> `TransformComponent`, storage private to `World`, destruction deferred to the
> `DeferredRelease` phase — so items 003.06-003.13 are the implementation
> sequence for that decision as written. The synthetic `ReleaseToken` seam in
> `World` must be removed by the same feature that lands entity destruction
> (003.08), per that ADR's follow-up work.

### 003.06 Add `EntityId`

**Status: delivered** by feature 005-world-entity-transform.
Implemented as a 12-byte value of three uint32 fields; the ADR's two-field sketch gained a **world tag** so an identity from another World is a checked rejection rather than an accidental hit.

Add a generation-checked identity containing an index and generation. Provide
only invalid construction, validity inspection, and equality.

Done when invalid and distinct identities are unit tested.

### 003.07 Create entities in `World`

**Status: delivered** by feature 005-world-entity-transform.
Creation is phase-gated: accepted in `Created` and `Playing`, refused with the invalid identity once the World is ending play.

Add:

```cpp
EntityId CreateEntity();
bool IsAlive(EntityId entity) const;
```

Do not add Actor inheritance or a generic component system.

Done when a playing World can create and validate multiple identities.

### 003.08 Destroy entities safely

**Status: delivered** by feature 005-world-entity-transform.
The generation advances only at the release flush, never at creation, so an identity stays valid exactly as long as its entity is observable.

Add:

```cpp
bool DestroyEntity(EntityId entity);
```

Reusing a slot increments its generation so stale handles cannot access the new
entity.

Done when stale-handle behavior is unit tested.

### 003.09 Add `TransformComponent`

**Status: delivered** by feature 005-world-entity-transform.
Shipped as a private record inside the entity slot rather than a named public type; the public contract exchanges copies only.

Each entity initially owns exactly one transform record:

```cpp
struct TransformComponent final {
    Math::Transform local = Math::Transform::identity();
    Math::Mat4 world = Math::Mat4::identity();
    EntityId parent{};
    bool dirty = true;
};
```

Done when a newly created entity has an identity local and world transform.

### 003.10 Add local-transform access

**Status: delivered** by feature 005-world-entity-transform.

Add narrow get/set operations for an entity's local transform. Reject invalid or
destroyed entity identities without mutating storage.

Done when translation, rotation, and scale round-trip through `World` tests.

### 003.11 Add one TRS composition helper

**Status: delivered** by feature 005-world-entity-transform.
Shipped as `World/Public/EntityTransform.h::ToWorldMatrix`; its cases mirror the 003.05 pinned expectations and run on both SSE and NEON.

Add one helper that converts `Math::Transform` to `Math::Mat4` using The Forge's
pinned TRS convention. Do not introduce a general-purpose JetEngine math library.

Done when the helper is covered by the convention tests from 003.05.

### 003.12 Add parent assignment

**Status: delivered** by feature 005-world-entity-transform.
Cycles are rejected by walking the proposed parent's ancestor chain; slots store a parent only, with no child links.

Add parent assignment and clearing. Reject:

- self-parenting;
- invalid or destroyed entities;
- cycles.

This step manages relationships only; world-matrix propagation is separate.

Done when valid reparenting and each rejection case are tested.

### 003.13 Propagate world transforms

**Status: delivered** by feature 005-world-entity-transform.
Implemented as a memoized two-pass effective-dirty resolution followed by parents-first recomputation; clean entities keep their cached matrix untouched.

Add `World::UpdateTransforms()`. Recompute dirty roots and descendants using:

```text
parent.world * child.local = child.world
```

Done when a hierarchy of at least three entities produces expected world
matrices and changing a parent invalidates its descendants.

### 003.14 Preserve entities across surface recreation

**Status: delivered** by feature 005-world-entity-transform.
Proven headless in `JetEngineRuntimeTests` (null graphics device) and on real Windows surfaces by `Tests/Integration/render-surface-reload.ps1`. The Android device leg is authored but not yet run on ARM64 hardware.

Extend lifecycle validation to create an entity and assign a non-identity
transform before a presentation-surface replacement.

Done when `WorldId`, `EntityId`, and the transform remain unchanged through an
Android-style surface recreation, while final runtime shutdown still destroys
the World.

## Sequence 3: establish the RenderScene boundary

### 003.15 Add the `RenderCore` build target

Create an empty `RenderCore` static-library target and wire it into Windows first.
Add Android wiring as a separate change if the generated projects require it.

Done when the empty module builds without depending on Framework or Projects.

### 003.16 Add minimal RenderScene data

Add engine-owned snapshot values:

```cpp
struct RenderItem final {
    std::uint64_t objectId = 0;
    Math::Mat4 world = Math::Mat4::identity();
};

struct RenderCamera final {
    Math::Mat4 view = Math::Mat4::identity();
    Math::Mat4 projection = Math::Mat4::identity();
};

struct RenderScene final {
    RenderCamera camera{};
    std::vector<RenderItem> items{};
};
```

Do not add mesh, material, texture, visibility, or lighting policy yet.

Done when RenderCore tests can construct and compare a deterministic snapshot.

### 003.17 Add `CameraComponent`

> **Blocked: this item contradicts two accepted ADRs and needs a decision
> before implementation.** As written it places an active-camera record and a
> selection rule inside the Engine `World` module. ADR-0007 and ADR-0008 both
> name *camera* as gameplay vocabulary that `World` must not own, and since
> feature 005-world-entity-transform that ban is enforced mechanically by
> `Tests/Architecture/verify-world-vocabulary.ps1` — an implementation of this
> item as specified would fail the architecture gate, not merely a review.
>
> A superseding or clarifying ADR must first decide where the camera record
> belongs. The three candidates are `World` (which requires amending the
> vocabulary rule the two accepted ADRs state), `RenderCore` (which already
> owns render-scene data and would keep `World` free of view semantics), or
> Framework (which owns gameplay semantics and would reach `World` through its
> public contract). This roadmap does not choose between them: the roadmap is
> the subordinate document where implementation sequencing is recorded, and
> Constitution principle IV requires the semantic change to land as an ADR.
> ADR-0008's accepted text is deliberately left untouched.

Add a minimal gameplay-facing camera record containing vertical field of view,
near plane, far plane, and active state. Do not add Pawn, Controller, Camera
Manager, or input behavior.

Done when the owning module is decided by ADR and that module can select at
most one active camera deterministically.

### 003.18 Add the `SceneFramework` build target

Create a narrow module depending on `GameFramework` and `RenderCore`. It owns
World-to-RenderScene extraction so Renderer never traverses gameplay storage.

Done when the module builds without depending on GraphicsRHI or ForgeBackend.

### 003.19 Extract the active camera

Produce view and projection matrices from the active camera entity and current
render extent.

Done with headless extraction tests; no GPU frame is required.

### 003.20 Extract transform items

Temporarily map eligible transformed entities to built-in triangle render items.
Use stable entity-derived object IDs and copy world matrices into the snapshot.

Done when the same World state produces the same RenderScene ordering and data.

## Sequence 4: move rendering into the Engine

### 003.21 Add the `Renderer` build target

Create Renderer with one operation that accepts `RenderScene` and a borrowed
`FrameContext`, then clears the current render target.

Done when command-list tests observe only the expected clear operation.

### 003.22 Move triangle GPU ownership out of Sandbox

Move the triangle vertex buffer, pipeline, surface load/unload, and draw behavior
from the project into Renderer. Keep the built-in triangle as a temporary engine
test primitive.

Done when Sandbox no longer owns `TriangleRenderer` while the existing triangle
still renders.

### 003.23 Add the smallest per-draw constant path

Prefer a single `mat4` root-constant path if the pinned The Forge behavior is
consistent across D3D12 and Vulkan. Otherwise add one per-frame uniform buffer.
Do not implement both mechanisms or a generic descriptor framework.

Done when GraphicsRHI tests verify constants are bound before a draw and
ForgeBackend rejects invalid sizes or ordering.

### 003.24 Apply MVP in the triangle shader

Update the FSL vertex shader to transform positions using one model-view-
projection matrix supplied by Renderer.

Done when Windows and Android shader compilation succeeds.

### 003.25 Render one World entity

Complete the path:

```text
World entity
  -> TransformComponent
  -> SceneFramework extraction
  -> RenderItem.world
  -> Renderer MVP
  -> transformed triangle
```

No transform may be hardcoded in Renderer.

Done when automation renders one non-identity transform.

### 003.26 Render two distinct entities

Create two World entities with different position or rotation values and issue
two draws from the extracted scene.

Done when command tests observe two per-draw transforms and two draw calls, and a
runtime screenshot shows distinct objects.

### 003.27 Transfer render orchestration to EngineRuntime

Split the migration into separate changes:

1. add a game-client render-scene extraction callback;
2. make EngineRuntime request the snapshot;
3. make EngineRuntime invoke Renderer;
4. remove project-owned `OnRenderFrame(FrameContext&)`;
5. remove direct graphics-device access from `GameStartupContext`.

Done when Sandbox no longer includes GraphicsRHI public headers for ordinary
game lifecycle or rendering.

### 003.28 Run the cross-platform vertical-slice gate

Validate:

- Windows renders two transformed entities;
- Android renders the same World state;
- resize preserves the World;
- Android surface recreation preserves entity identities and transforms;
- final shutdown releases Renderer resources before the graphics device;
- project code has no native The Forge, RHI frame, or graphics-device ownership.

Completion of this task ends the core-engine vertical slice.

## Next sequence: minimal Asset foundation

Start this sequence only after 003.28 passes. Keep each item separate:

1. add `AssetId`;
2. add a virtual asset path;
3. add an Asset registry with one static entry;
4. add synchronous byte loading;
5. add a private adapter over The Forge `IResourceLoader`;
6. add an engine-owned `MeshHandle`;
7. load one built-in or cooked mesh;
8. replace the temporary triangle with the mesh asset;
9. add index-buffer support;
10. add one texture type;
11. add one material type.

Async streaming, hot reload, dependency graphs, generalized cooking, PBR,
physics, audio, scripting, and editor tooling remain out of scope until the
minimal Asset path is complete.

## Sequencing rules

- One numbered item is one independently reviewable task.
- Every task must leave Windows buildable.
- Any public contract or foundation change must also pass Android native
  compilation before the sequence is considered complete.
- Add no generic system until at least two implemented consumers require it.
- Prefer a headless unit test before adding a graphics/device validation.
- Do not combine World storage, scene extraction, and GPU backend changes in one
  task.
- Stop and update the relevant ADR when implementation pressure changes a module
  boundary.
