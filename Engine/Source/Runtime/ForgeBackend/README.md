# ForgeBackend

- Status: implemented initial D3D12 path
- Layer: Engine
- Owns: private translation between GraphicsRHI contracts and The Forge
- Allowed dependencies: `Core`, `GraphicsRHI`, `Engine/Foundation/TheForge`
- Forbidden dependencies: Framework and Projects

This is the graphics module permitted to include The Forge headers directly. No
The Forge type may appear in its public contract. `ForgeGraphicsDevice` owns the
renderer, queue, swapchain and frame submission; `ForgeCommandList` translates
engine commands; `ForgeResourceRegistry` keeps opaque, generation-checked handles.
Screenshot capture is an Automation-only compile path and is absent from Release.
