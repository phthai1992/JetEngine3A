# ForgeBackend

Android Release retains `ENABLE_GRAPHICS_RUNTIME_CHECK` consistently in the
foundation and its private consumers. At the pinned revision the unknown-GPU
fallback to the declared default preset is inside that gate; turning it off
returns NONE even though gpu.data declares Low. This keeps the actual native
checks/fallback, rather than forcing GPU support or changing a device preset.
Release still excludes JetEngine's Debug-only present/lifecycle diagnostics.
Real MuMu rendering/surface acceptance remains separate from this build repair.

- Status: implemented D3D12/Vulkan native presentation and typed content producer; final P1 matrix remains open
- Layer: Engine
- Owns: private translation between GraphicsRHI contracts and The Forge
- Allowed dependencies: `Core`, `GraphicsRHI`, `Engine/Foundation/TheForge`
- Forbidden dependencies: Framework and Projects

This is the graphics module permitted to include The Forge headers directly. No
The Forge type may appear in its public contract. `ForgeGraphicsDevice` owns the
renderer, queue, swapchain and frame submission; `ForgeCommandList` translates
engine commands; `ForgeResourceRegistry` keeps opaque, generation-checked handles.
Screenshot capture is an Automation-only compile path and is absent from Release.

The device is created and initialized without a presentation window. The private
Launcher host later calls the ForgeBackend module-level bind/clear adapter using a
copied `std::uintptr_t`; the public module header never exposes `HWND`,
`ANativeWindow`, foundation `WindowHandle`, or Vulkan types. ForgeBackend validates
that the supplied `IGraphicsDevice` is its own implementation.

Binding follows `Unbound -> Bound -> SurfaceLoaded -> Bound -> Unbound`. The
platform owns the window; ForgeBackend borrows it without acquiring or destroying
it. Swapchain and every window-dependent resource must be removed before clear.
Zero/double bind, load while unbound, bind/clear while loaded, backend mismatch,
and wrong-thread calls fail without changing committed state. Repeated clear while
already unbound is an idempotent cleanup no-op.

Create, initialize, bind, load, frame work, unload, clear, and destruction are
affine to the same runtime/graphics owner thread in validation builds. Windows
converts the scalar to `HWND`; Android converts it to `ANativeWindow*`, only in
`Private/ForgeGraphicsDevice.cpp` under platform compile guards.

## Accepted target and implementation status

The target tracks recording/submitted uses to real completion and translates generic binding metadata without scene-specific payload policy. Native allocations survive pending usage; early release or steady-state global waits are not valid substitutes. This sync changes no backend code.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

Retirement implementation slice: the root supplies a nonzero device epoch;
fixed registry metadata associates native buffers/pipelines/shaders with usage
records. Bind commands retain recording uses, CPU destroy invalidates future
resolution, and native release waits for confirmed matching fence serials.
Buffers reserve native allocation requirements before dedicated allocation,
including both per-frame uniform instances. The query is the exact pinned
graphics implementation's getBufferSizeAlign; no public native API or foundation
source change is introduced. Driver-private pipeline/descriptor storage remains
part of device runtime memory, with bounded object metadata, rather than being
misreported as a measured buffer allocation.

NativeGpuQueue checks Vulkan results and D3D12 signal/wait results directly:
the upstream void queue functions cannot certify transfer/completion. Acquire
waits the ring slot BEFORE reusing its acquire semaphore. Vulkan present
semaphores belong to swapchain images, not rendering fences. Discard replaces
unsubmitted commands with an actual cleanup submit/present and reports no game
presentation. Unknown submit failure retains storage; native loss permits only
failure teardown, without advancing completion or publishing upload success.
Android presentation uses checked native Vulkan presentation; the prior Swappy
Debug-only bypass is no longer the production frame submission path.

Real native probes cover acquired-image discard, retained storage behind a
pending fence, split asynchronous upload and exact allocation recovery. Pure
registry tests remain separate from native evidence. Fixed metadata is reported
inside the total CPU content allowance; the final artifact matrix remains open.

Opt-in development probe: JETENGINE_GPU_PROBE=1 on Windows or
`debug.jetengine.gpu_probe=1` on Android Debug. It checks real acquired-image
discard and allocation retention behind a native pending fence. D3D12 uses a
CPU-signaled fence for a queued GPU wait; Vulkan uses a host-signaled event in
the command buffer. A scope guard always releases the gate before teardown;
only completed native work permits destroying the gate. The before-present
observation avoids blocking presentation while the gate is held. No gate,
property or probe marker is compiled into Android Release.

Descriptor/layout groundwork additionally retains native-owner references until
the owning pipeline or immutable set is physically reclaimed. Public CPU handles
remain invalidated independently. Typed lookup rejects resource-kind confusion;
Uploading resources cannot be recorded for draw. Layout/shader ABI checks use
engine descriptions and reject duplicate/missing/foreign/mismatching values
before native operations. These helpers do not advertise unimplemented content
capabilities. Upload CPU copy blocks use pre-admitted native page reservations;
the GPU reads separate staging allocations. The development gate has a 100ms
watchdog and serialized signaling, so a blocking driver cannot leave it held.

The private upload service now owns two persistent staging slots and separate
command/fence pools on the SAME graphics queue. Accepted work copies source
bytes into page-reserved CPU storage before returning, splits buffers/texture
rows to the per-frame cap (including native alignment), and publishes GPU
residency only after the final confirmed submission fence. Upload-only submits
need no binary semaphore. Surface loss pauses admission; healthy teardown waits
and cancellation retains submission-pinned native storage. Completed/cancelled
upload tickets require explicit ReleaseUpload; pending release is rejected.

CPU allowances are disjoint: Launcher reserves 88MiB PC / 32MiB Android for
64/16MiB upload copies, 16/8MiB mapped staging and up to8MiB native bookkeeping,
then gives typed content only the remainder after host IO reservations. This
subdivision stays inside the unchanged P1 profile; it is not a larger pool.
The native upload probe transfers a buffer larger than one frame allowance plus
a row-aligned RGBA texture, requires Pending after the partial frame, final
real-fence residency and exact allocation recovery. Shader/binding consumers
are now exercised by the two production projects. These probes remain independent
of visual content acceptance.

Android swapchain requests read the borrowed ANativeWindow's current drawable
size. Host settings can lag after orientation or same-process session recreation;
using them produced a portrait buffer scaled into landscape on MuMu. The returned
RHI surface uses actual swapchain image dimensions for projection/depth/viewport.
Both projects remain on the same unchanged upstream graphics implementation.

<!-- module-contract-v1 -->
## Module ownership

ForgeBackend owns private translation to pinned upstream graphics and actual native completion/retirement.

## Module contract

The owning [contract source](Public/ForgeGraphicsDevice.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Native failures never imply fence completion. Unsupported features and admission pressure propagate typed results; ambiguous submission retains resources conservatively.

## Module compatibility

Upstream7443530ef7e888771f307de74b7872becfd64450 stays unmodified. Backend pointers and native types remain private and are never serialized as AssetId. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md).

## T098 private GPU timestamp producer

Opt-in profiling uses upstream query pools per command-ring slot, without changing
The Forge or public RHI contracts. Begin/end/resolve bracket the application GPU
commands. Query data is read only after that slot's fence succeeds, and only a
confirmed application submission marks it pending; discard does not create a
sample. Capability/frequency/validity checks reject unsupported data. Query pools
are released after shutdown waits and before renderer destruction. Ten-second
fixed histograms emit actual GPU execution intervals separately from CPU/present
wall time. Timing buckets are conservative0.5 ms upper bounds; tail is explicit.
