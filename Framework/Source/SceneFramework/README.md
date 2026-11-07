# SceneFramework

Scope: implemented module contract. Owner: SceneFramework. Reviewed: 2026-11-07.

SceneFramework owns World/Level semantic documents, explicit type codecs and charged
prepared configuration. Host tools parse; Runtime consumes validated cooked values and
never TOML/INI. The application source singly owns one 4 MiB aggregate plan/config/boot
pool shared across retained/cancelling providers; only certified close releases the
lease.

Direct Level-v2 roots and schema-1 leaf populations are supported alongside explicit
World-root compatibility. Main-only opening references differ from streamed resident
demands. Package closure is deterministic and checked before publication.

Detailed behavior: [maintained contract](../../../Docs/Architecture/Contracts/cooked-content.md).

## Module ownership

SceneFramework owns immutable World/Level document semantics, explicit codecs and
prepared configurations. The source owns its 4 MiB plan pool; a fresh uniquely owned
provider borrows it per session. Native World lifetime and managed object dispatch
remain lower/public contracts, not a second simulation.

## Module contract

[Host composition](Public/Host/LevelStreamingApplication.h) copies codec descriptors and
borrows an immutable catalog that outlives the application source.
[PlanDecodeContext](Public/PlanDecodeContext.h) reserves native configuration and
scratch bytes including block/alignment overhead. All registered noexcept destructors
run before any blocks return to the pool. Constructor calls borrow configs and copy
their values; arena-backed storage must not escape.

## Module errors

Invalid schema, canonical values, type/version, exact direct dependencies or viewpoint
fail before gameplay construction. CapacityExceeded rejects plan/native expansion
without raising budgets. Required startup failure rolls back all cohorts and never
publishes a partial World.

Unsupported schema versions report explicit failure. Additive preparation and data-only
preload are implemented; final Windows/MuMu acceptance is recorded in
[closure](../../../specs/013-level-centric-management/closure.md).

## Module compatibility

[Accepted ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
governs the schema and deferred transaction. Existing eager compositions,
ClassInfo/ObjectId/EntityId, technical JETCOOK1 bytes and Forge containment remain
compatible. The host parser stays outside this Runtime module.
