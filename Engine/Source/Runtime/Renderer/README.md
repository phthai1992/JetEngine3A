# Renderer

- Status: implemented (006-render-scene-boundary)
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

## The last of the built-in-triangle arrangement

The sample geometry compiled into `Private/SceneRenderer.cpp` and the
project-authored shader it names (`Triangle.vert`/`Triangle.frag`, owned by
`Projects/Sandbox/Content/Shaders/Triangle/`) are the final residue of the
temporary path ADR-0007 recorded as debt. The engine's sample-drawing code
naming project content is a real Engine-consumes-Project edge; it stays
visible here and is removed when an asset path lets a game supply drawable
content instead of being compiled into the engine's launcher target. Moving
the shaders into the Engine would deepen the debt, not repay it -- they are
project content and stay where they are.
