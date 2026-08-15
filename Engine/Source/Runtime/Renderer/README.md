# Renderer

- Status: implemented (006-render-scene-boundary, 007-depth-reverse-z)
- Layer: Engine (L3 -- see [09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md))
- Owns: `SceneRenderer` -- turning the frame's `RenderScene` snapshot into draw commands -- and its GPU resources (vertex buffer, scene-constant buffer, pipeline)
- Allowed dependencies: `RenderCore`, `GraphicsRHI`, `Core`
- Forbidden dependencies: `World`, Framework modules, projects, and the reserved gameplay vocabulary -- no actor, pawn, controller, game-mode, or camera concept may enter this module

The Renderer consumes extracted render-scene data and never traverses
gameplay objects (constitution, Architectural Constraints). `Render` reads
the snapshot only, within its validity window -- start of `Extract` to end of
`Render`, same frame -- and mutates neither the scene nor any world state.

**Per frame**: the view-projection matrix is composed once
(`projection * view`, the pinned column-vector order, asserted against a
CPU-computed expectation in `SceneRendererTests`), each item's world matrix is
copied into the `SceneConstants` block in snapshot order, the block is
uploaded with one `UpdateBuffer`, and the items are drawn with one constant
bind and one instanced draw. Zero descriptor work per item (research R2).

**Lifecycle**: `Initialize` / `LoadSurface` / `UnloadSurface` / `Render` /
`Shutdown`, deliberately the shape the deleted `BuiltinTriangle` had, so the
presentation-surface lifecycle tests apply unchanged. Resources are released
before the graphics device shuts down; `device` is borrowed for the object's
whole life, `frame` for one `Render` call.

**Depth**: `SceneRenderer` opts into both pipeline depth flags -- `depthTest`
and `depthWrite` -- and passes the frame's borrowed `depthTarget` to
`ClearRenderTarget`, so colour and depth reset together in the bind the render
pass already needs. Opaque items therefore resolve by distance from the
viewpoint rather than by the order the game described them in, which
`SceneRendererTests` pins: the same two items at different view depths,
described in both orders, record identical command streams. What the
comparison actually *is* -- the compare function, the clear value, the depth
format -- belongs to the engine's depth convention and is deliberately not
something this module can name or observe (ADR-0010). A frame that lends no
depth target still renders: every depth behaviour is simply skipped.

## The last of the built-in-triangle arrangement

The sample geometry compiled into `Private/SceneRenderer.cpp` -- one triangle,
one colour per corner so two overlapping items can be told apart on screen --
and the
project-authored shader it names (`Triangle.vert`/`Triangle.frag`, owned by
`Projects/Sandbox/Content/Shaders/Triangle/`) are the final residue of the
temporary path ADR-0007 recorded as debt. The engine's sample-drawing code
naming project content is a real Engine-consumes-Project edge; it stays
visible here and is removed when an asset path lets a game supply drawable
content instead of being compiled into the engine's launcher target. Moving
the shaders into the Engine would deepen the debt, not repay it -- they are
project content and stay where they are.
