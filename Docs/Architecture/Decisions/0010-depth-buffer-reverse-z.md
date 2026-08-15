# 0010: Give the render surface a device-owned depth buffer and adopt reverse-Z as the engine's one depth convention

- Status: Accepted
- Date: 2026-08-15
- Decision owners: Core Engine (`RenderCore`, `Renderer`), `GraphicsRHI` and
  `ForgeBackend`, architecture/test infrastructure owners
- Scope: the `GraphicsRHI` public contract (`FrameContext`, `ICommandList`,
  `GraphicsPipelineDesc`); the private `ForgeBackend` surface and pipeline
  translation; the behaviour of `RenderCore::MakePerspective`; the `Renderer`
  clear-and-draw path. No new module, no build-manifest target change, and no
  game-facing contract change.
- Layer placement: governed by [09-runtime-layers.md](../09-runtime-layers.md)
  — everything here is L3, beneath the simulation
- Supersedes: none
- Superseded by: none

## Approval gate

> Governance gate satisfied: the repository owner approved this ADR for every
> affected-owner scope with the explicit response `duyệt` on 2026-08-15, after
> the ADR was presented for review. That approval is the recorded review
> evidence that changed this ADR to `Accepted`; implementation may proceed via
> the implementing feature spec.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core Engine (`RenderCore`, `Renderer`) | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt` after this ADR was presented for review |
| `GraphicsRHI` and `ForgeBackend` | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt` after this ADR was presented for review |
| Architecture/test infrastructure | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt` after this ADR was presented for review |

## Context

Feature 006 delivered the render scene boundary with colour only. Overlapping
items resolve in **submission order**: `spec.md` US3 had to exclude depth
ordering from its cross-platform criterion because there was nothing to
measure, and the closure records depth buffering as deliberately left work.
Any scene beyond the two sample triangles draws far objects over near ones
whenever the snapshot happens to order them that way.

Feature 006 also explicitly deferred one half of this decision. Research R1
recorded: *"Reverse-Z is not adopted. The Forge samples prefer it for depth
precision, but JetEngine has no depth buffer"* — the rejection was conditional
on the thing this ADR adds. Deciding the depth convention **at the same moment
the depth buffer appears** is the cheap moment: today the projection has
exactly one producer (`MakePerspective`), one consumer chain, and sample-only
content. After real content exists, switching conventions means revalidating
every projection expectation and every captured reference image.

Implementation facts, established by reading the pinned foundation and the
current modules rather than assumed:

- The pinned The Forge binds depth in the same call that binds colour:
  `BindRenderTargetsDesc` carries a `BindDepthTargetDesc mDepthStencil` with
  its own load action and clear value (`IGraphics.h:2780-2809`). JetEngine's
  `ForgeCommandList` already builds this structure for colour and leaves the
  depth slot empty.
- Depth state is a pipeline property: `PipelineDesc` takes a
  `DepthStateDesc* pDepthState` — `mDepthTest`, `mDepthWrite`, and a
  `CompareMode mDepthFunc` — plus a `TinyImageFormat mDepthStencilFormat`
  (`IGraphics.h:1859-1875, 1986, 1996`).
- ModifiedSonyMath provides
  `Matrix4::perspectiveLH_ReverseZ(fovRadians, aspectInverse, zNear, zFar)`
  with **the same parameter convention** as the `perspectiveLH` that
  `MakePerspective` calls today, so the R1 vertical-to-horizontal FOV and
  inverse-aspect conversion carries over unchanged. The foundation's own
  camera path resolves through it (`ICameraController.h:166`), which makes
  reverse-Z the foundation's native pattern, not an import.
- `ForgeCommandList` already submits the full `[0, 1]` viewport depth range,
  and the R1 finding stands: the foundation normalizes the backend Y-axis
  difference itself. Nothing about depth reopens that spike.
- `FrameContext` is a non-owning lease: the device owns the command list and
  the colour target, and `GraphicsTypes.h` already states that render targets
  are borrowed and must never be destroyed by a renderer. A depth buffer sized
  to the surface fits that ownership model exactly; it does not fit the
  caller-owned create/destroy model used for buffers and pipelines, because
  its lifetime is the surface generation's, not the renderer's.

## Decision drivers

- Overlap must resolve by depth, identically on both targets, regardless of
  snapshot order — the property US3 could not claim.
- The depth convention must live in as few places as possible and in no public
  contract, on the same grounds that removed `ClipSpaceConvention` (ADR-0009,
  research R1).
- The game must not learn anything: drawable marks and a viewpoint remain the
  whole of a game's involvement (ADR-0009).
- The surface lifecycle — resize, loss, recreation — must keep working through
  the existing `LoadRenderSurface`/`UnloadRenderSurface` seam without a new
  resource for callers to shepherd.
- Foundation policy (`07-implementation-sequencing.md`): reuse The Forge's
  existing capabilities; prefer headless tests before device validation.

## Considered options

### A. Who owns the depth buffer

1. The renderer, through a new `CreateDepthTarget`/`DestroyDepthTarget` device
   pair, recreated by `SceneRenderer::LoadSurface`.
2. **The device, as part of the surface.** `LoadRenderSurface` creates a
   surface-sized depth target beside the swapchain images;
   `UnloadRenderSurface` destroys it; `FrameContext` lends a borrowed handle.
3. Expose The Forge's `addRenderTarget` — forbidden by Constitution II.

### B. Which depth mapping the projection uses

1. Standard-Z: near maps to 0, far to 1, compare Less.
2. **Reverse-Z: near maps to 1, far to 0, compare GreaterEqual.**
3. Either, selected through a public convention descriptor.

### C. What the public contract says about depth state

1. A full public depth-state block: compare enum, bounds, stencil.
2. **Two booleans on `GraphicsPipelineDesc`: `depthTest`, `depthWrite`.**
3. Nothing — depth is always on for every pipeline.

## Decision

**A2, B2, and C2 are selected.** They introduce the following rules.

### The depth buffer is part of the surface

`IGraphicsDevice::LoadRenderSurface` creates one depth target matching the
surface extent, and `UnloadRenderSurface` destroys it with the rest of the
surface generation. `FrameContext` gains one field:

```cpp
// Borrowed exactly as renderTarget is: owned by the device, valid for the
// lease, never destroyed by a renderer.
RenderTargetHandle depthTarget{};
```

Resize, surface loss, and recreation need no new caller work: the depth
target's lifetime is the surface generation's, which the existing lifecycle
already manages. The depth pixel format is chosen privately by `ForgeBackend`
(32-bit float depth on both current targets) and appears in no public
contract, for the same reason the clip-space convention does not.

### Clearing binds colour and depth together

The foundation clears through the same call that binds targets, so the engine
contract does too. `ICommandList::ClearRenderTarget` gains a depth-target
parameter:

```cpp
// Clears colour to `color` and, when depthTarget is valid, clears depth to
// the far-plane value of the engine's depth convention. The depth clear
// value is deliberately NOT a parameter: per-call choice is how a
// convention gets violated once, silently, in one code path.
virtual void ClearRenderTarget(RenderTargetHandle renderTarget, const Color& color,
                               RenderTargetHandle depthTarget = {}) = 0;
```

`SetRenderTarget` binds the frame's depth target alongside colour whenever the
frame carries one. An invalid `depthTarget` keeps today's colour-only
behaviour, so existing tests and the headless double stay valid without
edits.

### Reverse-Z is the engine's one depth convention

`RenderCore::MakePerspective` switches from `perspectiveLH` to
`perspectiveLH_ReverseZ`. Its signature, its parameter meanings, its R1
conversion, and its rejection rules do not change; what changes is the
produced matrix — near maps to 1, far to 0. `ForgeBackend` sets the pipeline
compare mode to GreaterEqual and the depth clear value to 0 privately.

The convention therefore lives in exactly two places — the projection
(`RenderCore`) and the compare/clear translation (`ForgeBackend/Private`) —
and in no public type. No module can branch on it, so no module can disagree
with it. The pair is pinned by tests, not by review: a hand-computed
reverse-Z matrix expectation on both instruction sets, and a draw-order test
that fails if either half of the convention flips alone.

Reverse-Z is chosen because floating-point depth resolution concentrates near
zero; reversing the mapping spends that resolution at the far end, where
standard-Z produces z-fighting. The foundation's own camera controller
resolves through `perspectiveLH_ReverseZ`, so this follows the foundation
instead of fighting it.

### Depth state is two booleans on the pipeline

```cpp
// GraphicsPipelineDesc
bool depthTest  = false;   // compare against the surface depth buffer
bool depthWrite = false;   // record this pipeline's depth
```

The compare function is not public: it is the convention's, not the
pipeline's. `SceneRenderer` enables both. The defaults keep every existing
pipeline description valid and colour-only, which is also what keeps the
existing surface-lifecycle tests passing unchanged.

A full depth-state block (option C1) adds a public enum whose only correct
value is the convention's, and stencil state nothing consumes. Always-on
(option C3) removes the choice UI, sky, and debug-draw pipelines will need,
and would force the next feature to change this contract again.

### What this deliberately does not include

- **No stencil.** The depth format is depth-only until something consumes
  stencil; adding it later is a private format change plus one contract
  addition, not a rework.
- **No depth readback, no depth-dependent culling, no transparency policy.**
  Sorting and blending remain future work; this ADR only makes opaque overlap
  resolve correctly.
- **No shader change.** Depth test and write are fixed-function; the 006
  shaders already emit clip-space positions with meaningful Z through the
  projection.

## Consequences

### Positive

- Overlap resolves by depth on both targets, and US3's excluded criterion
  becomes measurable: drawing the same two items far-then-near and
  near-then-far must produce the same image.
- The game contract is untouched: `IGameInstance`, `ViewpointDesc`, the
  drawable record, and the snapshot are all exactly as ADR-0009 left them.
- The convention question is settled at the only cheap moment, in the
  direction the foundation already points, with no public type carrying it.
- The surface lifecycle absorbs the new resource without new caller
  obligations, and the headless double keeps working with an invalid depth
  handle.

### Negative

- `ClearRenderTarget` grows a defaulted parameter and `FrameContext` a field:
  both are public-contract changes, which is why this ADR exists.
- One depth target's memory per surface (extent × 4 bytes), paid always, used
  only by pipelines that opt in.
- `MakePerspective`'s output changes for the same inputs. Every hand-computed
  projection expectation from 006 must be recomputed for reverse-Z in the
  implementing feature — a one-time test-maintenance cost that grows the
  longer the switch waits.
- Equal-depth fragments now resolve by GreaterEqual, so coplanar items still
  depend on submission order. That is inherent to any single compare mode and
  is not claimed fixed.

## Validation

- **Headless unit tests, `RenderCore/Tests`**: the reverse-Z matrix matches a
  hand-computed expectation on SSE and NEON; near maps to 1 and far to 0
  within the pinned epsilon; every 006 rejection rule still returns identity.
- **Headless contract tests**: a `GraphicsPipelineDesc` with depth flags
  remains valid; colour-only descriptions behave exactly as before; the
  headless double accepts a frame with an invalid depth target.
- **The decisive draw-order test, `Renderer/Tests`**: two items at different
  view depths, submitted in both orders, produce identical recorded command
  streams up to constant contents — and on-device, identical images. This is
  the test that fails if the projection and the compare mode ever disagree.
- **Surface-lifecycle tests**: the existing reload suite passes with depth
  present; the depth target is released with its surface generation across 20
  recreation cycles; shutdown order is unchanged.
- **Visual reference**: `windows-visual-reference.png` is re-captured with an
  intersecting arrangement so a depth regression is visible, and the Android
  parity leg inherits the same hardware-deferral rule as 006.
- **Architecture gates**: unchanged set; the vocabulary and boundary gates
  already cover every module this ADR touches.

## Revisit conditions

- Anything consumes stencil — the private format and the contract reopen
  together.
- Transparency or blending work begins — depth-write policy per pipeline is
  reconsidered alongside sorting.
- MSAA is proposed — the surface-owned depth target gains a sample count and
  the `FrameContext` lease is re-reviewed.
- A visibility or depth-prepass feature arrives — the single depth target per
  surface may become several, which is an ownership change.
- A future backend lacks a 32-bit float depth format — the private format
  choice widens, still privately.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
  (principles II, IV, V, VI)
- [ADR-0009](0009-render-scene-boundary.md) — the render boundary this builds
  on; its R1 correction is the precedent for keeping conventions out of
  public contracts
- [09-runtime-layers.md](../09-runtime-layers.md) — L3 placement
- [`specs/006-render-scene-boundary/closure.md`](../../../specs/006-render-scene-boundary/closure.md)
  — depth buffering recorded as deliberately left work
- The pinned The Forge: `IGraphics.h` depth-state and depth-binding surfaces;
  ModifiedSonyMath `perspectiveLH_ReverseZ`; `ICameraController.h` resolving
  through it (consulted as the foundation's native pattern, per the reuse
  policy in `07-implementation-sequencing.md`)
