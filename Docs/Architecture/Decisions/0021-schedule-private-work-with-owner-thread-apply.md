# ADR-0021: Schedule private preparation with owner-thread apply

Status: Accepted (2026-11-01).

Approver: repository owner / current task requester.
Approval evidence: "Duyệt cả ADR0021–0023" in this chat, approving the concrete
64-record/0-2-worker executor, three leased packets/24 MiB publication bound,
and bounded diagnostic retention/export proposals. This accepts the decision;
implementation and native/race/lifecycle/memory acceptance remain separate.


## Context

Feature010 T090 has two actual consumers: Asset validates admitted cooked bytes
and dependencies into a temporary payload view before Pump publishes Ready;
World settles transforms and selects drawable slot indices on the owner thread.
Neither consumer currently dispatches jobs. Generic ECS and gameplay scheduling
remain outside this decision.

## Decision

EngineRuntime owns a session-scoped bounded executor with configurable 0, 1 or 2
workers and at most 64 admitted work records. Zero workers executes the same
records sequentially. No module dependency is reversed. Asset and World keep
private work implementations; they accept no World pointer on Asset work.

The lower-owned APIs proposed for implementation are module-specific move-only
work input/result values: Asset::CapturePreparation/Prepare/ApplyPreparation and
World::CaptureSettlement/Prepare/ApplySettlement. Capture/Apply are owner-thread
methods; Prepare is a pure operation on immutable captured input and private
result storage. These names specify the proposed interface shape, not current
symbols. EngineRuntime calls down through these APIs and submits its own closures
to its private executor. Asset and World never include EngineRuntime, receive
an executor pointer or call upward. No generic Job API enters Core. Captured
input/result reservations are charged to the owning module before admission.

An Asset preparation record reads pinned immutable encoded bytes and a copied
bounded dependency table; it writes only its private prepared result. World work
reads an immutable placement/parent generation snapshot and writes disjoint
matrix/visibility result ranges. World never reads Asset task output. No worker
calls gameplay, allocates a GPU resource or mutates live World/service storage.
Records explicitly declare read/write ranges; overlapping write/read or write/
write ranges serialize. Independent Asset payloads may run together. Hierarchy
parents precede children; no arbitrary parallel split through a parent edge.

Only owner-thread apply changes Ready state or World matrices. Apply validates
session, scope and entity generations again. Closing a scope cancels queued work,
suppresses completed results, and joins/acknowledges running work before releasing
input/result storage. Cancellation is cooperative between bounded work chunks;
shutdown may wait for an admitted chunk and does not claim a fixed CPU deadline.

The frame fence precedes game Tick for Asset completion and precedes Extract
for World settlement. Saturation returns CapacityExceeded with no hidden queue;
owner may execute sequentially within the existing phase or retry next phase.

Keep variable-step FrameTime and exactly one committed input edge batch per
existing gameplay tick. This ADR does not introduce fixed steps, replay or
cross-platform bitwise determinism. A future fixed-step policy requires a new
decision defining accumulation, catch-up/drop caps and input edge consumption.
Within one configuration, apply uses stable request/slot order regardless of
worker completion order; matrix tolerance follows existing math tests.

## Acceptance evidence required after approval

Compare zero/one/two-worker results and oracle hashes; force saturation,
cancellation before/during/after preparation, scope replacement, failed startup
and shutdown. Race instrumentation where supported, plus repeated adversarial
fence tests on Windows and Android. Measure queue/result storage and frame p95/
p99 before enabling workers by default. Keep default zero until those gates pass.

## Alternatives and cost

Retain sequential consumers indefinitely: simplest, no overlap benefit. An
unbounded task graph or third-party scheduler adds lifecycle and memory contracts
without measured need. The bounded executor adds snapshot copies and fences;
benchmark those costs rather than assuming throughput improvement.

## Implementation contribution (2026-11-01)

The accepted scope is implemented in feature010 with source/native/retention
oracles recorded in [P2 contribution evidence](../../../specs/010-architecture-remediation/p2-policy-implementation.md).
This is not full P2/T098 acceptance. The remaining full-device/frame/thermal and
sanitizer limits are explicit; initial current-thread/worker0 defaults remain.
