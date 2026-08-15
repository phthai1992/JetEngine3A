# RenderCore

- Status: implemented (006-render-scene-boundary, 007-depth-reverse-z)
- Layer: Engine (L3 -- see [09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md))
- Owns: the immutable per-frame render-scene snapshot (`RenderScene`, `RenderItem`, `RenderView`), its only writer (`RenderSceneBuilder`), the item cap (`kMaxItems`), and the view construction helpers (`MakeViewFromWorld`, `MakePerspective`)
- Allowed dependencies: `Core` (the approved math gateway)
- Forbidden dependencies: `World`, Framework modules, projects, `GraphicsRHI`, and the reserved gameplay vocabulary -- no actor, pawn, controller, game-mode, or camera concept may enter this module

RenderCore describes renderable data as values. The snapshot holds no
pointer, no `EntityId`, and nothing requiring a `World` to interpret
(ADR-0009); an item's `objectId` is opaque and one-way. That rule is what
lets the `Render` phase move to another thread later without a contract
change.

**Ownership and validity**: `EngineRuntime` owns one `RenderScene` for the
whole session and refills it every frame through a stack-lived
`RenderSceneBuilder`. The snapshot is valid from the start of the `Extract`
phase until the end of the `Render` phase of the same frame; reading it
outside that window is a contract violation. `Begin()` clears without
releasing capacity, so a steady-state frame allocates nothing.

**The cap**: `kMaxItems = 128`, sized so the per-frame constant block fits
Vulkan's guaranteed 16 KiB uniform range (research R2). Overflow is a counted,
diagnosable outcome -- `DroppedCount()` -- never an overrun and never a failed
frame.

**The maths**: `MakeViewFromWorld` is a full-precision affine inverse, correct
under non-uniform scale. `MakePerspective` takes the conventional vertical
field of view and width-over-height aspect and converts to the pinned
foundation's horizontal-FOV, inverse-aspect form internally (research R1);
every degenerate input a minimized window can produce returns identity. Both
are pinned by `ViewMatrixConventionTests` on SSE and NEON alike.

## One half of the depth convention lives here

`MakePerspective` produces a **reverse-Z** projection: the near plane maps to
NDC depth 1 and the far plane to 0, spending float precision at distance where
a uniform mapping wastes it (ADR-0010). This is one of exactly two places the
engine's depth convention exists. The other is the compare function and clear
value in `ForgeBackend/Private`, which no public type can name; the two halves
must agree or the far item wins every overlap, so each is pinned by its own
test and neither can flip alone. The pin here is named for what it asserts:
a point on the near plane projects to NDC depth 1 and one on the far plane
to 0, asserted through the matrix rather than against the function's own
output.
