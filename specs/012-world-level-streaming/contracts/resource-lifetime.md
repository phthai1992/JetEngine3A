# Contract: Level Demands, Residency and Packet Retirement

- Status: Accepted ADR-0025 target (2026-11-03); corresponding implementation/evidence tasks remain pending
- Owner: Asset/RenderCore/Renderer and EngineRuntime composition owners
- Related: [research R9/R10](../research.md), [runtime](runtime-integration.md),
  [ADR-0015](../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md),
  [ADR-0022](../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md)

## R1 - CPU ownership

EngineRuntime opens one admitted scope per preparing/resident Level. SceneFramework
receives call-borrowed AssetAccess, retains demand handles and uniquely owned plan
data, and uses freshly issued access for each advance. Objects do not own demands.
Asset's existing coalescing by catalog entry shares encoded payloads across scopes;
closing A drops A's demands but cannot cancel data still demanded by B.

The Level scope owns definition/config dependencies; technical upload work may
retain explicitly charged service-owned demands until upload or cancellation is
acknowledged. There is no silently substituted World-lifetime scope that keeps
all historically visited content forever. Worker captures/queues and original
payload allocations remain charged until acknowledgement, never freed by intent.

Stop new requests before logical close, suppress late delivery by full token/scope
validation, release all Level demands after their callers stop borrowing bytes,
then close the scope through acknowledgement. A pending/cancelling scope consumes
the same admission budget as live work. World/session shutdown drains all such
owners before Asset service/host destruction.

## R2 - Explicit shared GPU residency

Use a uniquely owned RenderCore residency service, with typed resource keys
(AssetId, ContentKey, resource kind, device epoch) and separate mesh/material tuple
bindings. Level residency claims are bounded records keyed by scoped demand and
tuple; packet/submission pins are independent lower-layer value tokens. No new
shared_ptr/weak_ptr or general reference-count ownership API is introduced.

An Ensure request must validate the caller's live scoped claim. A shared mesh or
texture is uploaded once per compatible technical key/epoch; different material
bindings do not force duplicate mesh storage. Claim removal from A cannot invalidate
B or a packet. Last unused resource retirement invalidates CPU lookup, then waits
for admitted captures/recording leases/submission fence serials before native free.

Keep <=64 live/retiring tuple slots; a retiring slot's bytes and generation remain
reserved until eligible for reuse. Unclaimed cache entries may remain only within
the same bounded pool and be evicted before admission fails for a new tuple. Pure
historical high-water visitation is not a lifetime quota. Preserve first-class
backpressure/CapacityExceeded; never silently omit drawables to stay below a cap.

Current code's whole-store shared_ptr pins and caller-scope override must migrate
to this explicit contract in a coordinated same-source rebuild. Retaining that
implementation is not evidence that per-entry/Level retirement already works.
Do not free old resources during migration until every old packet/fence obligation
has drained. Preserve Legacy/PlayObjects observable behavior through adapters.

## R3 - Rendering and observations

World extraction only emits entities whose Level is Active/published and visible
and whose own drawable flag is true. It still produces render values, not Level
objects or resolveable entity pointers. Level visibility is an additional gate,
not a rewrite of member visibility/update state.

One RenderScene AssetScope cannot represent all Level users. During packet build,
resolve/pin the exact emitted lower-layer resources into the existing three leased
packet slots. Packets carry copied draw data, surface/device stamps and explicit
pin tokens; not World/Level handles, providers or gameplay pointers. Submit extends
the needed obligations to actual GPU completion. Discard/cancel releases only its
recording obligations. Packet CPU lease release is not proof of GPU completion.

Visual lookup validates live Level scope/claim plus content/device/surface and then
reads the shared technical observation. Store at most 64 feedback records plus
one fixed rejection witness within the existing 32 KiB observation allowance;
shared claim membership is checked against bounded ledger metadata rather than
duplicating a feedback record for every Level. Eviction/epoch changes cannot make
an old claim appear Ready for a replacement entry. Hidden or removed objects have
no draws even if a shared resource remains physically Ready for other users.

Surface recreation invalidates display qualification and rebuilds presentation
resources without re-instantiating Levels. Full session reset invalidates all old
logical scopes/domains and drains according to existing native host contracts.

## R4 - Budget accounting

All new counters are aggregates, with checked arithmetic and reservation-before-
allocation. Existing PlayLimits remain 2048 objects/pending, 4096 commands,
128 types, 4 MiB Framework metadata, 8 MiB requested native object bytes and
64 KiB/object. Level/request/binding/claim metadata fits existing reservations;
no duplicated arena or allowance per Level. All 16 Level slots share those caps.

Keep existing Asset 32 scopes, 64 catalog/request nodes, 1024 demands and two
shader records. Retained preparation/plan owners, including activation-held plans
and cancelling work until actual storage release, are limited to four;
64 operation records include active/cancelling records and terminal history.
Partial activation and retiring native objects consume object reservations until
actual release. Terminal history can be evicted; unresolved work cannot.

The uniquely source-owned plan/config/boot pool is 4 MiB total. Reserve it from
the existing remaining asset/preparation CPU allowance through a lower-owned
application-source resource-requirements value; legacy sources request zero.
Current Launcher reservations leave PC/Android Asset 160/60 MiB minus byte-source
metadata. The new mode leaves 156/56 MiB minus metadata for Asset and uses the
remaining 4 MiB for plans. Do not add a second pool above the 256/96 MiB CPU asset
profile. Encoded/captured Asset work stays inside Asset's reduced allowance.

GPU total stays PC/Android 256/128 MiB, retiring subset 64/32 MiB, IO 8/4 MiB and
uploads/frame 8/4 MiB. Preserve three 8 MiB packet slots within current renderer
reservations. Include allocator alignment/native reservation and unresolved work;
requested object bytes and other process/OS allocations are reported separately.
Changing these defaults requires a reviewed resource-profile revision, not a test
that silently inflates limits. Admission can reject below nominal slot counts if
another applicable resource cap is already consumed.

All decoder output/scratch uses the source pool's PlanDecodeContext reservation
protocol, including alignment/block overhead. Configuration destructors run before
blocks return; failed/throwing decoders unwind partial reservations. Construction
borrows config for one call and copies state; it cannot transfer arena-backed
storage into an object. Test a tiny encoded config whose decoded native expansion
exceeds the budget: reject before gameplay construction and leave no reservations.

## R5 - Reclamation evidence

Prove A/B sharing, pending upload cancellation, held CPU packet leases, submitted
incomplete real GPU fences, scope cancellation acknowledgement and surface/device
epoch invalidation. A Level may become Unloaded after its native/CPU ownership and
claims end while shared/retiring GPU data remains service-owned and budget-charged.
No lower service may retain a native Level handle just to wait for a fence.

Stress >=100 cycles and >64 historical tuple combinations while <=64 are live/
retiring and the package catalog remains <=64 assets. For example, combinations of
a bounded mesh/material set expose append-only tuple growth without requiring an
impossible >64-asset package. After all clients and fences drain, reclaim unused
retired entries to a fixture-defined warm set: after explicit final cache trim and
all obligations drain, only tuples/resources still claimed by persistent Common
may remain; the fixture declares their exact expected counts/bytes. Without trim,
an unclaimed warm cache is allowed only within the 64-entry/current byte caps and
must demonstrate successful reuse for the next distinct tuple. Measure current/peak plan,
native, CPU/GPU, retiring, request/scope and packet obligations. A fixed repeated
tuple test alone does not satisfy the streaming reclamation requirement.
