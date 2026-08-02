# ForgeBackend

- Status: planned
- Layer: Engine
- Owns: private translation between GraphicsRHI contracts and The Forge
- Allowed dependencies: `Core`, `GraphicsRHI`, `Engine/Foundation/TheForge`
- Forbidden dependencies: Framework and Projects

This is the only future JetEngine module permitted to include The Forge headers directly. No The Forge type may appear in its public contract.
