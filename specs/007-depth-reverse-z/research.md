# Research: Depth Buffer and Reverse-Z

**Feature**: 007-depth-reverse-z
**Date**: 2026-08-15
**Authority**: [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md)

ADR-0010 was drafted from source inspection, so this feature starts with no
open spikes. The five facts below are recorded so implementation copies them
instead of re-deriving them; each was established by reading the pinned
foundation or the current modules.

---

## R1 — The reverse-Z matrix, exactly, for hand-computed expectations

**Decision**: expectations are recomputed from the algebra below, not by
running the function and pasting its output.

`Matrix4::perspectiveLH_ReverseZ` (ModifiedSonyMath, sse and neon identically)
takes the standard LH matrix and rewrites two cells
(`neon/matrix.hpp:1861-1871`):

```text
standard LH:   col2 = (0, 0,  zFar/(zFar-zNear),        1)
               col3 = (0, 0, -zNear*zFar/(zFar-zNear),  0)

reverse-Z:     col2.z :=  col2.w - col2.z  =  -zNear/(zFar-zNear)
               col3.z :=  -col3.z          =  +zNear*zFar/(zFar-zNear)
```

Verification of the mapping, which the convention pin test asserts directly:

```text
view z = zNear:  clip.z = -zNear²/(zFar-zNear) + zNear*zFar/(zFar-zNear)
                        = zNear   ; clip.w = zNear   ; NDC z = 1  ✓
view z = zFar:   clip.z = -zNear*zFar/(zFar-zNear) + zNear*zFar/(zFar-zNear)
                        = 0       ; clip.w = zFar    ; NDC z = 0  ✓
```

The X and Y columns are untouched, so every 006 expectation about field of
view, aspect conversion, and framing carries over — only the Z column cells
change. `USE_VERTICAL_FIELD_OF_VIEW` remains 0 in the pinned revision; the R1
conversion from 006 (vertical FOV, width-over-height aspect → horizontal FOV,
inverse aspect) is untouched.

---

## R2 — Depth target lifecycle and state model in the pinned foundation

**Decision**: one depth `RenderTarget` per loaded surface generation, created
with `addRenderTarget` immediately after the swapchain succeeds in
`LoadRenderSurface`, destroyed with `removeRenderTarget` in
`UnloadRenderSurface` before the swapchain (both under the existing
`waitQueueIdle`). Created with `mStartState = RESOURCE_STATE_DEPTH_WRITE` and
kept there for its whole life — no per-frame barrier.

**Evidence and reasoning**:

- `LoadRenderSurface` (`ForgeGraphicsDevice.cpp:146-192`) already owns the
  create-after-validate, destroy-on-late-failure sequence the depth target
  joins; `UnloadRenderSurface` (`:194-201`) already waits the queue idle, so
  removal is unconditionally safe there.
- The colour target needs per-frame barriers only because presentation flips
  it between `PRESENT` and `RENDER_TARGET` (`:392-394, 406-408`). Nothing
  ever presents or samples the depth target, so it can stay in
  `RESOURCE_STATE_DEPTH_WRITE` permanently.
- **One depth target is enough despite two frames in flight**: frames overlap
  CPU-record against GPU-execute, but all command buffers execute serially on
  the single graphics queue, so frame N's depth writes complete before frame
  N+1's clear executes. The Forge's own single-queue samples share one depth
  target the same way. This becomes false only with multiple queues or
  overlapping render passes — both far outside this feature.
- The handle issued into `FrameContext.depthTarget` follows the colour
  pattern (`:395`): an engine-owned `RenderTargetHandle` carrying the surface
  generation, so stale-frame rejection keeps working identically. A distinct
  index namespace (the colour handle uses the swapchain image index)
  distinguishes it; the exact sentinel is an implementation detail.
- `ForgeCommandList::Begin` (`ForgeCommandList.cpp:7-12`) already receives the
  per-frame colour `RenderTarget*` and its handle; it gains the depth pair the
  same way. `SubmitFrame`/`DiscardFrame` already unbind with
  `cmdBindRenderTargets(nullptr)`, which covers depth too.

---

## R3 — Pipeline translation for the two booleans

**Decision**: when `depthTest || depthWrite`, the backend fills a
`DepthStateDesc{mDepthTest, mDepthWrite, CMP_GEQUAL}` into `pDepthState` and
sets `mDepthStencilFormat` to its private depth format. When both are false,
it emits exactly today's `PipelineDesc` — `pDepthState` null, depth format
unset — byte-for-byte the current behaviour (`ForgeGraphicsDevice.cpp:342-361`).

The depth format is 32-bit float depth, chosen privately. It pairs with
reverse-Z deliberately: an unorm depth buffer quantizes uniformly and wastes
what reverse-Z redistributes, while float32 depth plus reverse-Z is the
standard high-precision pairing and the reason ADR-0010 chose both together.

`CMP_GEQUAL` rather than `CMP_GREATER` so that redrawing identical geometry
in place (the equal case) remains stable rather than z-fighting with itself.

---

## R4 — The contract-change ripple, enumerated

**Decision**: the `ClearRenderTarget` signature change updates exactly seven
`ICommandList` implementations; callers do not change because the parameter
defaults to an invalid handle.

| Implementation | Kind | Behavioural change |
|---|---|---|
| `ForgeBackend/Private/ForgeCommandList` | real | fills `mDepthStencil` when the handle is valid |
| `Engine/Tests/NullGraphicsDevice.h` NoopCommandList | double | signature only; its `AcquireFrame` deliberately leaves `depthTarget` invalid — the headless colour-only path is a **feature**, proving FR-007 |
| `Renderer/Tests/SceneRendererTests.cpp` RecordingCommandList | double | records the depth handle so the two-order test can assert the clear |
| `EngineRuntime/Tests/FramePhaseOrderTests.cpp` NoopCommandList | double | signature only |
| `EngineRuntime/Tests/LifecycleObserverTests.cpp` ObserverCommandList | double | signature only |
| `EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` NoopCommandList | double | signature only |
| `EngineRuntime/Tests/RenderExtractionTests.cpp` RecordingCommandList | double | signature only |

`SetRenderTarget` keeps its signature — the depth target travels inside the
frame, and the command list already knows its own frame's targets from
`Begin`, exactly as it knows the colour target today.

---

## R5 — How the convention is pinned so it cannot half-flip

**Decision**: three tests, two of them unit-level and named for the
convention, one integration-level covering the pair:

1. **Projection half** (`ViewMatrixConventionTests`, headless, SSE+NEON): a
   point at the near plane projects to NDC z = 1 and a point at the far plane
   to NDC z = 0, asserted through the matrix itself — not through the
   function's own output re-used as the expectation.
2. **Comparison half** (`ForgeBackend` tests, which are private-aware): the
   `DepthStateDesc` built for an opted-in pipeline uses GreaterEqual, and the
   depth clear value used in the bind translation is 0. These live in backend
   tests precisely because the values are private — the test target is the
   one place allowed to see them.
3. **The pair** (`SceneRendererTests` + on-device): two items at different
   view depths, described in both orders, produce identical recorded command
   streams headlessly and identical images on device, with the near item
   visible. If either half flips alone, the far item wins and this fails.

SC-007's mutation demonstration is a review step, not a shipped artifact:
flip each half once locally, watch the named test fail, revert.

---

## Open risks carried into implementation

1. **The depth target's memory lives beside the swapchain on Android surface
   recreation.** The 006 reload machinery asserts resource pairing per
   generation; the depth target must join that accounting so a leak across
   `TERM_WINDOW`/`INIT_WINDOW` cycles is caught by the existing 20-cycle
   assertion rather than by hardware OOM much later.
2. **The two sample triangles are coplanar today** (both at the same view
   depth). The overlap arrangement must give them distinct depths *and*
   screen overlap, or the decisive test passes vacuously. The task that
   changes placements must also hand-compute which item is nearer and record
   it next to the visual reference.
