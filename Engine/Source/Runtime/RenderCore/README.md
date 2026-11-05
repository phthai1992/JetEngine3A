# RenderCore

RenderCore owns immutable RenderScene/RenderItem/RenderView values, their sole
writer RenderSceneBuilder, checked view/projection math and GpuContentStore.
Dependencies are Core, Asset and GraphicsRHI. World, projects and gameplay
vocabulary are forbidden. Render content carries opaque AssetIds and a scope
value; no World pointer or resolvable EntityId crosses the snapshot boundary.

EngineRuntime owns/refills the snapshot each frame. Begin clears without losing
capacity. The snapshot has no population cap; allocation failure rejects the
whole frame. kUploadBatchItems is 128, sized for the common uniform block, and
Renderer splits all items into independent batches. kMaxItems is a predecessor
source spelling for that batch size, not a maximum scene population.

GpuContentStore manages bounded CPU demands and device-epoch GPU usage records.
It distinguishes CPU Ready, upload Pending and fence-confirmed Resident. Shader
keys resolve against generated recipes through the open asset scope; layout,
version, variant and resource bindings are declared. Scope replacement cancels
pending work and releases ownership. Backend retirement retains actual submitted
resources; no World pointer is retained by IO or GPU workers.

TryMakeViewFromWorld and TryMakePerspective implement NV1: unchanged output and
recoverable InvalidArgument on failure, binary64 affine conditioning with
rcond > 2^-17, finite 0 < FOV < pi, positive aspect and 0 < near < far. Reverse-Z
maps near to depth 1 and far to 0. EngineRuntime skips an invalid viewpoint;
ordinary zero-scale entities remain legal. Identical scalar convention/oracle
tests compile under Windows SSE and Android ARM64 NEON.

See ADR0009, ADR0010, ADR0016 and feature010 contracts/resource profile. Runtime
layers place these render responsibilities in Engine, independently of World
storage and gameplay policy.
<!-- module-contract-v1 -->
## Module ownership

RenderCore owns value render data, view mathematics and GPU residency pins independent of a World pointer.

## Module contract

The owning [contract source](Public/GpuContentStore.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Invalid/singular views reject under NV1. Unsupported uploads, capacity pressure and epoch mismatch are explicit results; loading does not imply residency.

## Module compatibility

InitializeLifetime creates a technical Asset scope held by residency pins. It is separate from a closing game World scope and must drain before Asset/device destruction. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md).

## Publication residency ownership (ADR0022)

GpuContentStore::InitializeLifetime creates a technical Asset scope separate from
World demand. Renderer/packet pins share the cache. Closing a World cannot revoke
these scoped CPU requests or invalidate a leased packet's geometry/material uploads.
The last owner closes that scope and invalidates its GPU handles on the owner
thread; ADR0015 actual-fence retirement still controls physical destruction.
Pins must return before the Asset service and graphics device are destroyed.
RenderScene itself stays value data with no World or backend pointer.

## Feature012 explicit content obligations

ContentPinLedger is a fixed service-owned 64-entry claim/recording/submission
ledger with nonreused domains, checked generations, saturation/backpressure and
fence-qualified retirement. Claims are inert values; ContentPin is a move-only
owner-thread recording obligation borrowing its service. Service lifetime must
outlast every pin. It contains no World/Level/provider identity or reference
count ownership API. A packet returned on another thread is collected by its
owner before pin destruction.

GpuContentStorePool now uniquely owns one bounded residency service. Mesh,
material and texture resources use separate AssetId/ContentKey/kind/device-epoch
records; draw tuples reference these records. Qualified live Asset scopes own
claims. Captured packets pin the exact tuple entries and generations they emit,
with up to 64 entries in one move-only token. Submitted serials extend those
obligations through observed graphics completion.

The caller scope is validated before admission; a separate explicit technical
upload scope owns copied CPU/upload work. Closing one Level drops only its claims.
Other claims, packet leases and incomplete submitted serials retain resources.
Cancelling uploads/IO remain charged through acknowledgement. Collect prunes
expired scopes, Reconcile removes no-longer-emitted claims, and Trim reclaims
unclaimed entries after all obligations. Reusable slots and typed de-duplication
prevent historical tuple visits from becoming a lifetime quota. Device epochs,
nonreused tuple generations and scope membership qualify observations.

All entry/claim/pin/resource arrays stay bounded at 64; service metadata fits its
existing reservation. World and native Level handles do not enter these records.
