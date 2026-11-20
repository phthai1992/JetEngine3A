# GameFramework

Scope: implemented module contract. Owner: GameFramework. Reviewed: 2026-11-12.

GameFramework provides PlayGame, PlayObject, PlayComponent, PlayWorld, PlayLevel
and PlayLevelManager over the Engine's single World and session ObjectTable.
Projects define concrete behavior; this module owns composition, checked access,
dispatch and certified cleanup. Ordinary authoring headers expose no native
World/store/render owner. Host integration seats are separate.

Detailed contracts: [gameplay lifecycle](../../../Docs/Architecture/Contracts/gameplay-lifecycle.md),
[components](../../../Docs/Architecture/Contracts/components.md) and
[Level management](../../../Docs/Architecture/Contracts/level-management.md).

## Module ownership

GameFramework's private session adapter owns bounded owner/component records and shared work.
Components are Object siblings of PlayObject with one immutable owner/World/Level.
The counted reserved @root borrows the owner's Entity; other scene members own
Entities and behavior members have none. Scene parenting never transfers ownership.
Root replacement and cross-owner attachment are unsupported.

The application source singly owns a fixed validation arena across sessions and
outlives supported uses of copied views. Views borrow it and pin nothing; clear
bindings before generation reuse. No per-component arena/Asset scope, per-owner
table, global resolver, reflection, GC or reference counting is introduced.

## Module contract

The owning authoring contracts are [PlayObject](Public/PlayObject.h),
[PlayComponent](Public/PlayComponent.h) and [PlayWorld](Public/PlayWorld.h).

Register each concrete class with its own ClassInfo metadata in OnConfigure.
Constructors copy settings without gameplay authority; native destruction runs no
author hooks. PlayObject::OnCompose receives a limited call-borrowed builder after
root binding. Authored declarations enter first; duplicate keys reject rather than
override. Graph validation precedes parent-first/creation-order component Prepare,
owner Prepare, native BeginPlay once, component Start and owner Start. Publish only
the complete required settled population.

Ordinary AddComponent reserves before construction and returns Pending, with no
synchronous hooks. Frozen cohorts advance at the existing managed OnTick boundary
before OnFrame/updates. New callback-created work waits; zero-delta Ticks still
progress lifecycle work. Owner updates precede independently enabled components;
component updateEnabled defaults false and flag changes defer to a boundary.

Use FindComponent<T>/FindComponentByKey<T> and move-only Borrow.Use within the
issuing callback. Only compatible Ready members yield borrows. Enumeration counts
roots and retained Ending records, reports required capacity and never clips.
Before publication, Ready coordination is limited to owner Start or later same-owner
component Start observing already-started peers. Ordinary owner borrowing remains
Ready-only. Every facade intersects captured component/owner issuers, current outer
issuer, epoch, thread and candidate/cleanup ceiling, including saved owner/game
getters. Removal cannot recover authority through a broader facade.

Removal marks Ending immediately and fixes the first cause; hooks wait for author
stacks to unwind. Scene removal uses RejectChildren or explicit Cascade. Keys and
charges persist through Retiring until certified native reaping. Stop every
required member before any Release; within owner close, owner Stop precedes
child-first component Stops, components Release child-first with @root last,
then owner Release. Entered Prepare pairs with Release; successful Start with Stop.
Stop grants restricted final access; Release grants no World commands. Attempts
latch before entry and never replay.

SceneComponent copies current transforms and queues checked AttachTo outcomes.
World owns apply-time KeepWorld settlement and atomic TRS/shear rejection; one
pending topology operation and one retained outcome are allowed per scene member.
StaticMeshComponent supports a whole mesh/one material, preserved hidden selection
and independent qualified display readiness. CameraComponent requires explicit
Ready selection; active removal clears to an empty view. Legacy root visual and
owner/lens selection remain separate compatibility lanes. Renderer sees extracted
technical data, never components.

ContentStatistics copies actual root-inclusive component/phase/tagged-work counts
without changing older resource fields. GetComponentDiagnostic copies compact
failure data; complete critical UTF-8 parts use registry domain plus a session
failure serial that survives World travel and never wraps. Loss remains explicit.

## Module errors

Check RuntimeResult/result structures before outputs; only explicitly documented
required-capacity fields are meaningful on failure. Malformed/foreign refs, wrong
types, invalid placement or unsupported admission reject without partial mutation.
Wrong-thread checks precede mutable provider reads in every build.

Initial required failure prevents publication. Dynamic Prepare/Start failure ends
the new member without restarting the owner; Update failure contains its member
or scene subtree, while independent peers continue. Root failure ends the owner.
Unsafe cleanup retains native/provider/World ownership and blocks publication and
release until certified retry. Safely completed author errors remain observable.
Reacquire World/Level/manager/input views each invocation; session state survives
main opens, but old native refs never rebind.

## Module compatibility

[ADR-0024](../../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md)
and [ADR-0027](../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
govern the authoring layer without changing Engine World ownership, ClassInfo,
ObjectId/EntityId layouts, Forge containment or module dependencies. Legacy and
PlayObjects eager behavior remain supported alongside LevelStreaming/v3.
Source/ABI changes require complete same-source Windows/Android rebuilds.

Roots share all aggregate limits: 8192 components/World, 64/owner, 2048 owners,
128 types, 4096 commands, 4 MiB metadata, 8 MiB native requests and 64 KiB/object.
Requested bytes include aligned records/indices/provider bookkeeping before
allocation and exclude nested user allocations/allocator overhead. ComponentRecord
is bounded to 160 B and SceneMutationRecord to 64 B on both graphs. The fixed arena,
plan pool, transform capture and Level allowances remain distinct shared bounds;
terminal reserve is checked R=2*(maxObjects+maxComponents)+8+3*maxLevels.
See [resource profile](../../../Docs/Validation/resource-budgets.md).

The [authoring guide](../../../Docs/Guides/component-authoring.md) uses real project
types and checked Pending/Ready access. Native suites and ordinary-header controls
are declared in the module/validation catalogs. Feature-specific source/profile,
layout, production and Windows/MuMu scope are retained in the Feature 014 records;
headless tests alone do not establish visual or physical-device acceptance.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in [StaticMeshComponent](Public/StaticMeshComponent.h), [PlayLevel](Public/PlayLevel.h), [PreparedModel](Public/PreparedModel.h), and `PlayLevelManager`.**

Adds checked slot overrides/resets (`SetMaterialOverride`, `ResetMaterialOverride`, `ClearMaterialOverrides`) with `InstanceOverride > ModelNode > MeshDefault` resolution, `StaticMeshComponent = 3616 B <= 4096 B`, non-owning `PreparedModelRef`, finite `CreateModel` batch reservations (`ReserveBatch` -> compose -> `FinishBatch`/`CancelBatch`), and `ContentRetention` queries. Source-initial behavior joins initial cohorts; post-`Ready` runtime `AddComponent` runs in later normal cohorts without replaying owner hooks.

Authority: [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Guides & evidence: [mesh and model authoring](../../../Docs/Guides/mesh-and-model-authoring.md) and [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md).
