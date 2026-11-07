# GraphicsRHI

Scope: implemented module contract. Owner: GraphicsRHI. Reviewed: 2026-11-07.

GraphicsRHI defines engine-owned descriptors, opaque GPU handles, commands, shader
layouts, surface and submission/fence results. It never depends on ForgeBackend. Frame
command values are borrowed until submit/discard.

CPU handle invalidation and native allocation retirement differ. Explicit pins and
actual fences govern reuse; native renderer/window types remain private.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/rendering.md).

## Module ownership

GraphicsRHI owns engine-owned graphics descriptors, handles, recording leases and result contracts.

## Module contract

The owning [contract source](Public/IGraphicsDevice.h) defines the callable surface and lifetime.

## Module errors

Unsupported capabilities return Unsupported. CapacityExceeded admits no partial object; CPU invalidation is separate from fence-confirmed native destruction.

## Module compatibility

No Forge/native graphics type appears in the public contract. Existing result values and
submitted-resource epoch/fence semantics remain binding. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md).
