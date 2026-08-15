# Data Model: Depth Buffer and Reverse-Z

**Feature**: 007-depth-reverse-z
**Date**: 2026-08-15

This feature adds no new value type that crosses a module boundary. It widens
three existing public types and changes one function's produced matrix. The
governing rule from [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md):
the depth convention appears in **no** public type.

## GraphicsRHI

### `FrameContext` (widened)

| Field | Type | Initial | Notes |
|---|---|---|---|
| `depthTarget` | `RenderTargetHandle` | invalid | **New.** Borrowed on exactly `renderTarget`'s terms: device-owned, valid for the lease, never destroyed by a renderer. Invalid means the frame has no depth resource and every depth behaviour is skipped — the headless double's deliberate state. |

`IsValid()` is **unchanged** — it does not require `depthTarget`, because a
depth-less frame is a valid frame (FR-007).

### `GraphicsPipelineDesc` (widened)

| Field | Type | Initial | Notes |
|---|---|---|---|
| `depthTest` | `bool` | `false` | Compare fragments against the surface depth buffer. The compare function is not public: it belongs to the convention. |
| `depthWrite` | `bool` | `false` | Record this pipeline's depth. |

`IsValid()` is unchanged; both-false descriptions are today's descriptions.

### `ICommandList::ClearRenderTarget` (widened)

```cpp
virtual void ClearRenderTarget(RenderTargetHandle renderTarget, const Color& color,
                               RenderTargetHandle depthTarget = {}) = 0;
```

An invalid `depthTarget` is today's colour-only clear. A valid one also clears
depth to the convention's far value — **not a parameter**, by ADR-0010's rule
that per-call choice is how a convention gets violated once, silently.

`SetRenderTarget` keeps its signature; the command list knows its frame's
depth target from its private `Begin`, exactly as it knows colour.

## RenderCore

### `MakePerspective` (behaviour change, signature unchanged)

| Property | Before (006) | After (007) |
|---|---|---|
| Foundation call | `perspectiveLH` | `perspectiveLH_ReverseZ` |
| Near plane maps to | NDC z = 0 | **NDC z = 1** |
| Far plane maps to | NDC z = 1 | **NDC z = 0** |
| FOV/aspect conversion | R1 (006) | unchanged |
| Rejection rules | non-finite / non-positive / inverted range → identity | unchanged |

Only the two Z-column cells change (research R1 has the exact algebra).

## ForgeBackend (private — recorded for the implementing tasks, not a contract)

| Item | Value | Where |
|---|---|---|
| Depth target | one per loaded surface generation, surface extent, `mStartState = RESOURCE_STATE_DEPTH_WRITE`, no per-frame barrier | created/destroyed beside the swapchain |
| Depth format | 32-bit float depth | pipeline + target creation; never public |
| Compare mode | GreaterEqual | `DepthStateDesc` when a pipeline opts in |
| Depth clear value | 0.0 (the reverse-Z far plane) | bind translation |
| Handle | `RenderTargetHandle` carrying the surface generation, distinct index namespace from colour | issued in `AcquireFrame` |

## Renderer

`SceneRenderer` opts in: pipeline description sets both depth booleans, and
`Render` passes `frame.depthTarget` to the clear. No other change; the
snapshot, the constants, and the draw are untouched.

## State and lifetime summary

```text
LoadRenderSurface     swapchain + depth target created (one generation)
AcquireFrame          FrameContext lends colour + depth handles
  ClearRenderTarget   colour to the caller's colour, depth to the convention's 0
  Draw (opted in)     test GreaterEqual, write depth
SubmitFrame           unbind covers both; depth stays in DEPTH_WRITE state
UnloadRenderSurface   depth target destroyed with its generation, before the swapchain
Shutdown              unchanged ordering: renderer resources, then device
```

Nothing above L3 sees any of this. A game still sees only drawable marks and
`CurrentViewpoint`.
