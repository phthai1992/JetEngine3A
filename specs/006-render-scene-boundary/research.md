# Research: Render Scene Boundary

**Feature**: 006-render-scene-boundary
**Date**: 2026-08-15
**Authority**: [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)

ADR-0009 required two spikes before their dependent work. Both were run against
the pinned The Forge revision by source inspection. Both are resolved, and the
first one **disproved a premise the ADR wrote into its decision**. That outcome
is recorded here rather than smoothed over, because it removes a public type the
ADR asked for.

---

## R1 — Which projection coordinate convention does each backend need?

**Decision**: One projection matrix works unchanged on both backends. No
per-backend branch, and **no `GraphicsRHI::ClipSpaceConvention` descriptor**.

**Evidence**:

The pinned Forge normalizes the Direct3D 12 / Vulkan Y-axis difference inside
its own Vulkan backend, by submitting a negative-height viewport:

```c
// Common_3/Graphics/Vulkan/Vulkan.c:8230
void cmdSetViewport(Cmd* pCmd, float x, float y, float width, float height, ...)
{
    VkViewport viewport = {
        .x = x,
        .y = y + height,      // origin moved to the bottom
        .width = width,
        .height = -height,    // and the axis inverted
        ...
    };
```

JetEngine already goes through that path. `ForgeCommandList.cpp:20` calls
`cmdSetViewport(command_, 0, 0, width_, height_, 0, 1)` with a positive height,
so the flip is applied for us on Vulkan and not on Direct3D 12. Both backends
therefore present the same Y-up normalized device space to a shader.

The Forge's own samples confirm the same conclusion from the other direction:
`Examples_3/Unit_Tests/src/01_Transformations` builds one projection with
`CameraMatrix::perspectiveReverseZ(...)` and runs it on every backend with no
API branch, and `ICameraController.h:159` shows that resolving to plain
`mat4::perspectiveLH_ReverseZ` outside VR.

**Consequence for ADR-0009**: as drafted, the ADR required a public
`GraphicsRHI::ClipSpaceConvention` descriptor, on the assumption that JetEngine
would have to encode the difference. It does not have to. The ADR's decision text
was corrected in place on 2026-08-15 — the rule is now *Backend coordinate
differences stay inside the backend* — with a correction note at the end of its
*Consequences*, on the same terms ADR-0008 recorded its own planning correction.
No implementation had been written against the earlier text.

**Therefore**: no `ClipSpaceConvention` type is added, and `MakePerspective` takes
no convention parameter. The property is not left unguarded: see
[quickstart.md](quickstart.md) step 7 for the check that catches a regression in
the foundation's normalization.

**Alternatives considered**:

- *Add the enumeration anyway, to honour the ADR's letter.* Rejected: it would be
  a public type with one value, no branch behind it, and a maintenance cost paid
  forever for a difference the foundation already absorbed.
- *Flip the projection matrix ourselves and stop relying on the backend.*
  Rejected: it would fight the foundation, and the first Forge upgrade that
  changed the viewport behaviour would double-flip.

**Follow-on discovery — the parameter convention is not what the spec assumed.**
`mat4::perspectiveLH(fovxRadians, aspectInverse, zNear, zFar)` takes a
**horizontal** field of view and the **inverse** aspect ratio (height ÷ width).
JetEngine exposes the conventional game-facing form — vertical field of view and
a normal aspect ratio — and converts inside `MakePerspective`:

```text
horizontalFov = 2 * atan( tan(verticalFov / 2) * aspectRatio )
aspectInverse = 1 / aspectRatio
```

Vertical is chosen over horizontal because it keeps framing stable when a window
is widened, which is the common case on desktop. The conversion is a place to be
wrong silently, so it is pinned by a test rather than trusted.

**Reverse-Z is not adopted.** The Forge samples prefer it for depth precision,
but JetEngine has no depth buffer: `GraphicsRHI` exposes colour render targets
only, and `ICommandList` has no depth clear or depth state. Plain
`perspectiveLH` is used. Depth buffering is a separate feature; until it exists,
overlapping items resolve in submission order, and this feature must not claim
otherwise.

---

## R2 — How does each item get its own transform, with no push constants?

**Decision**: One uniform buffer per frame-in-flight holding the frame's
view-projection matrix plus a fixed-size array of item world matrices. The
descriptor set is created once and updated once per frame-in-flight **at load
time**, never per frame and never per draw. Items are drawn with a single
instanced draw; the shader selects its matrix by instance index.

**Evidence**:

The pinned Forge has no push-constant command. Its complete binding surface is
`cmdBindRenderTargets`, `cmdBindPipeline`, `cmdBindDescriptorSet`,
`cmdBindIndexBuffer`, `cmdBindVertexBuffer` (`IGraphics.h:2884-2891`). Constants
travel through the shader-resource-table model — `BEGIN_SRT`, `BEGIN_SRT_SET(freq)`,
`DECL_CBUFFER` — with `addDescriptorSet` / `updateDescriptorSet` /
`cmdBindDescriptorSet` on the C++ side.

`01_Transformations` is the foundation's own answer to exactly this problem — many
objects, each with its own world matrix:

- `struct UniformBlock { ... mat4 mToWorldMat[MAX_PLANETS]; }` — one array, not one
  buffer per object;
- `Global.srt.h` declares it once at `PerFrame` frequency;
- `updateDescriptorSet` is called in a loop **at load time**, once per
  frame-in-flight (`01_Transformations.cpp:1233-1235`);
- the draw loop only calls `cmdBindDescriptorSet(cmd, gFrameIndex, ...)` once per
  frame and then draws.

**Item cap = 128.** Vulkan guarantees `maxUniformBufferRange` of at least 16 KiB.
128 matrices is 8 KiB, plus 64 bytes for the view-projection matrix — 8,256 bytes,
comfortably inside the guaranteed minimum on every conforming device including
low-end Android. This number exists to make overflow a defined outcome, not to
express a performance target.

**Alternatives considered**:

- *One descriptor-set update per draw.* Rejected: this is the single most
  expensive way to spend a frame in this API model, and the foundation's own
  sample deliberately avoids it.
- *`firstInstance` as the item index, with N separate draws.* Rejected as not
  portable: Direct3D 12's `SV_InstanceID` excludes `StartInstanceLocation` while
  Vulkan's `gl_InstanceIndex` includes `firstInstance`, so the same shader would
  read different rows on the two backends — precisely the class of silent
  cross-platform defect this feature exists to prevent.
- *Dynamic uniform-buffer offsets.* Rejected: the pinned `DescriptorData` surface
  exposes no per-bind dynamic offset, so it would require extending the backend
  adapter for a capability one instanced draw already provides.

**Consequence for the spec**: spec US1 acceptance scenario 2 was written as "two
separate draws are recorded". With this mechanism two items produce one draw with
an instance count of two. The testable property that matters — *each item is
positioned by its own recorded placement, and no placement originates in the
drawing code* (FR-011) — is unchanged. The scenario is corrected to describe that
property rather than the draw-call topology, which is not a contract and will
change again when items stop sharing one geometry.

---

## R3 — What `GraphicsRHI` must gain

The current contract cannot express R2. Four narrow additions, all engine-owned:

| Addition | Why |
|---|---|
| `BufferUsage::Uniform` | `BufferUsage` has only `Vertex` today. |
| `IGraphicsDevice::UpdateBuffer(BufferHandle, const void*, size)` | `CreateBuffer` accepts initial data only; nothing can rewrite a buffer per frame. |
| `ICommandList::BindConstantBuffer(BufferHandle)` | The scene constants must be bound before drawing. Named for what it is to the engine, not for the backend's descriptor-set machinery. |
| `ICommandList::Draw(vertexCount, firstVertex, instanceCount)` | `Draw` has no instance count. |

No descriptor, root-signature, or shader-resource-table concept enters the public
contract; `ForgeBackend` maps `BindConstantBuffer` onto its per-frame descriptor
set privately, which is what Constitution principle II requires.

---

## R4 — Where the per-frame transform settle step goes

**Decision**: `EngineRuntime` calls `World::UpdateTransforms()` as the last step of
the `DeferredRelease` phase, and the one-shot call in
`SandboxGameInstance::OnWorldOpening` (line 60) is removed.

Releasing an entity detaches its surviving children, which dirties their
transforms. Settling before the flush would therefore leave stale matrices for
exactly the entities that just changed. Settling inside `Extract` would make that
phase write, which the accepted lifecycle rule forbids and which is the property
a future render thread depends on.

`World::UpdateTransforms()` is engine-only in spirit but public in fact, and the
existing `WorldContext` friendship already routes `Tick` and the release flush.
The call is added there for consistency, not to `EngineRuntime` directly.

---

## R5 — Deriving a stable `objectId`

**Decision**: pack the identity's index and generation into the low and high 32
bits of a `std::uint64_t`. The world tag is dropped: a snapshot never spans two
Worlds, so the tag adds no discrimination inside one frame.

The value is opaque by contract. Nothing may resolve it back to an `EntityId`;
it exists for stable ordering and for naming an item in diagnostics. The packing
lives inside `World`: under the accepted B4 seam no caller outside `World`
produces the value, so no public packing function exists.

---

## R6 — Snapshot ownership and reuse

**Decision**: `EngineRuntime` owns one `RenderScene` for the whole session.
`RenderSceneBuilder::Begin()` calls `clear()` on the item vector, which keeps
capacity, so after the first few frames a steady-state frame allocates nothing.
Capacity is reserved to the item cap at session initialize, which makes even the
first frame allocation-free and makes the cap's memory cost explicit and paid
once (8 KiB of items).

The builder holds a reference to the scene, not a copy, and is constructed on the
stack for one `Extract` phase. It cannot outlive the phase because nothing hands
it out.

---

## R7 — Build and gate wiring

Two static-library targets, `RenderCore` and `Renderer`, plus two test
executables, in both authored manifests (`Scripts/Build/Windows/JetEngineBuild.psd1`
and the Android CMake generator). `RenderCore` receives the foundation math
include capability (`UsesFoundationMath=$true`); neither receives the Forge
graphics include root — only `ForgeBackend` has that.

`Tests/Architecture/verify-world-vocabulary.ps1` currently hardcodes a single
scan root. It gains a list of roots — `World`, `RenderCore`, `Renderer` — so the
camera ban ADR-0009 states for the new modules is mechanical. The script's
fixture self-test is unaffected because fixtures are passed by explicit path.

---

## Open risks carried into implementation

1. **FSL matrix multiplication order** is not pinned by any existing JetEngine
   test — the current triangle shader does no transformation at all. The first
   shader change must assert the composed result against a CPU-computed
   expectation, or an inverted multiply will look plausible and be wrong.
2. **The two Android verification obligations inherited from feature 005** remain
   hardware-blocked. Any leg that cannot run on ARM silicon is recorded as
   deferred in this feature's closure, never reported as passed.
