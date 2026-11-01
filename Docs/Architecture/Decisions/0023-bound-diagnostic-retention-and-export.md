# ADR-0023: Bound diagnostics retention and export

Status: Accepted (2026-11-01).

Approver: repository owner / current task requester.
Approval evidence: "Duyệt cả ADR0021–0023" in this chat, approving the concrete
64-record/0-2-worker executor, three leased packets/24 MiB publication bound,
and bounded diagnostic retention/export proposals. This accepts the decision;
implementation and native/race/lifecycle/memory acceptance remain separate.


## Decision

Core owns a fixed-capacity in-memory diagnostic sink: 4096 ordinary records and
1024 critical lifecycle records, each at most 256 bytes, total storage at most
2 MiB including indices and counters. Records copy bounded values; no retained
World/service pointer or unbounded formatted string. Host owns export/IO and
never makes Core depend on Launcher or platform APIs.

Critical records cover session/world/surface open/close/reset, cancellation/drain,
GPU wait/retirement failures, generation exhaustion and evidence begin/end.
Ordinary overflow drops the oldest ordinary record and increments a saturating
64-bit dropped counter. Critical overflow preserves existing records, increments
a separate counter and marks the evidence interval Inconclusive; it can never
produce Passed with missing required lifecycle evidence. Per-category accepted,
dropped and truncated counters are exported with every report.

Development captures all admitted critical records; shipping keeps critical
records and samples ordinary per-frame observations once per 120 frames.
Errors remain unsampled. Export uses a bounded two-block queue (256 KiB each);
when full, collection never waits for disk. Count dropped export blocks and mark
an affected acceptance interval Inconclusive. Export failure is an explicit
report outcome. Clearing/rotating requires an exported summary and new interval
identity. Tests may choose smaller injected capacities, never larger hidden
queues. No background file writer is required for the first implementation.

## Verification and tradeoff

Test both overflow paths, truncation, saturated counters, failed/slow export and
shipping sampling. Re-run required lifecycle scenarios using retained critical
records. Measure process memory across 30 minutes on PC/MuMu; MuMu results prove
emulator-process behavior only, never physical temperature/battery behavior.
Retaining all history externally remains possible via host export; this decision
bounds in-process history and makes evidence loss observable. Existing unlimited
recorder remains until approval and tests justify migration.

## Implementation contribution (2026-11-01)

The accepted scope is implemented in feature010 with source/native/retention
oracles recorded in [P2 contribution evidence](../../../specs/010-architecture-remediation/p2-policy-implementation.md).
This is not full P2/T098 acceptance. The remaining full-device/frame/thermal and
sanitizer limits are explicit; initial current-thread/worker0 defaults remain.
