# 0015: Separate GPU retirement from CPU handles and declare shader bindings

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner; GraphicsRHI, ForgeBackend, RenderCore, Renderer, EngineRuntime, Windows and Android build/test owner scopes
- Scope: GPU resource lifetime, submission leases, initial mesh/material RHI capabilities, and backend-independent shader binding descriptions
- Supersedes: the scene-constant-only binding restriction of [ADR-0009](0009-render-scene-boundary.md); no change to [ADR-0010](0010-depth-buffer-reverse-z.md)'s reverse-Z convention
- Superseded by: None

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.
- Result mapping is specified by the approved follow-up clarification [Error outcomes EO1](../../../specs/010-architecture-remediation/contracts/error-outcomes.md); no runtime enum/API is implemented here.

## Context

[Review R01, R07 and R08](../Reviews/2026-10-31-aaa-architecture-review.md) identify immediate pipeline destruction before a GPU wait, a backend hard-coded to `SceneSrt`, and the scene's 128-item upload cap. The immediate ordering defect can be corrected under existing contracts: complete the GPU wait before renderer resources are destroyed on unload. That repair is independent of this proposal and must not wait for a streaming redesign.

Content loading then requires a different capability: stop accepting new references to a GPU resource while previously submitted GPU work still uses its native allocation. The present RHI defines no submission retirement or general resource-binding contract. PC D3D12 and Android Vulkan must implement equivalent semantics; shader layouts and device limits differ.

## Decision drivers

- Preserve native GPU types exclusively inside ForgeBackend and preserve renderer independence from World.
- Make resource retirement correct under GPU backlog, cancelled loads, surface recreation and device reset.
- Support the actual first consumers: the existing scene-constant path and an indexed mesh with texture material; implement both before extracting general binding machinery.
- Keep the first surface small; no complete Forge wrapper, render graph or asynchronous-compute scheduler.

## Considered options

1. Wait for the whole device on every resource destruction; retain one fixed scene layout.
2. **Invalidate CPU handles immediately, retire native resources after their last use, and declare bounded binding layouts.**
3. Expose native descriptors/fences to Renderer and the game.
4. Adopt a full render graph and multi-queue scheduler before the first content consumer exists.

## Decision

Choose option 2, conditional on acceptance. No production implementation of the changed public contracts is authorized while this ADR is Proposed.

### Ownership and dependency direction

`Renderer -> RenderCore/GraphicsRHI`; `ForgeBackend -> GraphicsRHI/Core`; `EngineRuntime -> Renderer/GraphicsRHI`. Only Launcher composes a concrete device. RHI and RenderCore do not depend on ForgeBackend; neither RHI nor ForgeBackend owns game asset policy. RenderCore owns shader/material layout descriptions; ForgeBackend translates engine-owned descriptions.

The device owns native allocations, submission tracking and retirement queues. Callers own resource handles and request release; recorded/submitted work holds device-internal usage records. These records are explicit device bookkeeping, not shared ownership pointers or objects in ObjectRuntime. Every upload/completion ticket includes the device epoch; tickets from a reset device are rejected before handle resolution. The device epoch is supplied by the composition root and is not persisted as asset identity.

### Frame acquisition and retirement

1. `AcquireFrame` grants one recording lease with device epoch and surface generation. A second acquire while a lease is open is rejected; skipped/failed acquire grants no lease.
2. Recording retains native usage records for buffers, textures, samplers, pipelines and binding sets. Destroy invalidates the public handle for future recording immediately. Already recorded work remains valid through its retained usage records.
3. Successful submit transfers recording references to a monotonically increasing submission serial in that device epoch. Backend completion is mapped to that serial using its real fence primitives. Serial exhaustion terminates the epoch rather than wrapping.
4. A native allocation is freed only when no open recording references it and every submission using it has completed. Removing a shader or descriptor allocation follows the same rule as its pipeline/resource.
5. Discard releases unsubmitted recording references, invalidates the lease and correctly resolves an acquired swapchain image/semaphore obligation. Backend-specific cleanup may submit a transition/cleanup command and present a cleanup frame when the native acquire protocol requires it; this is reported as a discarded application frame, never as successful game presentation. It must not invent a completion serial for unsubmitted work.
6. Failed submit does not transfer ownership unless the backend confirms submission. An ambiguous or device-lost result enters device-failure teardown; it never reports successful retirement on an unobserved fence.
7. Surface unload stops new acquire, resolves/discards an open lease, waits for submitted work using the old surface, then retires its colour/depth targets and pipelines. Zero extent remains a skipped surface. Shutdown drains healthy queues before destroying device state; device-loss cleanup follows native API lifetime rules without waiting forever on a lost fence.

The initial backend keeps its existing graphics queue. Copy/upload work may use that same queue. A later multi-queue design needs a new ADR with cross-queue dependencies; this ADR does not imply async compute or transfer-queue support.

### Initial resource and binding vocabulary

The first extension covers indexed vertex buffers, immutable 2D sampled textures with explicit mip descriptions, samplers, uniform buffers, binding layouts/sets and indexed draws. It adds engine-owned upload tickets and completion status. Offscreen colour/depth targets use explicit format/extent descriptors when the material consumer needs them; unrelated resource types remain outside scope.

A binding layout declares group, binding index, resource kind, count and shader-stage visibility. Initial kinds are uniform buffer, sampled 2D texture and sampler; unsupported counts/formats return a named unsupported-capability result. A pipeline references its compatible binding layout and shader variant metadata. Vertex attributes declare semantic/location/format explicitly; a nonzero location no longer automatically means colour.

Shader build inputs supply binding metadata consistent with the compiled shader. Pipeline creation validates compatibility before draw. The backend must not contain `SceneSrt`, `gSceneConstants`, a project shader name, or a renderer-specific payload definition. Native SRT/descriptor/root-signature translation stays private; a development mismatch fails with a diagnostic rather than silently binding a previous resource.

Capabilities query supported formats, alignment, uniform/upload limits and required binding support on both platforms. The initial common path uses the intersection needed by the two consumers; a capability mismatch fails startup/load clearly or selects a declared material variant. It never silently drops geometry.

### Upload limits and scene representation

Keep resource residency and scene population separate. Uniform-buffer capacity determines upload batch size, not `RenderScene` population. More than 128 drawables are split into supported batches; missing or loading resources produce an explicit placeholder/skip diagnostic under the material policy. This does not yet introduce persistent render proxies or a render thread. The existing same-frame snapshot remains in force until a separate frame-handoff ADR is accepted.

## Rationale

Whole-device waits are appropriate for bounded surface teardown but would serialize streaming. Native pointers would defeat containment. Explicit retirement and small binding descriptions remove the current demo-specific restriction without requiring a general render graph before there are passes to schedule.

## Consequences

### Positive

- Safe release is centralized at the owning device and can be tested with delayed completion.
- Two distinct shader layouts can work without editing backend translation for each material.
- PC and Android obey the same lifetime contract while using native synchronization privately.

### Negative

- Every recorder/backend/test double needs resource-use tracking and explicit failure paths.
- Memory can remain resident after CPU invalidation; budgets must include pending retirement.
- Shader metadata and binding descriptions become a compatibility surface that must be versioned together.

### Migration and removal

First land the contract-preserving R01 ordering repair and its regression test. After this ADR is accepted, synchronize module contracts and add retirement tracking before adding content streaming. Migrate the existing scene-constant consumer and its test doubles, then implement indexed textured content as the second consumer. Remove fixed `SceneSrt` and the scene upload cap only after both pass on both platforms. Do not combine World storage changes with backend changes in one task.

Rollback before streaming can restore the synchronous resource API after draining the device and rebuilding all callers. Once cooked shader-layout metadata ships, removal requires recooking affected content and a superseding ADR; never read old metadata with a new incompatible layout.

### Follow-up work

- [ ] Record affected-owner acceptance and update architecture/module contracts before dependent implementation.
- [ ] Add native-use retirement, acquire/submit/discard state tests and binding compatibility tests.
- [ ] Migrate current scene constants, then indexed mesh/material content; remove backend demo payloads.
- [ ] Establish pending-retirement memory and upload-stall counters in the owning device.

## Validation

Headless tests hold a resource in an unsubmitted lease, submit it behind an incomplete fence, invalidate its CPU handle, and verify native release only after both obligations end. Cover discard, failed submit, wrap/epoch change, late upload completion, stale surface leases, partial allocation and shutdown. Both layout consumers must reject invalid bindings. A 129-plus-item scene must render without loss caused by upload limits.

MSVC Debug/Release/Automation builds and tests, Android NDK arm64 Debug/Release native builds and package inspection are mandatory. Run D3D12/Vulkan validation where available on PC and native ARM64 Android hardware, with backlog during repeated surface recreation, resource unload and device reset. Record actual validation availability and outcome; an unavailable device leaves acceptance open, not passed.

## Revisit conditions

- Async compute, a transfer queue, bindless descriptors, multiple frames of render-thread lag, or a render graph becomes an implemented consumer requirement.
- Retirement memory or upload stalls exceed the device-tier budget.
- A material requires binding kinds outside the initial contract.

## References

- [Constitution](../../../.specify/memory/constitution.md), principles II, IV, V, VI and VII.
- [ADR-0009](0009-render-scene-boundary.md), [ADR-0010](0010-depth-buffer-reverse-z.md), [runtime layers](../09-runtime-layers.md).
- [RHI device contract](../../../Engine/Source/Runtime/GraphicsRHI/Public/IGraphicsDevice.h), [backend implementation](../../../Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp).
- [Proposed cooked-content design](0016-versioned-cooked-assets-and-async-residency.md).
