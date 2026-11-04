# SceneFramework

- Status: accepted ADR-0025 boundary (2026-11-03); initial saved-startup implementation; additive operations remain later work
- Owns: scene composition and scene serialization policy — what a level contains and how it persists
- Does not own: the transform hierarchy or render-scene extraction. Both belong to the World Runtime layer (`Engine/Source/Runtime/World`), per [09-runtime-layers.md](../../../Docs/Architecture/09-runtime-layers.md) and [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)
- Allowed dependencies: public `GameFramework`, `Asset` and `Core` contracts; public lower-layer render values only when needed, never native GPU ownership
- Forbidden dependencies: native GPU objects and project-specific scene logic

## Accepted authored-World contract

[ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
assigns World/Level schemas, explicit type/version codecs, cooked-body semantics
and immutable prepared configuration/plans here. GameFramework owns PlayLevel,
managed membership/dispatch and the public Host content factory/provider seam.
SceneFramework implements that seam through public headers, never its private
adapter. World owns technical groups; EngineRuntime owns sequencing and Asset
scopes; L3 services own bytes and resource/fence obligations.

The application source uniquely owns the 4 MiB plan/config/boot reservation from
existing CPU limits and the content factory. Each session adapter owns a fresh
provider. Codec decode/scratch reservations and noexcept destruction are charged
through PlanDecodeContext; preparation constructs no gameplay objects. Constructor
config borrows cannot escape into objects. Checked views borrow the existing
application arena, with no RC/global provider/TLS authority.

Framework/Source/Programs/WorldLevelTool owns private host TOML/INI parsing,
source operations and definition cooking. This runtime module consumes cooked
definitions only and receives no toml++ include root. Projects own config/content
and codec registrations; AssetCooker remains an independent Engine technical tool.
Legacy/PlayObjects keep eager startup. The new deferred initial transaction and
selective close must follow the [runtime contract](../../../specs/012-world-level-streaming/contracts/runtime-integration.md),
including retained unsafe cleanup and real lower-service retirement.

Both project-owned prototypes passed T009 before this extraction. WorldValue borrows validated canonical bytes; PreparedLevel owns copied body/configuration in the charged source pool. Required plans validate every codec, direct dependency, viewpoint and aggregate object reservation before construction. Initial activation is persistent first and publication waits for every required Ready callback. Additive request arbitration, preload and selective resource retirement remain later tasks.


## Module ownership

SceneFramework owns immutable World/Level document semantics, explicit codecs and prepared configurations. The source owns its 4 MiB plan pool; a fresh uniquely owned provider borrows it per session. Native World lifetime and managed object dispatch remain lower/public contracts, not a second simulation.

## Module contract

[Host composition](Public/Host/LevelStreamingApplication.h) copies codec descriptors and borrows an immutable catalog that outlives the application source. [PlanDecodeContext](Public/PlanDecodeContext.h) reserves native configuration and scratch bytes including block/alignment overhead. All registered noexcept destructors run before any blocks return to the pool. Constructor calls borrow configs and copy their values; arena-backed storage must not escape.

## Module errors

Invalid schema, canonical values, type/version, exact direct dependencies or viewpoint fail before gameplay construction. CapacityExceeded rejects plan/native expansion without raising budgets. Required startup failure rolls back all cohorts and never publishes a partial World. Unsupported schema versions report explicit failure. Additive, preload and resource/device acceptance are separate increments.

## Module compatibility

[Accepted ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md) governs the schema and deferred transaction. Existing eager compositions, ClassInfo/ObjectId/EntityId, technical JETCOOK1 bytes and Forge containment remain compatible. The host parser stays outside this Runtime module.
