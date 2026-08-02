# RenderCore

- Status: planned
- Layer: Engine
- Owns: shader, material, mesh, render-resource, and render-scene abstractions
- Allowed dependencies: `Core`, `Asset`, `GraphicsRHI`
- Forbidden dependencies: World, Actor, and game rules

RenderCore describes renderable data; it does not decide gameplay visibility or game state.
