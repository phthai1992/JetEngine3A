# Renderer

SceneRenderer consumes a same-frame immutable RenderScene. It depends on
RenderCore, GraphicsRHI and Core; it never traverses World or project objects.
There is no built-in sample geometry, project shader selection or semantic
inference. Missing content clears the target and reports loading explicitly.

RenderCore's GpuContentStore owns scoped asset demands and mesh/material/texture
residency. CPU Ready payloads are copied through bounded upload tickets; draws
start only after real GPU completion publishes Resident. Material shader keys
must resolve to generated declared recipes with a matching layout/version.

The complete snapshot is grouped by declared mesh/material bindings. Each
128-item upload batch receives independent uniform storage and binding sets.
The renderer composes projection * view and copies world matrices in order,
then issues indexed instanced draws. Scene population is not capped at 128.
Capacity or invalid recording rejects the frame rather than drawing a partial
snapshot. The native backend pins every referenced resource for actual use.

Initialize/LoadSurface/UnloadSurface/Render/Shutdown retain explicit ownership.
Surface unload retires pipelines; session content can survive surface recreation.
World scope replacement releases old demands and resources; session shutdown
releases renderer/cache ownership before Asset and graphics-device destruction.
EngineRuntime confirms completion before surface teardown; an inconclusive wait
retains resources and fails closed. Streaming resource release uses retirement,
without steady-state WaitIdle.

Reverse-Z remains an engine convention: clear depth 0 and the backend's matching
comparison. SceneRenderer enables depth test/write and borrows frame attachments.
SceneRendererTests cover declared indexed content, matrix composition, 129 items
split 128+1, loading/empty frames, stale leases and exactly-once shutdown release.
Native production tests additionally exercise both games and real fences.

ADR-0024 adds a bounded read-only technical observation cache (64 tuples plus a
rejection witness, at most32KiB with GpuContentStore feedback). An observation
is qualified by scene/content identity, device epoch, surface generation and
frame. Ready requires residency, declared pipeline/bindings and submission
preparation. Surface loss invalidates display feedback; a draw total alone is
not Ready or a visual capture. Queries perform no Ensure/poll/IO and introduce
no Runtime/Framework dependency. Existing GPU ownership pins and real-fence
retirement remain in their original resource-lifetime role.
<!-- module-contract-v1 -->
## Module ownership

Renderer owns draw submission from extracted values and declared content/bindings; it never traverses World storage.

## Module contract

The owning [contract source](Public/SceneRenderer.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Stale surface leases reject before recording. Device-epoch mismatch is Cancelled; invalid content is DataInvalid; capacity pressure does not truncate a scene.

## Module compatibility

The two-argument Render call remains source-compatible through an optional residency pin. Initial publication/consumption stays on the owner thread; no render thread is enabled. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md).

## Leased packet consumption (ADR0022)

PinFrame pre-admits bounded distinct content references and returns a RenderCore
residency pin. Render accepts that optional pin without changing legacy two-argument
call sites. The cache uses its own technical demand scope; old World closure does
not invalidate a leased frame. Switching scenes drops the renderer's cache owner
but does not forcibly close a cache held by a packet. Binding/constant/pipeline
submission refs continue through the backend's actual GPU fences. An epoch mismatch
is Cancelled before recording. This contribution enables no render thread.

## Feature012 unique residency owner and packet pins

SceneRenderer uniquely owns the RenderCore compatibility residency service and
borrows its one uniquely owned store while qualified claims or explicit packet
pins keep the referenced entries valid. PinFrame produces a move-only lower-owned ContentPin; Render consumes a
qualified borrowed token with copied scene values. Changing scope releases only
current claims/renderer pins, preserving held packets. Shutdown can retire stores
while external packet pins remain, but the renderer/service object must outlive
those borrows; reinitialization refuses outstanding pins. Native destruction still
uses the existing GraphicsRHI recording/upload/fence tracker.

No native Level/World handle, gameplay provider or simulation traversal enters
render packets or this module. Per-Level claim validation, typed sharing and bounded reclamation are implemented. Current-thread render consumption
and the same frame/surface validation contract are preserved.

## Level-scoped resource publication

RenderItem carries its exact lower AssetScope alongside copied render values.
EngineRuntime configures a bounded scope table on RenderSceneBuilder; World emits
technical scope ordinals while extracting, without depending directly on Asset.
PinFrame preflights at most 64 distinct scope/tuple pairs, reconciles current
claims and pins precisely those entries. Render consumes an immutable pin even
when its original gameplay scope has closed. Submit records actual device serials;
CPU lease return alone is never treated as GPU completion.

Unused pipeline/binding groups retire instead of accumulating with historical
visits. At most 64 feedback records plus one explicit rejection witness are kept;
queries validate live scope membership and tuple/device/surface generations.
Surface reload invalidates display Ready until compatible submission resumes.
TrimContent explicitly reclaims unclaimed cache entries after pin/fence drain.
