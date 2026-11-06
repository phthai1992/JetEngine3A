# SceneFramework

- Status: implemented under accepted ADR-0025/0026; World-root compatibility, direct Level roots, dynamic additive/recovery and retained preload (2026-11-06)
- Owns: scene composition and scene serialization policy — what a level contains and how it persists
- Does not own: the transform hierarchy or render-scene extraction. Both belong to the World Runtime layer (`Engine/Source/Runtime/World`), per [09-runtime-layers.md](../../../Docs/Architecture/09-runtime-layers.md) and [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)
- Allowed dependencies: public `GameFramework`, `Asset` and `Core` contracts; public lower-layer render values only when needed, never native GPU ownership
- Forbidden dependencies: native GPU objects and project-specific scene logic

## Accepted authored-World contract

### Implemented Level-root contract (ADR-0026)

[ADR-0026](../../../Docs/Architecture/Decisions/0026-level-centric-management.md),
accepted for all affected scopes on 2026-11-05, authorizes direct-Level roots and
versioned main-only opening settings. Phases 1-8 implement startup/formats,
replacement, dynamic streaming, migration and retained preparation/presentation;
[Feature013 tasks](../../../specs/013-level-centric-management/tasks.md)
track final acceptance. Native operational callbacks and both independent v1
proof providers passed before shared provider/tool extraction.

This module owns exact Level-v1/v2 semantics, codecs and a bounded opening
descriptor; it does not own native World construction, sequencing or the manager.
OpenLevel applies the selected main's local viewpoint/initial streams; additive/
preload validates but does not apply those settings or recursively activate them.
Level opening edges contribute package closure, not automatic population resident
demands. Asset validates generic kind/key integrity; gameplay meaning remains here.

The source still owns one 4 MiB pool and at most four retained preparation owners
including old cancellation and destination work. Provisional plans preserve committed
content through safe preflight failure; finish/cancel acknowledges release separately
from error status. New fields never reinterpret old World identity, exact v1 schema,
technical bytes or eager behavior. TOML/INI/migration stays host-only; explicit
migration preserves source Worlds/leaf IDs and requires real-codec validation before
guarded apply. No native apply, Private-header or upward dependency is introduced.

### Implemented World-root contract (ADR-0025)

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

Both project-owned prototypes passed T009 before this extraction. WorldValue borrows validated canonical bytes; PreparedLevel owns copied body/configuration in the charged source pool. Required plans validate every codec, direct dependency, viewpoint and aggregate object reservation before construction. Initial activation is persistent first and publication waits for every required Ready callback. Later declared-Level attempts validate their World/slot/asset/token and CPU scope, own independent plans inside the same four-owner pool and release only matching attempt storage. Preload retains validated plans without native population; selective resource retirement is implemented.


## Module ownership

SceneFramework owns immutable World/Level document semantics, explicit codecs and prepared configurations. The source owns its 4 MiB plan pool; a fresh uniquely owned provider borrows it per session. Native World lifetime and managed object dispatch remain lower/public contracts, not a second simulation.

## Module contract

[Host composition](Public/Host/LevelStreamingApplication.h) copies codec descriptors and borrows an immutable catalog that outlives the application source. [PlanDecodeContext](Public/PlanDecodeContext.h) reserves native configuration and scratch bytes including block/alignment overhead. All registered noexcept destructors run before any blocks return to the pool. Constructor calls borrow configs and copy their values; arena-backed storage must not escape.

## Module errors

Invalid schema, canonical values, type/version, exact direct dependencies or viewpoint fail before gameplay construction. CapacityExceeded rejects plan/native expansion without raising budgets. Required startup failure rolls back all cohorts and never publishes a partial World. Unsupported schema versions report explicit failure. Additive preparation and data-only preload are implemented; final Windows/MuMu acceptance is recorded in [closure](../../../specs/013-level-centric-management/closure.md).

## Module compatibility

[Accepted ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md) governs the schema and deferred transaction. Existing eager compositions, ClassInfo/ObjectId/EntityId, technical JETCOOK1 bytes and Forge containment remain compatible. The host parser stays outside this Runtime module.

## World recovery preflight

PrepareWorld is qualified by a nonreused open-attempt token. It reserves plans
from the same source pool after old Level attempts drain. The provider retains
committed declarations separately from provisional destination data. FinishWorld
commits the new declaration set or restores the old set after safe failure; all
plan configurations and definition demands release before the attempt scope.
This permits same-asset retries without replaying a failed revision each frame.

## Level demand ownership and host checking

HoldLevel reserves one aggregate definition/config dependency demand set before
population construction. Releasing startup plans frees decoded configuration,
while resident Level demands remain owned by their scopes. ReleaseResident runs
after member teardown; it cannot cancel a peer scope's coalesced data. Pool usage,
peak/reserved bytes and retained owners are copied through the graphics-free
native content-memory seat. Existing 4 MiB pool and aggregate limits are unchanged.

Host/ContentCheck.h exposes filesystem preflight only with the explicit host-tool
define. Both project checkers register their production codecs, validate all binary
World/Level documents and dependency/configuration/viewpoint limits, and destroy
configuration without calling any gameplay construction function. Runtime and
ordinary header compilation do not acquire that host filesystem implementation.

## Retained preload configuration

A Loaded attempt owns its copied body, decoded configuration and definition/
dependency demands inside the existing four-owner/4 MiB source pool. Repeated
polls reuse that immutable configuration. Activation borrows it once without
reinterpreting source or decoding again. Matching-attempt release destroys
configuration and releases demands before returning pool blocks; stale attempt
release cannot discard a replacement. Cancelling ownership stays charged until
the provider acknowledges release.

Feature013's dynamic AssetId tests also exercise retained constructor-only
configuration through the real application factory: discard destroys it without
construction; activation borrows the same decoded value once. Pending byte reads
can outlive provider-plan discard. Their lower-service allocation remains charged
until the actual cancellation acknowledgement, even after demands/scopes close.
Opening references remain package edges, not recursive preload demands.

[Phase 8 evidence](../../../specs/013-level-centric-management/evidence/us5-preload-presentation.md)
records current Windows/MuMu constructor/destructor/IO and both real-consumer
observations. [Final traceability](../../../specs/013-level-centric-management/evidence/traceability.md)
now binds the complete native, real production/lifecycle and quickstart acceptance.

## Direct Level-root startup (Feature013 Phase 3)

Level source/semantic version 2 adds optional `initialStreamingLevels` (0..3
portable Level paths, resolved by sidecars) and an optional local-object viewpoint.
Version 1 retains its exact fields/meaning and rejects these extensions. Version 2
viewpoint fields are object, verticalFovRadians, nearPlane and farPlane; projection
and the selected local placement must be finite and invertible. Absence creates
no camera. Duplicate/self/cyclic references reject before publication/construction.

LevelDocument.dependencies remains the technical population set, including visual
references. The exact cooked direct DEPS union also includes initial Level IDs;
codec dependency checks and resident demands use only the technical set. Generic
Asset validates kind/key integrity and does not decode these gameplay semantics.
The existing charged PreparedLevel/PlanDecodeContext owns copied bodies, decoded
configuration, scratch and destructor obligations in the same four-owner/4 MiB pool.

The provider prepares a runtime-only main/initial descriptor and every required
plan before any constructor. Only the selected main's opening metadata applies;
initial/additive populations do not recursively activate their own initial sets.
The native owner creates persistent slot zero and publishes the complete required
set atomically. Safe preparation/activation failure remains worldless without a
fallback population. Host content checking accepts zero WorldDocument records
and validates real project codecs without calling gameplay constructors.

WorldLevelTool selects strict `[Levels]` + project schema 3 or the supported old
`[Worlds]` + schema 2 mode. Editor selection is validated independently. Schema-2
Level-root manifests use StartupLevel/LevelRoots; actual Level semantic version
contributes to ContentKey while JETCOOK2/DVAL and technical bytes stay compatible.
Starters create Main.jetlevel directly. New-level/move/canonicalize preserve sidecar
identities, no-overwrite checks and unchanged-file timestamps. Explicit migration
and both production project conversions are implemented with guarded receipts;
final same-source production/lifecycle acceptance remains separate.

Direct destinations use provisional root metadata while committed populations and
resident demands remain owned by the old World. Native cancellation acknowledgement
drains prior attempts before preflight can use the same four plan seats. Failure
restores committed metadata without constructing gameplay or changing its viewpoint.

In Level-root mode PrepareLevel accepts an included LevelDocument independently of
the opening descriptor. It captures the requested asset, logical slot, operation
generation and CPU scope; stale/released/cross-asset attempts reject. Retained and
resident demands contain its definition and technical population dependencies only.
Validated opening references/viewpoints are applied only when that asset opens as
main. Per-slot qualification metadata and the four Attempt records are counted by
the existing factory metadata reservation; there is no new plan pool or asset history.
