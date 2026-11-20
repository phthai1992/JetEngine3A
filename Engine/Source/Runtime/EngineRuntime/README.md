# EngineRuntime

Scope: implemented module contract. Owner: EngineRuntime. Reviewed: 2026-11-12.

EngineRuntime owns session/game/ObjectTable, one WorldContext, nine frame phases,
bounded work and leased publication. It sequences technical operations without owning
game meaning. The executor supports 0/1/2 workers and 64 records; default remains zero.

Three packet slots reserve <=8 MiB each/24 MiB total. Apply is owner-thread-only and
fences before Tick/Extract. Request history is one 64-record session store independent
of resettable 16-slot membership.

Native Level mappings, cancellation and four retained preparation owners remain bounded.
Unsafe checked cleanup retains ownership and blocks native
apply/publication/replacement.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/level-management.md).

## Module ownership

EngineRuntime owns session/World sequencing, phase fences, the64-record private executor and three leased publication slots.

## Module contract

The owning [contract source](Public/EngineRuntime.h) defines the callable surface and lifetime.

## Module errors

Invalid time leaves committed state unchanged. Scope/revision mismatches discard preparation; full packets report counted backpressure and oversized packets return CapacityExceeded.

## Module compatibility

Preparation workers default to 0 and accept only0/1/2. Variable-step time and existing
input tick edges remain unchanged. Snapshot/GPU pins drain before teardown.

Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## Accepted component integration target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
retains the nine phases, single World and checked native release safe points.
GameFramework dispatches components at the existing managed OnTick boundary;
Runtime never traverses them. ViewpointDesc stays Entity plus lens. A default-
compatible RecordCritical sink bridge retains bounded correlated component
failures without enlarging Core buffers. An opt-in component probe value passes
through composition and rejects simultaneous resource/component probes. These
source additions are implemented; full component production/device evidence
remains Feature 014 work. Unsafe cleanup still blocks progress.

## Game diagnostic retention

IGameDiagnosticSink::RecordCritical defaults to Record for old implementations.
The runtime override classifies required component witness parts as Critical,
including Release builds, and forwards the critical seat to an optional observer.
Core text/ring capacities and ordinary Record sampling remain unchanged.

SourceBootOptions appends componentProbe=false. For this opt-in alone, complete
ASCII Content.Operation and Play.Census messages that exceed 95 bytes are retained
as critical Probe.ContextPart groups. The separate protocol namespace uses the
registry domain and a session-monotonic nonwrapping serial, index/count and
48-byte payload chunks (at most 12). Invalid/exhausted context emits
Probe.ContextLoss. The original observer callback and other composition/probe
protocols retain their bytes. No Core buffer, phase, gameplay traversal or module
edge changes. See the [consumer checkpoint](../../../../specs/014-playobject-components/evidence/consumer-probes.md)
for reconstruction controls and the distinction from production acceptance.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented via writable selection admission downward to `Renderer`/`RenderCore`.**

Adds the `EngineRuntime`-owned writable selection facade (`SelectSectionedMesh`, `ClearMeshSelection`, `QueryMeshSelectionStatus`, `QueryContentRetention`) implemented by its private downward adapter while keeping visual-status query paths read-only, separating `meshModelProbe` ordinary context from the Feature 014 critical ring, and keeping runtime phases and certified teardown unchanged.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [us3](../../../../specs/015-mesh-model-composition/evidence/us3.md) and [traceability](../../../../specs/015-mesh-model-composition/evidence/traceability.md).
