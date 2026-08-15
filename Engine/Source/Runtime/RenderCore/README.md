# RenderCore

- Status: implemented (006-render-scene-boundary)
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
