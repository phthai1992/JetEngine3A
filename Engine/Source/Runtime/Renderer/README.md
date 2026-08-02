# Renderer

- Status: planned
- Layer: Engine
- Owns: frame construction, visibility, lighting, shadows, and post-processing
- Allowed dependencies: `RenderCore`, `GraphicsRHI`
- Forbidden dependencies: Actor storage and project gameplay

The initial planned renderer is a small forward PBR pipeline. That choice is not implemented and may require its own ADR.
