# Components

Scope: supported L6 authoring and composition. Owner: GameFramework/SceneFramework.
Reviewed: 2026-11-12. Authority: [ADR-0027](../Decisions/0027-extensible-playobject-components.md).

## Ownership and extension

[PlayComponent](../../../Framework/Source/GameFramework/Public/PlayComponent.h)
and PlayObject are sibling ObjectRuntime objects in the session ObjectTable.
Each component has one immutable qualified owner in that owner's World and Level.
There is no per-owner table, reference counting, reflection, GC or second World.
Projects define their concrete capabilities; GameFramework dispatches them without
recognizing project type names. Register every concrete type with its own
JET_OBJECT_BODY metadata through PlayTypeRegistry::RegisterComponent<T> during
OnConfigure. Constructors copy settings and have no gameplay authority; native
destructors dispatch no author hooks.

Each owner receives a counted, reserved SceneComponent named @root. It borrows
the owner's Entity; only owner detach destroys that Entity. Other scene components
own separate Entities. Behavior components have no Entity. Root replacement,
independent root removal/renaming/reparenting and ownership transfer are unsupported.
Scene attachment does not transfer ownership.

## Composition and access

PlayObject::OnCompose receives a call-borrowed
[ComponentBuilder](../../../Framework/Source/GameFramework/Public/ComponentBuilder.h).
Authored declarations enter in source order, followed by OnCompose additions.
ReferenceByKey and SetScenePlacement resolve forward initial parents before graph
validation. The builder grants no World, input or travel authority. Duplicate
keys reject rather than overriding authored/default members.

AddComponent<T> synchronously reserves metadata, bytes, key and shared command
capacity before constructing. It returns a Pending ref and runs no lifecycle
hook inside Add. Ordinary additions become eligible in a later frozen managed
OnTick cohort, before game OnFrame and updates. Callback-created work cannot join
the current cohort. Owner/root admission reserves both first, admits sequentially
outside the native binder, and publishes no owner ref until both bind. Failed
provisional admission retains charges until certified disposal.

Keys are copied owner-local ASCII [a-z][a-z0-9_]{0,63}; @ keys are reserved.
PlayComponentRef combines native ObjectId and qualified owner identity, owns
nothing and never rebinds. InspectComponent copies state. FindComponent<T>,
FindComponentByKey<T> and FindComponents<T> resolve same-owner members. Enumeration
includes roots and retained Ending records in creation order; insufficient output
capacity reports required count with written=0 and leaves the buffer unchanged.

| Observation | Borrow |
| --- | --- |
| Pending, including internally Prepared | None |
| Compatible Ready | Move-only checked Use visitor |
| Ending/Retiring or reaped Expired | None |
| Closed scope | Cancelled |
| Malformed/foreign owner or incompatible live type | Rejected |

Before initial publication, already-started components are Ready only to their
owner's Start or a later same-owner component Start under the exact candidate
ceiling. Owner Prepare cannot borrow Prepared components; FindOwner remains
Ready-only and does not expose a Pending owner.

Every Use/getter checks thread, epoch, scope, native identities, captured issuer
and current outer issuer. Component, owner, World, Level, input and manager facades
retain these limits through nested visitors and saved/reacquired getters. A
self-removed component cannot recover rights through its owner or game. Retain no
T& beyond Use. Copied views borrow the application-owned validation arena; they
pin nothing, expire with their invocation/binding, and cannot outlive that root.

## Dispatch, failure and close

Initial graph validation precedes Prepare. Components prepare parent-first with
creation-order ties, then owner Prepare. Native BeginPlay occurs once; components
Start in the same order, then owner Start. Publication requires the complete
required settled population. Ordinary additions do not restart the owner.

Updates run owner first, then eligible Ready components in creation order.
Component updateEnabled defaults false and is independent of the owner's flag.
Flag changes apply at a later boundary; removed peers are skipped. Zero-delta
Ticks still progress eligible lifecycle and topology work.

RequestRemove immediately marks Ending and revokes ordinary access, fixing the
first cause. Repeated removal is idempotent. Hooks wait until author/visitor
stacks unwind. Scene removal uses RejectChildren or explicit Cascade, including
Pending descendants. Keys, identities and byte reservations remain occupied
through Retiring until certified native reaping; only then may the key be reused.

Entered Prepare requires one Release; only successful Start requires Stop.
For owner/Level/session close, reverse-admission owners Stop first within each
owner, followed by child-first/reverse-creation component Stops. Finish every
required Stop in the closing cohort before any Release. Release components
child-first, @root last, then owner. Stop grants restricted final inspection and
removal; Release grants no World commands. Attempts latch before entry and never
replay, including returned errors and exceptions.

Required initial failure prevents partial publication. Dynamic Prepare/Start
failure ends the new member; Update failure ends that component or its scene
subtree, while independent eligible peers continue. Root failure ends its owner.
Unsafe cleanup retains native/provider/World ownership and blocks further Tick,
publication and release until certified retry. Safe author errors remain observable.
See [gameplay lifecycle](gameplay-lifecycle.md) and [Level management](level-management.md).

## Scene and rendering

[SceneComponent](../../../Framework/Source/GameFramework/Public/SceneComponent.h)
copies current transforms, including earlier writes in the callback. Local TRS
must be finite with a unit quaternion. AttachTo queues KeepLocal or checked
KeepWorld for the next managed boundary. World::TryReparent settles apply-time
poses and rejects cycles, foreign/Ending parents, singular/ill-conditioned parents
and non-TRS shear without partially changing graph or placement. Existing native
SetParent keeps its local-preserving semantics.

Each scene member retains one pending operation and its last copied outcome:
Queued, Succeeded, Failed or Cancelled. New acceptance evicts the old terminal
result; rejection preserves it. Exact owner QueryComponentOperation can inspect
an Ending target without borrowing it. Parent/target close cancels queued work;
reaped/evicted tokens return NotFound. No implicit retry or extra Level history.

StaticMeshComponent uses one whole mesh/material pair and independent local
visibility. Owner/Level visibility gates it without rewriting local/update flags.
Hiding retains selection and restores content before showing. Legacy root visual
is a separate lane; it does not rewrite children or duplicate their draws.
GetVisualStatus reports qualified content/device/surface readiness independently
of gameplay Ready. All lanes share the existing 64-tuple allowance.

CameraComponent stores a perspective lens: finite 0<FOV<pi and 0<near<far.
PlayWorld::SetCamera selects a compatible Ready component explicitly. Adding a
camera never takes over. Ending/unpublished/invalid active targets clear to an
empty scene without arbitrary fallback. Main-only Host startup selection binds
an authored owner/key after Start, then commits with publication. Render packets
and native ViewpointDesc retain technical values; Renderer traverses no component
graph. Surface reload preserves gameplay identities. Packet pins and actual
GPU fences still govern resource retirement; logical removal is insufficient.

## Data, diagnostics and bounds

SceneFramework owns Level semantic v3 and explicit ComponentTypeCodec descriptors;
WorldLevelTool owns host TOML parsing, normalization, cooking and guarded upgrade.
Runtime ClassInfo and authored key/version registration are separate. Pure decode
and dependency callbacks have no gameplay authority. Construct must return exactly
one fresh matching owner/key/ClassInfo admission and copy its borrowed config.

V3 validates declared keys, parent graphs, transforms, dependencies and explicit
camera targets before constructors. Authored members cannot mix object.visual
with component meshes or target an opaque OnCompose-only camera. Loaded preload
creates zero owners/components. Config, descriptors, graph scratch, destructors
and created-ref maps charge the unique shared plan pool. V1/v2 and legacy owner/lens
behavior retain their meaning. See the [authoring guide](../../Guides/component-authoring.md).

Aggregate ceilings include roots: 8192 components/World, 64/owner, 2048 owners,
128 shared types, 4096 shared commands, 4 MiB Framework metadata, 8 MiB requested
native bytes and 64 KiB/native object. The application arena, 16 Level groups,
64-record history, plan pool and L3 resource allowances are not multiplied.
Terminal reserve is checked R=2*(maxObjects+maxComponents)+8+3*maxLevels.
ComponentRecord<=160 B and SceneMutationRecord<=64 B on both graphs; aligned
aggregate fit is checked before allocation. Count ceilings do not promise that
arbitrary maximum-size user payloads can fill all maxima simultaneously.

GetComponentDiagnostic copies owner/component/key/type and compact failure data,
including Ending records. Complete critical failure groups use registry domain
plus session-monotonic failure serial, preserved across World travel, with bounded
31/95-byte UTF-8 stage/message parts. Counters never wrap. Loss, missing/conflicting
parts and serial exhaustion invalidate observation; Core buffers do not grow.
Actual ContentStatistics counts Pending/Prepared, Ending, Retiring and tagged work
from occupied stores, preserving older resource counters. See the
[resource profile](../../Validation/resource-budgets.md) and [validation](../../Validation/README.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in GameFramework ([StaticMeshComponent](../../../Framework/Source/GameFramework/Public/StaticMeshComponent.h) and [PreparedModel](../../../Framework/Source/GameFramework/Public/PreparedModel.h)) and SceneFramework.**

[StaticMeshComponent](../../../Framework/Source/GameFramework/Public/StaticMeshComponent.h) adds fixed-layout sectioned mesh selection (`SetSectionedMesh`, `GetSectionedMeshStatus`, `GetSlotCount`, `GetSlotState`, `FindSlotState`, `SetMaterialOverride`, `SetMaterialOverrides`, `ResetMaterialOverride`, `ClearMaterialOverrides`) with per-slot `InstanceOverride > ModelNode > MeshDefault` resolution, whole-component readiness (`GetVisualStatus`), and preserved legacy `PlayVisual` single-material behavior. [PlayLevel](../../../Framework/Source/GameFramework/Public/PlayLevel.h) exposes `FindPreparedModel`, `GetPreparedModelInfo`, and `CreateModel` via the lower-owned `IPlayLevelContentSession` seat without adding per-section entities, reflection, or ordinary native pointers. See [mesh and model authoring](../../Guides/mesh-and-model-authoring.md).

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md) and [production](../../../specs/015-mesh-model-composition/evidence/production.md).
