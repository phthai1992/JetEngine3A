# GraphicsRHI

- Status: implemented for the entry/lifecycle milestone
- Layer: Engine
- Owns: engine-defined GPU resource, synchronization, command, and presentation contracts
- Allowed dependencies: `Core`
- Forbidden dependencies: public The Forge types, gameplay objects, and project code

GraphicsRHI defines the vocabulary consumed by RenderCore. It does not implement a renderer.

Handles such as `BufferHandle`, `PipelineHandle`, and `RenderTargetHandle` are
opaque engine-owned values. Their native resources remain owned by the private
graphics backend; public/project code may copy a handle but never casts it to,
retains, or destroys a foundation/native graphics pointer. `FrameContext` is a
borrowed, call-scoped lease and becomes invalid immediately after submission or
discard.
