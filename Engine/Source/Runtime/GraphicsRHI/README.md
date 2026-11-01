# GraphicsRHI

ADR0015/EO1 now declare content layouts/sets, textures, samplers, indexed commands
and epoch-bearing upload tickets. Unimplemented capabilities return recoverable
Unsupported with unchanged outputs; they allocate nothing and are not advertised
as supported. Invalid/duplicate binding descriptions reject before creation.
The native backend implements recording references, native-fence retirement and
declared content layouts. Legacy scene bindings are removed. Default stand-ins
continue to report Unsupported until they implement each capability.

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

## Accepted target and implementation status

The source separates CPU invalidation and physical GPU retirement, declares
versioned binding layouts and shader interfaces, indexed draw, texture/sampler
resources and bounded asynchronous uploads. Default methods return Unsupported
without mutating caller outputs; capabilities are advertised by implementations.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

GPU handles now carry deviceEpoch64 in addition to index/generation; equality
and resolution include all three. The two-argument fixture convention names
epoch1; production devices must use the composition-root epoch explicitly.
FrameContext also carries a nonreused recording lease serial and device epoch;
real backends validate both before submit/discard. Default single-epoch values
keep headless fixtures usable, without granting a native-device lease.

DeviceHealth distinguishes Ready/Lost/Failed from an unimplemented Unknown
query. Native-confirmed loss may certify safe teardown release without ordinary
fence completion; Health remains Lost and uploads must fail, never become
Completed. An ambiguous failure retains ownership until native teardown proof.
The native producer implements these content capabilities. Upload admission
copies caller bytes before returning; tickets remain Pending until final native
fence completion. Cancel retains submitted storage and Release rejects Pending.
Read-only GraphicsResourceStats reports actual allocated/state/retirement and
upload counters. A retired resource cannot be recorded for new use, while its
native allocation remains pinned through existing recording/submission owners.

<!-- module-contract-v1 -->
## Module ownership

GraphicsRHI owns engine-owned graphics descriptors, handles, recording leases and result contracts.

## Module contract

The owning [contract source](Public/IGraphicsDevice.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Unsupported capabilities return Unsupported. CapacityExceeded admits no partial object; CPU invalidation is separate from fence-confirmed native destruction.

## Module compatibility

No Forge/native graphics type appears in the public contract. Existing result values and submitted-resource epoch/fence semantics remain binding. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md).
