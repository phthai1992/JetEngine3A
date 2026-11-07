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
