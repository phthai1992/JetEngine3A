# 0025: Author Worlds and stream independently owned Levels

- Status: Accepted
- Accepted: 2026-11-03 by the repository owner / task requester for all affected scopes
- Date / Last reviewed: 2026-11-03
- Decision owners: repository owner; World/EngineRuntime; GameFramework/SceneFramework;
  Asset/RenderCore/Renderer; Framework host tools; Launcher; Sandbox/ContentValidation;
  Windows/Android build and validation owners
- Scope: persistent/additive native Level lifetime, content/config formats, managed
  access/dispatch, asynchronous startup, scoped residency and packaging contracts
- Partially supersedes: ADR-0007 synchronous one-call opening only for the new
  deferred composition; ADR-0024 D2..D8 only where Level scopes/notifications,
  publication, selective cleanup, aggregate limits and cache retirement are extended;
  ADR-0016 initial-kind/catalog and World-only demand scope restrictions as below
- Preserves: one native World and session ObjectTable; owner apply authority;
  ObjectId/EntityId/ClassInfo layouts; no-RC/no-GC/no-reflection; Foundation boundaries;
  ADR-0015 fences, ADR-0021 work/apply, ADR-0022 packets and ADR-0023 bounded diagnostics
- Superseded by: none
- Related: [feature012](../../../specs/012-world-level-streaming/plan.md),
  [layers](../09-runtime-layers.md), [Constitution](../../../.specify/memory/constitution.md)

## Context

The user needs saved, configured levels loaded additively inside one World, a
starter composition and explicit config-based startup. Current PlayGame chooses
a World name and constructs the whole population procedurally. WorldContext
publishes/closes the whole World; Framework cleanup/readiness and visual/cache
ownership likewise have World-wide assumptions. A file loader alone cannot safely
unload one population, protect partial activation or reclaim historical content.

The initial documentation request produced a proposal only. The repository owner
has since accepted the reviewed decision and requested Phase 1 execution, as
recorded below. Acceptance authorizes the target; implementation and platform/
device evidence remain separate tasks.

## Acceptance record

- Approver: repository owner / current task requester, acting for all affected scopes.
- Date: 2026-11-03 (Asia/Bangkok).
- Evidence: `Duyệt ADR-0025 cho toàn bộ phạm vi ảnh hưởng. Hãy tiếp tục thực hiện T002–T006 để hoàn tất Phase 1.`
- Review: T001 requirements/ownership review and its resolved T005/T006 setup
  findings in the feature spec/plan/tasks precede this acceptance.
- Scope: the complete reviewed D1–D6 decision, alternatives, verification and
  migration/removal contract. No Constitution amendment or new Foundation role.

| Affected owner scope | Approval |
|---|---|
| World / EngineRuntime | Repository owner, 2026-11-03; same explicit all-scope evidence above |
| GameFramework / SceneFramework / Framework host tools | Repository owner, 2026-11-03; same evidence |
| Asset / RenderCore / Renderer | Repository owner, 2026-11-03; same evidence |
| Launcher / Sandbox / ContentValidation | Repository owner, 2026-11-03; same evidence |
| Windows / Android build and validation | Repository owner, 2026-11-03; same evidence |

Do not request this approval again. Execution is limited to the requested phase;
acceptance alone does not complete source, two-consumer, packaging or device gates.

## Goals and non-goals

Author a persistent Level plus streamed Level populations; choose startup in
project config; support independent prepare/activate/unload/visibility; preserve
survivor identity and actual resource obligations; report precise bounded outcomes.

V1 excludes another simulation World for additive content, partition/volume/distance
automation, multiple transformed instances, nested levels/prefabs, cross-Level
attachment, property reflection, a generic component system, editor UI and save games.

## Decision drivers

- Adopt Unreal's World/Level/streaming responsibilities, not its object machinery.
- Preserve downward compile dependencies and existing managed-object authoring.
- Isolate safe local failures, certify unsafe cleanup and publish whole populations.
- Distinguish source/content identity, instance identity and resource readiness.
- Bound repeated distinct-content travel, not just one successful load demonstration.

## Considered options

1. Flat .jetworld with all objects, replacing the World for every screen.
2. One native World with a persistent Level and independently owned streamed Levels.
3. One complete World per additive scene with multiple simulations/render contexts.
4. Copy Unreal UObject/packages/ULevelStreaming or an automatic World Partition model.

Choose option 2 as the accepted target. Detailed decisions/contracts are in
[research](../../../specs/012-world-level-streaming/research.md) and
[data model](../../../specs/012-world-level-streaming/data-model.md).

## Decision

### D1 - Layer and lifetime allocation

L5 World owns technical Level groups, generations, entity membership and extraction
eligibility. Levels are not Objects and know no gameplay type/schema. L6
GameFramework owns checked PlayLevel access, managed membership and selective hook
dispatch. L6 SceneFramework owns composition/schema/codec/prepared-plan semantics.
L4 EngineRuntime owns native sequencing, request tokens, scope control and status.
L3 Asset/render services own bytes/residency/packet/fence obligations, not Levels.

GameFramework's public Host contract owns an optional content factory/provider
interface implemented in SceneFramework and uniquely owned through the existing
application root/adapter. No Private include, Engine -> Framework, Runtime ->
Programs, global provider, TLS authority or new Foundation role is introduced.
Scene-semantic host tools live under Framework/Source/Programs and consume public
Framework/Asset contracts; Engine AssetCooker keeps technical content ownership.

### D2 - Authoring and startup content

Use versioned TOML 1.0 .jetworld composition and .jetlevel populations with .meta
AssetIds. Pin host-only toml++ v3.4.0/MIT and disallow newer syntax. A Level record
uses local UUIDs, registered type/version, explicit transform/flags/visuals/data.
Codecs validate/decode without constructors and provide owned constructor settings
before Prepare. Keep ClassInfo and runtime identity unchanged; no field reflection.

Config/DefaultEngine.ini selects GameDefaultWorld; optional editor selection is
independent. Project.psd1 stays build/factory metadata with optional additional
packaging roots. Tools resolve all referenced initial/manual Levels/dependencies,
emit binary content/catalog/boot selection and preserve source authority. The
new composition does not ask StartupLevel to choose the file. Starter creation
provides actual Common/RoomA/RoomB content and explicit startup, without runtime
regeneration or implicit fallback.

Add JETCOOK2 kinds 4/5 and the deterministic scalar body defined in the feature
contract; preserve JETCOOK1 technical bytes/readers. Asset validates envelope
integrity/bounds, not PlayObject semantics. Counted immutable catalogs remain
bounded at 64 records/two shaders. Runtime imports no TOML/INI/source content. The new profile's explicit technical
input inventory uses an optional generic AssetCooker --asset-set output namespace;
legacy inputs/keys/paths stay intact, while multiple sets and shader recipes merge
without overwriting each other. This adds no Engine-to-Framework cooker edge.

### D3 - Population and request semantics

Each World has one persistent slot and <=15 streamed slots. Every managed object
and entity has one owning Level; existing default creation maps to root/persistent,
explicit new authoring uses PlayLevel/GetLevel. World views survive selective
unload; Level views/borrows/bindings expire only at logical close commitment after
outer callbacks unwind. No view pins the application root after its borrow ends.

Preload retains data without constructors. Active/pending Active preload does not
downgrade; preload during unload rejects. Load activates additively; OpenWorld
travels. One desired revision/attempt per slot reconciles round-robin, with bounded
coalesced status records, no generation reuse and no automatic retry of failed
revisions. Candidate requests wait for successful publication; cleanup cannot
open future content. Request receipt is not immediate graph mutation.

### D4 - Startup, publication and cleanup

LevelStreaming explicitly opts into deferred startup; session Initialize and World
Ready differ. Safe worldless OnFrame permits status/diagnostics/World recovery.
Prepare every required initial plan first, then own the candidate World, construct
and Prepare persistent/declaration cohorts, native BeginPlay once, Start/settle,
run candidate Ready notifications and publish together. Additive activation uses
the already-playing World and atomically publishes only its candidate Level.

Partial members remain Pending/no public borrow, tick or extraction until Level
commit. Restrict supported cross-Level effects during activation; arbitrary C++
side effects are not transactionally undone. Existing later-spawn cohorts survive.

Selective unload marks one Level Ending at WorldTransition, invalidates its normal
access, runs restricted reverse Stop before Release, and queues normal native
object/entity release for DeferredRelease. Retain ownership until object/CPU scope
teardown certifies safety. Whole-World close preserves every Stop before any
Release, with persistent last within each pass. Safe errors remain local; unsafe
cleanup retains owners and blocks unsafe progress. Never invent/replay hooks.

### D5 - Scoped content and actual resource retirement

Level-scoped CPU demands share Asset requests. Replace World-lifetime tuple/cache
quota with reusable bounded claims and lower-owned generation-qualified resource,
packet and submission pin records. Shared data survives all users and real fences.
GPU retirement can outlive logical Level removal without native Level pointers.
Surface recreation never reruns gameplay initialization.

Current coarse shared_ptr<GpuContentStore> packet pins are a source fact, not new
no-RC authority. Migrate them to the explicit service/token model in coordinated
same-source rebuilds; never free resources before old obligations drain. Renderer
still consumes values, not Level objects. Keep feedback bounded and qualify it
against a live scoped claim/device/surface, rather than only the World scope.

### D6 - Caps and compatibility

Choose 16 declared slots, <=4 required initial slots, <=4 retained plan/preparation
owners including activation/cancellation, 64 operation/status records and a 4 MiB
aggregate plan/config/boot pool reserved from existing CPU asset allowances.
Retain global PlayLimits, 32 Asset scopes/64 nodes/1024 demands, 64 live/retiring
tuples and existing packet/GPU/IO profiles. Metadata and retiring work stay charged;
no cap multiplies per Level or resets on request receipt.

Keep Legacy/PlayObjects eager startup and old name-only requests through compatible
root-Level/catalog adapters. Add a separate opt-in LevelStreaming profile with its
own receipts and staging. Compile both native graphs for public-contract changes.
Two real project-owned consumers precede shared Framework/tool extraction.

## Rationale and consequences

This provides saved additive scenes while preserving the existing simulation and
explicit object lifetime model. The cost is coordinated native/Framework/resource
contracts, explicit codecs, conservative v1 limits and a new host authoring tool.
Async IO does not guarantee hitch-free activation; measure construction/close
costs before designing an incremental protocol. Level readiness is not GPU readiness.

## Validation

The feature [validation contract](../../../specs/012-world-level-streaming/contracts/validation-contract.md)
maps 22 requirements, six outcomes and 21 acceptance scenarios to 26 oracles.
Required evidence includes default config, atomic initial/additive startup,
selective cleanup, worldless recovery, stale views, cancellation/failure latching,
shared packet/fence lifetime, >=100 cycles with >64 historical tuples, complete
package closure and native/production evidence for both independent projects.

## Migration or removal strategy

After acceptance, synchronize authority/module/lifecycle/content docs, implement
default-compatible native seats, prove project-owned consumers, then extract
Framework source/tools and new composition. Preserve old evidence separately.
Do not combine World storage, extraction and GPU changes into one task.

Removal stops new requests, cancels/drains preparation, checked-closes every Level/
World, drains packets/real fences and expires provider slots before source deletion.
Migrate projects/configs and remove catalog/build/profile references before
withdrawing interfaces in a superseding ADR. Unsupported new formats require recook.

## Follow-up work

- [x] Review and record affected-owner acceptance; explicit evidence is recorded above.
- [x] Synchronize authoritative boundaries after acceptance (Feature012 T003; target/source status remains distinct).
- [x] Generate dependency-ordered tasks as a separate workflow: [113 tasks](../../../specs/012-world-level-streaming/tasks.md); generation implemented no source.
- [ ] Complete two-consumer, native, packaging and actual-device/fence evidence.

## Revisit conditions

Demand for repeated/transformed instances, nested scenes, attachment, UI/editor,
save/replication data or automatic spatial streaming; measured limits preventing
real content; startup progress required without any native frame scheduling.

## References

- [Feature plan/contracts](../../../specs/012-world-level-streaming/plan.md).
- [ADR-0007](0007-engine-owned-world-lifetime.md), [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md), [ADR-0016](0016-versioned-cooked-assets-and-async-residency.md).
- Primary Unreal/TOML/parser sources and actual-source gaps are cataloged in
  [research.md](../../../specs/012-world-level-streaming/research.md).

## Change history

| Date | Change |
|---|---|
| 2026-11-03 | Initial proposed decision accompanying the explicitly requested Spec Kit documentation workflow. |
| 2026-11-03 | Accepted by the repository owner for every affected scope after T001 review; explicit Phase 1 execution requested. |
