# Closure: Depth Buffer and Reverse-Z

**Feature**: 007-depth-reverse-z
**Closed**: 2026-08-15
**Authority**: [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md) (accepted 2026-08-15)

## What shipped

Overlapping opaque items resolve by distance from the viewpoint instead of by
the order the game described them in, and the engine has exactly one depth
convention, living in exactly two places.

- **RenderCore** (L3): `MakePerspective` now calls
  `perspectiveLH_ReverseZ` — the near plane maps to NDC depth 1 and the far
  plane to 0. The signature, the R1 vertical-FOV/inverse-aspect conversion,
  and every rejection rule are byte-identical; only the two Z-column cells
  change. This is the projection half of the convention.
- **GraphicsRHI** (L3): three defaulted additions and nothing else.
  `FrameContext::depthTarget`, borrowed on exactly `renderTarget`'s terms;
  a defaulted `depthTarget` parameter on `ClearRenderTarget` whose clear value
  is deliberately not a caller's to choose; `depthTest` and `depthWrite` on
  `GraphicsPipelineDesc`, both `false`. Both `IsValid()` bodies are untouched:
  a depth-less frame is a valid frame, and a both-false description is exactly
  a description of today.
- **ForgeBackend** (L3, private): one depth target per loaded surface
  generation, created with `addRenderTarget` immediately after the swapchain
  succeeds in `LoadRenderSurface`, destroyed in `UnloadRenderSurface` before
  the swapchain under the existing `waitQueueIdle` — and on the late-failure
  and shutdown paths too. It starts in `RESOURCE_STATE_DEPTH_WRITE` and stays
  there for its whole life: nothing presents or samples it, so it needs no
  per-frame barrier (research R2). `AcquireFrame` lends its handle, carrying
  the same surface generation as the colour handle so stale-frame rejection
  covers both alike, and an index no swapchain image count can reach so the
  two namespaces cannot collide.
- **The comparison half**, in one new private header
  (`Private/ForgeDepthConvention.h`): compare GreaterEqual, clear value 0,
  and a 32-bit float depth format, with the pipeline and bind translations as
  pure functions the device calls and the tests pin. GreaterEqual rather than
  Greater so redrawing identical geometry in place stays stable; float32
  rather than unorm because a unorm buffer quantizes uniformly and wastes
  exactly the precision reverse-Z redistributes (research R3).
- **Renderer** (L3): `SceneRenderer` sets both pipeline flags and passes
  `frame.depthTarget` to the clear, so colour and depth reset together in the
  bind the render pass already needs.
- **Sandbox**: the two sample placements now overlap on screen at distinct
  view depths — first drawable at Z = 3, second at Z = 6 — keeping the
  asymmetric X/Y signs from 006 so a mirrored image is still catchable. Which
  item wins was hand-computed before the first frame was drawn and recorded
  beside the placements.

**No build target and no dependency edge was added.** Both authored manifests
are untouched; the solution regenerates to the same 19 targets. This is the
second feature since 004 to add zero build targets.

## The convention cannot half-flip

Three tests, and the mutation demonstration that proves they bite:

1. **Projection half** — `ViewMatrixConventionTests`, headless, SSE and NEON
   from the same source: a point on the near plane projects to NDC depth 1 and
   one on the far plane to 0, asserted through the matrix off-axis. Every
   hand-computed expectation was recomputed from the research R1 algebra, and
   the 006 framing expressions were left character-for-character unchanged as
   the assertion that reverse-Z disturbed nothing but the Z column.
2. **Comparison half** — `ForgeBackendTests`, the one target allowed to see
   inside `ForgeBackend/Private`: an opted-in pipeline's depth state uses
   GreaterEqual, the bind translation's depth clear value is 0, and a
   colour-only description still produces a pipeline with null depth state and
   unset depth format.
3. **The pair** — `SceneRendererTests`: the same two items at different view
   depths, described in both orders, record identical command streams, and the
   clear carries the frame's depth target.

### SC-007 — the mutation demonstration (review step, nothing shipped)

Performed once locally during review, each mutation reverted immediately:

| Mutation | Result |
|---|---|
| `perspectiveLH_ReverseZ` → `perspectiveLH` (projection half alone) | `RenderCoreTests` 7/9 — both the recomputed matrix test and **"The near plane projects to NDC depth 1 and the far plane to 0"** fail |
| `CMP_GEQUAL` → `CMP_LEQUAL` (comparison half alone) | `ForgeBackendTests` 8/9 — **"An opted-in pipeline compares GreaterEqual and depth clears to the far value 0"** fails on the compare |
| depth clear `0.0F` → `1.0F` (the same half's other value) | `ForgeBackendTests` 8/9 — the same named test fails, on the clear value |

Both halves reverted, rebuilt, and re-run: 9/9 and 9/9. The working tree was
verified clean against the commit afterwards.

## Verification record

- All nine Windows test executables pass in Debug, Release, and Automation:
  `RenderCoreTests` (9), `RendererTests` (5), `ForgeBackendTests` (9),
  `HeadlessHostTests` (5), `JetEngineRuntimeTests` (43), `JetEngineTests` (51),
  `WorldTests` (39), `FoundationHostTests` (2), and the Sandbox public-contract
  compile.
- `render-surface-reload.ps1` passes end to end on D3D12 with depth present:
  20 resize cycles, 21 surface loads, at most one surface's rendering
  resources live at any moment, none outliving the run, and marker and
  drawn-scene payloads byte-identical across 20 surface generations.
- The Windows visual reference was re-captured and matches the hand-computed
  prediction: the far item's upper two thirds are hidden behind the near item
  in exactly the predicted band, and its lower third protrudes clear. See
  [windows-visual-reference.md](windows-visual-reference.md) for the
  prediction, the measured pixel positions, and why the overlap survives every
  extent the reload gate produces.
- The structural absence check returns zero matches: no occurrence of the
  compare function, the depth format, or the convention's name in any of
  GraphicsRHI's five public headers. Recorded as a review note in
  `GraphicsRHI/README.md`.
- All four architecture gates pass.
- Both Android configurations cross-compile and link for arm64-v8a through the
  same CMake graph, including `RenderCoreTests` and `RendererTests`.

## Deferred — honestly, not passed

`adb devices` listed no attached device throughout implementation, so no ARM64
silicon was available. Per the inherited 005/006 rule, these legs are
**deferred**, never passed:

| Leg | Task | What remains |
|---|---|---|
| `RenderCoreTests` on device — SSE/NEON parity for the recomputed reverse-Z matrices | T018 | `android-world-tests.ps1 -DeviceSerial <serial>` on native ARM64; record `NativeArm64Silicon` |
| Android visual parity — same occlusion, orientation, and framing as the Windows reference | T019 | Compare against `windows-visual-reference.png` with the prediction in the accompanying note |
| Android surface-resume — same occlusion described and drawn after recreation | T022 | `android-surface-resume.ps1 -DeviceSerial <serial>` |

SC-002's Android half is open exactly to the extent of those legs. Everything
reachable without hardware is done: both configurations cross-compile, and the
projection maths that must agree across instruction sets is pinned by a suite
that builds for both from one source.

## Deviations from the planning artifacts

Recorded so a reader knows these were deliberate.

1. **The sample triangle carries one colour per corner instead of one flat
   red.** Two overlapping opaque items in a single flat colour produce an
   identical union whichever one wins, so the visual reference could not have
   shown occlusion at all — the exact vacuous pass research risk 2 warns
   about, in the one place the planning artifacts did not anticipate it. The
   change is three constants of sample geometry data (ADR-0007's recorded
   debt), touches no contract, and leaves the shader untouched. Agreed before
   it was made, and the spec's sample-content assumption was amended to record
   it rather than left contradicting the code.

2. **The comparison half and the depth-target bookkeeping live in a new
   private header rather than inline in `ForgeGraphicsDevice.cpp`.** The plan
   named the device and command-list files; the values themselves needed to be
   assertable, and `CreateGraphicsPipeline` cannot run without a live
   renderer. Extracting the translations as pure functions and the
   per-generation accounting as its own small type is what lets
   `ForgeBackendTests` pin the real code path rather than a copy of it — the
   same reason `ForgeSurfaceBindingState` and the registry's rejection rules
   already live in private headers. No `.cpp` was added, so the authored
   manifest stays untouched.

3. **`render-surface-reload.ps1` gained two assertions rather than only
   documentation.** T020 asked for the depth target to join the accounting the
   gate reads. Because that accounting is derived from the surface events the
   depth target is created and destroyed inside, joining it needed no new
   counter — so the task's substance became two guards that make the existing
   assertions meaningful: every load is unloaded (nothing outlived the run),
   and the two drawn items sit at distinct view depths (a future placement
   change cannot quietly return the scene to a coplanar pair).

4. **SC-003's wording was reconciled with research R4 after the fact.** The
   criterion asked for the existing suites to pass "without modification",
   while R4 had already enumerated the seven `ClearRenderTarget`
   implementations the widened contract forces to change. The stronger
   property — no assertion weakened or rewritten in intent, verified by
   auditing the whole diff in T014 — is what was actually held to, and SC-003
   now says so.

## Notes for the next reader

- **Research R1 says the SSE and NEON `perspectiveLH_ReverseZ` are
  implemented identically. They are not — but the algebra is.** NEON and
  scalar rewrite the two Z cells in place; SSE calls `perspectiveLH` with the
  near and far planes swapped. Both reduce to R1's
  `col2.z = -zNear/(zFar-zNear)`, `col3.z = +zNear*zFar/(zFar-zNear)`, which
  is why the hand-computed expectations pass unchanged on both. Worth knowing
  before reading the foundation and concluding the research is wrong.
- The depth range in play is 0.1 / 1000, so NDC depths sit near zero
  (0.0332 and 0.0166 for the two sample items). That is reverse-Z working as
  intended — the precision is spent where the geometry is — and not a sign
  that something collapsed.
