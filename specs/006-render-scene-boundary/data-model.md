# Data Model: Render Scene Boundary

**Feature**: 006-render-scene-boundary
**Date**: 2026-08-15

Every type here is a value. The governing rule from
[ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md): the
snapshot contains no pointer, no `EntityId`, and nothing that needs `World` to
interpret. That is what makes a render thread a private change later.

**Initialization warning inherited from ADR-0006**: ModifiedSonyMath types are
SIMD-aligned and their default constructors deliberately leave garbage. Every
`Math::Mat4` and `Math::Transform` here — storage, locals, and test fixtures
alike — is explicitly initialized.

## RenderCore

### `RenderView`

The frame's viewpoint, as matrices only.

| Field | Type | Initial | Notes |
|---|---|---|---|
| `view` | `Math::Mat4` | `identity()` | World → view. The affine inverse of the viewpoint's world placement. |
| `projection` | `Math::Mat4` | `identity()` | View → clip. Left-handed, no reverse-Z (no depth buffer exists). |

No field records *which* entity supplied it, and no engine module stores a
`RenderView` beyond the frame. Field of view, near plane, and far plane are game
inputs to the builder, not stored state.

### `RenderItem`

One thing to draw.

| Field | Type | Initial | Notes |
|---|---|---|---|
| `objectId` | `std::uint64_t` | `0` | Opaque. Index in the low 32 bits, generation in the high 32. Never resolved back to an `EntityId`. |
| `world` | `Math::Mat4` | `identity()` | A copy of the entity's cached world placement. |

Size is 80 bytes (64-byte matrix, 8-byte identifier, padded to the matrix's
16-byte alignment). Array-of-structures is deliberate: the draw loop uses both
fields together. Bounds and sort keys arrive with culling, and that is when a
structure-of-arrays layout becomes worth its contract change.

### `RenderScene`

| Field | Type | Notes |
|---|---|---|
| `view` | `RenderView` | The whole frame's viewpoint. |
| `items` | `std::vector<RenderItem>` | Ordered as the game described them. Order must be stable, nothing more. |

**Ownership**: one instance, owned by `EngineRuntime` for the session.
**Validity**: from the start of `Extract` until the end of `Render` in the same
frame. Reading it outside that window is a contract violation.
**Reuse**: `items` is cleared, never freed, and its capacity is reserved to the
item cap at session initialize, so no frame allocates.

### `RenderSceneBuilder`

The only way to write a `RenderScene`. Constructed on the stack for one `Extract`
phase, holding a reference to the engine's scene.

| Operation | Behaviour |
|---|---|
| `Begin()` | Clears items, keeps capacity, resets the view to identity. |
| `SetView(const RenderView&)` | Last call wins. A frame with no call draws nothing. |
| `AddItem(objectId, world) -> bool` | Appends. Returns `false` once `kMaxItems` is reached; the excess is dropped and counted, never truncated silently. Never throws, never fails a frame. |
| `ItemCount() const` | How many items were accepted this frame. |
| `DroppedCount() const` | How many items the cap rejected this frame, for diagnostics. |

`kMaxItems = 128`. The constant lives here rather than in `Renderer` because the
builder is what enforces it; the reason it is 128 is a GPU constraint recorded in
[research.md](research.md) R2.

### View construction

| Function | Behaviour |
|---|---|
| `MakeViewFromWorld(const Math::Mat4& viewpointWorld) -> Math::Mat4` | Affine inverse. Correct under non-uniform scale, which a plain transpose-based inverse is not. |
| `MakePerspective(verticalFovRadians, aspectRatio, nearPlane, farPlane) -> Math::Mat4` | Left-handed perspective. Converts to the foundation's horizontal-FOV, inverse-aspect parameters internally (see research R1). Rejects a non-finite or non-positive field of view, a non-finite or non-positive aspect ratio (a zero-height extent divides to infinity, a zero-size extent to NaN), and a near plane at or beyond the far plane by returning identity — a visible failure, not an undefined image. |

## EngineRuntime

### `ViewpointDesc`

Reported by the game once per frame. The whole of a game's involvement in
rendering.

| Field | Type | Initial | Notes |
|---|---|---|---|
| `entity` | `World::EntityId` | invalid | Invalid means nothing is drawn this frame — a defined outcome. |
| `verticalFovRadians` | `float` | `1.0` | ≈57°. Converted to the foundation's horizontal form inside `MakePerspective`. |
| `nearPlane` | `float` | `0.1` | |
| `farPlane` | `float` | `1000.0` | |

No matrix, no render extent, no builder, and no graphics type. `EngineRuntime`
resolves this into a `RenderView` using the current extent for the aspect ratio.

## World

### Drawable record

The second built-in record, alongside the transform record, stored in the same
entity slot.

| Field | Type | Initial | Notes |
|---|---|---|---|
| `drawable` | `bool` | `false` | Set from above the simulation. An entity is invisible until a game says otherwise. |

Set and read through `SetDrawable` / `IsDrawable`, which reject invalid,
destroyed, and foreign identities on the same terms as every other operation.

This is a special case, not a component system. ADR-0008 permits at most this:
a general mechanism still needs two consumers beyond the built-ins.

### Item identifier

Produced inside `World` from the entity's index and generation — index in the
low 32 bits, generation in the high 32. The world tag is dropped: a snapshot
never spans two Worlds, so it adds no discrimination within a frame. One-way by
contract: no inverse exists, and none may be added, because resolving an item
back to an entity is what the value-snapshot rule forbids.

## Renderer

### `SceneConstants` *(private)*

The CPU mirror of the shader's constant block. Private to `Renderer`; it is not
a contract and no other module may see it.

| Field | Type | Notes |
|---|---|---|
| `viewProjection` | `Math::Mat4` | Composed once per frame, not per item. |
| `world` | `Math::Mat4[128]` | One row per item, in snapshot order. |

8,256 bytes, inside Vulkan's guaranteed 16 KiB uniform-buffer range. One such
buffer exists per frame-in-flight; the shader selects its row by instance index.

## State and lifetime summary

```text
Tick             game writes local placements and drawable marks into World
DeferredRelease  release flush, then World::UpdateTransforms()   <- world settles here
Extract          builder.Begin()
                 -> game reports ViewpointDesc  (L7/L6: a game rule)
                 -> EngineRuntime resolves it into RenderView  (L4 + L3 maths)
                 -> World::ExtractRenderScene appends items    (L5 pushes down to L3)
                 -> RenderScene valid from here
Render           SceneRenderer reads the snapshot, writes constants, one instanced draw
Present          submit; snapshot invalid from here
```

Nothing in the snapshot outlives the frame. Nothing in `World` is written after
`DeferredRelease` ends.
