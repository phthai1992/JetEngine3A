# ADR-0022: Publish bounded frame packets with leases

Status: Accepted (2026-11-01).

Approver: repository owner / current task requester.
Approval evidence: "Duyệt cả ADR0021–0023" in this chat, approving the concrete
64-record/0-2-worker executor, three leased packets/24 MiB publication bound,
and bounded diagnostic retention/export proposals. This accepts the decision;
implementation and native/race/lifecycle/memory acceptance remain separate.


## Decision

EngineRuntime owns three packet slots per session. A packet contains copied
RenderScene items/views, session/world/frame identity and RenderCore-owned
resource pin tokens. It contains no World pointer or backend type. Renderer
borrows an immutable packet through a move-only lease, released explicitly after
record/submit or discard. Resource pins survive CPU lease release until actual
GPU fence completion under ADR0015. A surface/device epoch mismatch discards
recording and releases pins through the existing retirement path.

States are Free -> Building -> Published -> Leased -> Free. Only the owner
builds/publishes; only a successful acquire creates a lease. Publication uses
release/acquire synchronization. A slot cannot be overwritten while published
or leased. No second consumer or view may retain a pointer after lease release.
All views for a frame share one packet and pin set.

Reserve at most 8 MiB per packet, 24 MiB total CPU packet storage, with checked
item/view size arithmetic and explicit CapacityExceeded before publication.
This is additional to existing asset pools and must fit the process budget.
At saturation skip publication with a counted Backpressure outcome; simulation
continues and the previous presented frame may remain visible. Do not overwrite,
block indefinitely, or silently truncate items. Render-thread enablement is a
separate measured rollout within this accepted contract; initial use stays on
the current thread. Shutdown stops publication, cancels unleased packets, joins
the consumer, returns every lease, then drains actual GPU references.

## Verification and tradeoff

Force a slow consumer through all three slots, out-of-order release, exception/
error discard, World replacement, surface loss and device reset. Assert immutable
contents, exact resource pin counts, bounded bytes and no early native release
on Windows/Android. Record packet age, missed publications and p95/p99. Three
slots permit latency growth; no FPS/latency improvement is assumed. Keeping the
current same-frame snapshot is the fallback if copying/latency costs dominate.

## Implementation contribution (2026-11-01)

The accepted scope is implemented in feature010 with source/native/retention
oracles recorded in [P2 contribution evidence](../../../specs/010-architecture-remediation/p2-policy-implementation.md).
This is not full P2/T098 acceptance. The remaining full-device/frame/thermal and
sanitizer limits are explicit; initial current-thread/worker0 defaults remain.
