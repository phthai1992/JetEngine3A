# EngineRuntime

Scope: implemented module contract. Owner: EngineRuntime. Reviewed: 2026-11-07.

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
compatible RecordCritical sink bridge will retain bounded correlated component
failures without enlarging Core buffers. An opt-in component probe value passes
through composition and rejects simultaneous resource/component probes. These
additions/evidence remain Feature 014 work; unsafe cleanup still blocks progress.

## Game diagnostic retention

IGameDiagnosticSink::RecordCritical defaults to Record for old implementations.
The runtime override classifies required component witness parts as Critical,
including Release builds, and forwards the critical seat to an optional observer.
Core text/ring capacities and ordinary Record sampling remain unchanged.
