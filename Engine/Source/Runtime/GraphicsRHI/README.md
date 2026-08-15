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

## Depth crosses this boundary as three defaulted additions, and nothing else

`FrameContext::depthTarget` is borrowed on exactly `renderTarget`'s terms:
owned by the device with the surface generation, valid until the frame is
submitted or discarded or the generation is unloaded, never destroyed by a
renderer. An invalid handle means the frame has no depth resource -- every
depth behaviour is skipped and the frame is still valid, which is why
`IsValid()` does not require it.

`ClearRenderTarget`'s depth parameter defaults to an invalid handle, so an
existing call is unchanged and clears colour only. Its clear value is
deliberately not a parameter: per-call choice is how a convention gets
violated once, silently, in one code path.

`GraphicsPipelineDesc::depthTest` and `depthWrite` both default to `false`,
so every description written before depth existed stays valid and colour-only.

**Review note (ADR-0010).** The depth convention appears in no public type
here. The check is structural and takes one command:

```powershell
Select-String -Path Engine\Source\Runtime\GraphicsRHI\Public\*.h -Pattern 'GEQUAL|GreaterEqual|D32|ReverseZ|reverse'
```

Zero matches is the requirement. The compare function, the clear value, and
the depth pixel format live in `ForgeBackend/Private` and are pinned by that
module's own tests. No consumer can select or observe the convention, so no
consumer can ever disagree with it -- and a match here means something leaked
that should not exist.
