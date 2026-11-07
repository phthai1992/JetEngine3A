# 0027: Make PlayObject extensible through owned runtime components

- Status: Accepted
- Date: 2026-11-07
- Decision owners: GameFramework; SceneFramework/WorldLevelTool; World; ObjectRuntime; EngineRuntime; Launcher/FoundationHost; RenderCore/Renderer/Asset; project, build, validation and architecture owners
- Scope: reusable component authoring, runtime add/remove, ownership, dispatch, scene attachment, built-in mesh/camera adapters and versioned Level composition
- Supersedes: only the ADR-0008/0024/0025/0026 clauses listed below
- Superseded by: none

## Approval and authority

The requester explicitly changed the product direction on 2026-11-07: provide a
component system like Unreal's authoring model, with runtime addition and user
extensions, before building more sample content. That establishes the requirement;
it is not acceptance of the detailed contracts introduced by this document.

The repository owner / current task requester accepted this actual ADR on
2026-11-07 for every decision-owner scope listed above. The approval followed an
explicit question identifying this document and asking for acceptance of its full
current contents on behalf of those scopes. Exact response:

> Chấp thuận ADR-0027 cho toàn bộ phạm vi owner được liệt kê.

| Affected owner scope | Approver | Date | Evidence |
| --- | --- | --- | --- |
| GameFramework | Repository owner / task requester | 2026-11-07 | Explicit full-scope response above |
| SceneFramework / WorldLevelTool | Repository owner / task requester | 2026-11-07 | Same explicit response |
| World / ObjectRuntime | Repository owner / task requester | 2026-11-07 | Same explicit response |
| EngineRuntime / Launcher / FoundationHost | Repository owner / task requester | 2026-11-07 | Same explicit response |
| RenderCore / Renderer / Asset | Repository owner / task requester | 2026-11-07 | Same explicit response |
| Projects / build / validation / architecture | Repository owner / task requester | 2026-11-07 | Same explicit response |

Acceptance authorizes the target contracts, not a claim that components, Level-v3,
layout fit or platform/device verification are implemented. Feature 014 tasks
retain their separate implementation and evidence gates. Maintained contracts
must distinguish the accepted target from current executable behavior.

This acceptance supersedes only:

- ADR-0008's deferral of a generic component mechanism behind two implemented
  consumers beyond built-ins, for this L6 component feature. A documented product
  requirement for user-defined composition becomes its justification. Do not
  claim that proposed Health/Movement examples are already implemented consumers.
- ADR-0024 D1/D4/D5/D6/D8 where component APIs, combined dispatch, guarded
  admission, qualified borrowing and aggregate component limits extend PlayObject.
- ADR-0025's component non-goal and D2/D4/D6 only for Level-v3 component
  declarations, initial composition and the limits specified here.
- ADR-0026 D2 only to admit Level-v3 component-targeted viewpoints alongside its
  unchanged Level-v1/v2 behavior.

Retain entity storage, one World, accepted resource retirement, host containment,
the general two-implemented-consumer rule for other shared extraction, and every
unnamed predecessor clause. No constitution amendment or new module edge is
introduced. Acceptance requires synchronization of the ADR index, maintained layer/contracts,
module documentation, resource profile and verification inventory; do not rewrite
accepted predecessor bodies.

## Context

Current PlayObject has one backing Entity, implicit transform and optional
mesh/material visual. SceneObject permits data-only placement, but users cannot
add arbitrary reusable capabilities to an existing object through a supported
component contract. Multiple parts and cameras would otherwise become special
cases on PlayObject or bespoke project coordination.

A user-facing engine needs user-authored component types, multiple instances of
the same type, dynamic addition/removal, qualified lookup, predictable lifecycle
and authored configuration. Renaming a component to MeshInstance does not supply
these contracts.

Unreal supplies a useful distinction between actor ownership, component
capabilities and scene attachment. JetEngine already has a different answer for
identity, lifetime, configuration and render extraction. This proposal composes
those existing mechanisms rather than adopting UObject infrastructure.

## Decision drivers

- A user adds a new gameplay capability without modifying engine type switches.
- Component definitions can be reused across unrelated PlayObject classes.
- Data-authored and runtime-created components use the same dispatch and cleanup.
- Non-spatial behavior is independent of the transform attachment tree.
- Dynamic mutation during callbacks is deterministic and does not invalidate an
  active iterator, borrow or author stack.
- Renderer consumes technical snapshots and never traverses components.
- Scope, resource and configuration charges remain bounded in aggregate.

## Considered options

1. Continue adding fixed mesh/camera fields and per-capability methods to
   PlayObject. Rejected: project-defined Health or Movement still needs engine edits.
2. Expose only a fixed list of typed records. Rejected as the final authoring
   model: useful storage, but insufficient user extension and shared lifecycle.
3. Provide extensible L6 components with native identities and explicit codecs,
   using the existing World and services. Selected.
4. Adopt UObject/reflection/GC or a new generic ECS storage/runtime. Rejected:
   unnecessary for composition and inconsistent with accepted containment/storage.

## Decision

The following are accepted target contracts. API names and examples describe the intended
surface; they are not callable in the current checkout.

### D1 - Ownership and layer placement

GameFramework owns the component authoring model and dispatcher:

~~~text
ObjectRuntime::Object
  +-- PlayObject
  +-- PlayComponent
        +-- SceneComponent
        |     +-- StaticMeshComponent
        |     +-- CameraComponent
        +-- user HealthComponent, MovementComponent, ...
~~~

PlayObject and PlayComponent are sibling native object types. PlayComponent is not
a PlayObject, cannot be admitted as a Level population object and does not own a
second gameplay World.

Every component has exactly one immutable owning PlayObject, in the same World
and Level. An owner can have zero or more user components and more than one of the
same type. Transferring a component between owners is not supported.

The session ObjectTable remains the sole native object allocator/identity owner.
GameFramework controls logical parent ownership and admission/teardown ordering.
No per-PlayObject ObjectTable, global resolver or reference-counted ownership is
introduced. World continues to hold slot entities, never PlayComponent objects.

Responsibilities:

| Owner | Responsibility |
| --- | --- |
| GameFramework | user component classes, registration, ownership, checked access, dispatch, authoring facade and built-in adapters |
| SceneFramework | component data codecs, Level-v3 semantics and charged prepared composition |
| WorldLevelTool | host source parsing, validation, cooking and explicit migration |
| ObjectRuntime | unchanged domain-qualified identity/ClassInfo and initialized admission machinery |
| World | entity transforms/parent links, drawable values and extraction |
| EngineRuntime | existing phases, single World and checked native release safe points |
| Asset/RenderCore/Renderer/RHI/backend | existing content, residency, packets and GPU submission/retirement |

No World/Renderer-to-Framework dependency is permitted. Ordinary component headers
expose no native World, ObjectTable, EngineRuntime, RHI or backend pointers.

### D2 - Native identity, type registration and authoring extension

PlayComponent derives from ObjectRuntime::Object and uses the existing ClassInfo
and explicit declaration macros. Its final admission/request hooks require
matching private component/owner binding, as PlayObject already does.

RegisterComponent<T> in OnConfigure registers a concrete runtime class. The
existing 128-type ceiling is shared across PlayObject/component types including
built-ins. Registration copies descriptors; class metadata/factory functions are
process-lifetime borrows. Constructors copy supplied settings only and have no
gameplay authority.

SceneFramework additionally accepts explicit ComponentTypeCodec descriptors:
stable type key, dataVersion, ClassInfo, pure decode/dependency functions and an
owner-thread construction function. Native ClassInfo names are not persistent
type identity. Runtime-only C++ types need no data codec; a type used in a Level
must have a compatible registered codec in both cooker/checker and application.

Users implement new behavior by subclassing PlayComponent or SceneComponent,
registering the type and, when needed, supplying a codec. No engine-owned list of
Health/Movement names or property reflection is added.

### D3 - Public add, inspect, borrow and remove surface

PlayObject provides:

- AddComponent<T>(ComponentSpawnDesc, constructor arguments), returning a result
  and inert PlayComponentRef.
- InspectComponent(ref), FindComponent<T>(ref) and FindComponentByKey<T>(key).
- FindComponents<T> copying refs into caller-provided bounded storage, reporting
  required capacity rather than clipping results.
- RequestRemoveComponent(ref, removalPolicy) and GetRootComponent().

A component exposes its inert owner ref, checked owner access, its own removal,
update control, input and the same checked World/Level/manager capabilities
through that owner's scope. Managers use an owner borrow; no global component
directory is needed.
It also exposes same-owner component inspection/lookup/list facades, so startup
peer access does not require borrowing a Pending owner. These preserve the
component issuer and do not grant broader owner authority.

ComponentSpawnDesc contains a unique owner-local key and update flag, and optional
scene placement (parent ref/local transform). Scene placement is invalid for
non-spatial types. A missing parent for an ordinary scene component means the
owner's root. Keys are stable authored identifiers, distinct from display names:
ASCII [a-z][a-z0-9_]{0,63}. Internal keys beginning with @ are reserved.

PlayComponentRef contains the native component ObjectId and qualified owner
PlayObjectRef. It owns/pins nothing. Find returns a move-only checked borrow only
for compatible Ready components; Pending/Ending/Expired return copied state with
no borrow. Malformed/foreign/wrong-owner/type-incompatible references reject.
Closed owner scope returns Cancelled; wrong-thread use returns ThreadViolation.

Borrow.Use revalidates type, component generation, owner, Level/World generation,
the issuing invocation and the outer candidate/cleanup ceiling. A returned C++
reference cannot escape Use. No arena slot is allocated for every copied ref or
borrow; use the owner's existing application-root validation mechanism.

~~~cpp
// Intended API shape, executed in an authorized gameplay callback.
ComponentSpawnDesc description;
description.key = "health";
description.updateEnabled = false;
auto added = AddComponent<HealthComponent>(description, HealthSettings{100});
if (!added) return added.result;
healthRef_ = added.component; // Pending; no immediate ready-object access.

// A later callback reacquires checked access.
auto health = FindComponent<HealthComponent>(healthRef_);
if (!health) return health.result;
if (health.state == PlayReferenceState::Ready)
    return health.borrow.Use([](HealthComponent& c) { return c.ApplyDamage(10); });
~~~

The actual implementation must not expose examples where a Pending ref behaves
like a usable pointer. Direct native creation/external registration of an
unbound component and ordinary direct deletion remain unsupported.

### D4 - Ownership tree and scene attachment are separate

All components are owned directly by PlayObject; scene parenting never transfers
ownership. A behavior component has no transform or backing Entity.

~~~text
Car : PlayObject                         Scene attachment
  owns HealthComponent                  @root : SceneComponent
  owns MovementComponent                  +-- body : StaticMeshComponent
  owns @root                              |     +-- camera : CameraComponent
  owns body                               +-- wheel_fl : StaticMeshComponent
  owns wheel_fl
  owns camera
~~~

An automatic reserved SceneComponent named @root wraps the existing PlayObject
backing Entity. It is counted and typed like other components, but cannot be
removed, renamed or reparented independently of the owner. It adds no second root
Entity. Owner GetTransform/SetTransform continue to operate on this Entity.
Replacing the root role with another component is deferred; an identity-local
mesh child supplies the same placement behavior in this first contract.

Other SceneComponents have their own World Entity and local transform. AttachTo
supports KeepLocal and checked KeepWorld. Reject cycles, invalid/Ending parents,
foreign owners, cross-Level attachment and non-scene parents. KeepWorld rejects a
non-finite/non-invertible parent placement without changing either relationship
or placement. KeepWorld also rejects a local result that would require shear:
the existing TRS storage is not expanded to arbitrary affine placement. The old
native SetParent operation retains its local-preserving
meaning; any additional technical World helper must use engine-owned values.

Topology mutations queue for the next managed boundary; transform writes in an
authorized Ready callback dirty the World for same-frame settlement/extraction.
Only the owner thread applies scene changes. KeepWorld uses settled world
placement at apply time, not a promised capture of the call-time pose.

AttachTo returns an accepted operation token; acceptance is not successful
application. Each scene-component record retains at most one pending topology
operation and its last copied outcome (Queued/Succeeded/Failed/Cancelled, result
code and nonreused sequence). An exact-token query uses component generation and
sequence; admitting the next operation evicts the earlier terminal outcome and
old queries return NotFound. A second distinct operation while one is pending
rejects; no implicit retries or unbounded command history. Parent closure cancels
or rejects application without partially changing the graph. This status storage
is charged to component metadata, not the Level request history.

Root replacement, cross-owner attachment, sockets and skeletal attachment need
separately scoped decisions.

### D5 - Admission, default composition and callback mutation

Reserve component metadata, native requested bytes, pending/command capacity,
owner association and key before calling a component constructor. Rejection
publishes no ref; constructor/binding failure unwinds reservations and burns the
native candidate generation using the existing initialized-create protocol.
For owner plus root, reserve both first and admit sequentially: ObjectTable's
guard forbids nested creation inside the owner's binder. If the second native
admission fails, retain provisional owner bookkeeping/charges until certified
native reaping and return no public owner ref.

Add a default-success PlayObject OnCompose(ComponentBuilder&) hook. It runs once
after root binding and before component/owner Prepare, with a limited builder
that can add/configure default components but cannot issue gameplay/Level travel
commands. Constructors still have no authority.

Authored declarations and OnCompose additions form one bounded initial owner
composition. Duplicate/reserved keys reject; there are no implicit overrides.
Validate parent/type/dependency graphs before any component Prepare. Initial
composition is part of the existing required-population activation transaction.
Template inheritance and per-instance patching of class-default component
settings are not supplied by duplicate-key declarations; explicit settings can
be passed through the owner codec/constructor to OnCompose. A general component
override/prefab inheritance format is a later authoring feature.

Pure preflight accounts for declared component/config expansion. OnCompose
code-generated members cannot be predicted by inspecting ClassInfo: each such
addition reserves before its own constructor. Failure after certified old-World
close follows the existing safe worldless recovery contract; it does not promise
to restore old gameplay or to preflight arbitrary user code without running it.

Ordinary AddComponent returns Pending. At the next existing managed OnTick
boundary, before game/owner/component updates, take a fixed creation cohort,
apply eligible topology work and run Prepare/Start. This does not add or reorder
EngineRuntime phases. Callback-created additions cannot recursively join the
cohort being dispatched. Candidate-origin work remains buffered until commit and
a later permitted boundary, or is cancelled with rollback.

No user hooks run synchronously inside AddComponent, Find/Use or removal. Ending
and borrow invalidation can be immediate, but actual stop/release waits for all
outer author/visitor stacks to unwind.

### D6 - Lifecycle, tick and failure

PlayComponent has the same five author hooks as PlayObject: OnPrepare,
OnStart, OnUpdate(deltaSeconds), OnStop(reason), OnRelease. Prepare/Start
readiness also provides instance registration; no independent register/unregister
toggle or second overlapping author hook sequence is added.

For one initial owner:

1. Bind root, decode/compose and validate the finite component graph.
2. Prepare components parent-first, then stable creation order for ties.
3. Invoke owner OnPrepare. Ordinary additions from here belong to a later cohort;
   required default members belong in OnCompose or the authored declarations.
4. Preserve the native BeginPlay-once boundary.
5. Start prepared components in the same order, then owner OnStart.
6. Publish only after the existing required Ready/settlement transaction succeeds.

Prepared components are still Pending to ordinary Find; owner OnPrepare cannot
borrow them as Ready. Supply their initial settings through composition and use
owner OnStart for coordination after all its initial components have started.
A component OnStart may observe only peers already Ready in the stated order;
there is no implicit arbitrary dependency/tick graph.
Before publication, this Ready access is restricted to the exact same-owner
Start/candidate callback ceiling. It does not make components Ready to unrelated
observers or grant ordinary borrowing of a Pending owner.

For a dynamic component on an already playing owner, run its Prepare and Start
at its eligible boundary; the owner is not restarted.

Tick order is owner OnUpdate followed by Ready, update-enabled components in
stable creation order. Owner updateEnabled only gates owner OnUpdate; each
component has an independent update flag, default false. Owner Ending or Level
unpublication stops all eligible owner/component updates. Removing a peer before
its turn makes it ineligible. Failed component updates are contained/reported
without replay; independent eligible peers can continue.

Initial required composition failure rolls back the owner/required initial
population. Dynamic Prepare/Start failure ends the new component without
restarting its owner. A failed non-root scene component ends its owned attachment
subtree; failure of the reserved root ends the owner. Unsafe native cleanup
retains owners and blocks progress under the existing releaseReady contract.
Owner/game callback errors retain their existing severity and closure semantics.

Entered Prepare pairs with Release; successful Start pairs with Stop. Latch
attempts before author entry, catch exceptions at the dispatcher and never invoke
hooks from native destructors.

### D7 - Removal and shutdown ordering

Removing a non-spatial component ends only that component. Removing a scene
component with children requires explicit Cascade; RejectChildren rejects
unchanged. Cascade includes same-owner attachment descendants and pending
descendants; it does not destroy the owning PlayObject. The reserved root rejects
removal; RequestDestroy on the owner closes the complete ownership set.

On accepted removal, reserve bounded teardown work before marking the finite
target set Ending, stop further update/extraction and invalidate ordinary borrows.
Repeated removal is idempotent; the first ending cause remains fixed.
Keep the owner-local key and native/component reservations until certified native
reaping. Remove followed by Add with the same key in one callback rejects rather
than reusing a live/Ending identity. Only a later completed removal permits a new
generation under that key; old refs never bind to it.

For owner/Level/session close, end all members before dispatch:

- Stop owners in existing reverse admission order; within each owner, Stop the
  owner first, then components child-first/reverse creation order.
- Finish every required Stop in the closing cohort before any Release.
- Release components child-first with @root last, then owner OnRelease.
- Detach technical state, certify managed/native readiness, and let the existing
  DeferredRelease/checked transition path release native objects and entities.

Stop offers restricted cached/inspection/removal access; Release offers no World
commands. A component cannot revive an Ending owner or acquire wider authority
through a saved owner/manager view. Native/fence failures retain storage for
certified retry; hook attempts never replay.

### D8 - Built-in mesh and camera components

StaticMeshComponent derives from SceneComponent. Its first adapter uses current
mesh/material AssetIds, visibility and per-content readiness. Multiple components
can reference shared assets; they do not own asset bytes or native GPU objects.
Owner visibility gates all its mesh components without changing their local
visible/update flags.

Component foundation initially supports the existing whole-mesh/single-material
render contract. Multi-section geometry and material-slot overrides are the next
feature, before general model import; do not advertise them as already supported
by this ADR or emulate material slots by silently dropping geometry.

CameraComponent derives from SceneComponent and stores perspective lens settings.
Add a checked PlayWorld camera-target operation accepting a CameraComponent ref.
It selects a view; adding a camera alone does not make it active. Existing
EngineRuntime ViewpointDesc remains the technical entity/lens seat.

On removal/unpublication of the active camera, clear the selection and produce
the existing defined empty render scene. No arbitrary fallback to another camera
or survivor camera change during additive activation. A main's explicit initial
selection participates in its publication transaction.

Legacy PlayViewpoint and PlayObject visual APIs remain supported:

- Existing owner transform/viewpoint continues to use its backing root Entity.
- Existing root visual remains a clearly isolated compatibility path. New
  component-authored objects use StaticMeshComponent, not a second mirrored mesh.
- SetVisual/ClearVisual/GetVisualStatus affect that legacy root visual only;
  they do not rewrite all child components.
- No duplicate rendering, new per-component Asset scope, forced WaitIdle or
  inference of display Ready from object/CPU readiness.

### D9 - Versioned data authoring

Introduce Level semantic schema 3; do not reinterpret Level-v1/v2 bytes. Each
object retains its local UUID/type/dataVersion/placement and may declare an
ordered component array with unique local key, stable component type key,
dataVersion, update flag, validated data and optional scene placement.

Scene placement names a scene parent by owner-local key, with @root as the
reserved implicit parent. Non-spatial records cannot contain placement. Reject
unknown types/versions, duplicate/reserved keys, dangling or non-scene parents,
cycles, invalid transforms and unqualified asset dependencies before constructors.

New v3 object records do not mix the legacy object visual field with explicit
mesh components. A v3 main viewpoint identifies owner object UUID and component
key; lens settings belong to CameraComponent data. No duplicated lens fields or
automatic camera selection. Main-only opening/viewpoint rules remain unchanged.
The saved key must target a camera explicitly declared in the source owner graph,
not an opaque OnCompose-only member, so pure preflight can validate it.

Pure component codecs collect direct dependencies and allocate settings through
the existing PlanDecodeContext. Aggregate owner-plus-component expansion must fit
the shared plan pool and native limits before required population construction.
Constructors copy settings; no plan-backed pointer escapes.

Keep JETCOOK1 technical payloads/AssetKind/DEPS machinery and the explicit
semantic-version ContentKey recipe. Teach the semantic decoder/cooker/checkers
schema 3, not runtime TOML. Existing v1/v2 and eager/Legacy compositions stay
readable. Any migration is explicit, guarded and leaves source history intact.

### D10 - Bounds and compatibility costs

Accepted target component admission ceilings: 8192 live/pending components per World,
including roots, and 64 components per owner including its root. They are limits,
not performance claims or multiplied per-Level allocations.

Preserve existing 2048 owners, 4096 aggregate commands, 128 aggregate native types,
64 visual tuples/files, two shader recipes, 4 MiB Framework metadata, 8 MiB native
requested object/component bytes and 64 KiB per native object/component. Pending
object/component preparation and topology/teardown work have explicit aggregate
ceilings and share admission/command reservations; none is an unbounded callback
list. A component constructor is not entered after capacity rejection.

Reserve owner and automatic-root resources atomically. Components with Entity
state also count against transform capture/settlement limits. The implementation
must show these requested structures fit the unchanged metadata/resource profile
before adoption; a larger allocation budget requires a separately reviewed
profile/decision change, not silent growth.

The existing unique 4 MiB source plan pool, 64-slot validation arena and 16 Level
groups are not duplicated per component. Count new component config and native
expansion in their existing aggregate budgets. Terminal epoch reserves must cover
owner plus component Stop/Release attempts with overflow-safe checked arithmetic.

ClassInfo/ObjectId/EntityId layout and public math/Forge boundaries stay unchanged.
New virtual author/API contracts require same-source Windows/Android rebuilds;
mixed old/new component binaries are unsupported. No Unreal ABI compatibility is
claimed.

### D11 - Integration seats and observable evidence

Callback origin and every issued facade retain the qualified component issuer
as well as owner identity. Validate both captured and current outer issuer;
mapping a component callback to its owner alone would allow authority recovery
after self-removal.

The Host content interface gains a default-compatible startup selection method:
legacy providers still return owner/lens, while v3 carries owner plus component
key until the complete initial graph has started. Native ViewpointDesc remains
unchanged.

Extend existing copied content statistics with component/pending/ending/retiring
counts and shared command usage, preserving meanings of existing fields. These
are actual store observations, not inferred counts from a probe's own loop.

General component failures retain compact code/stage and bounded shared detail.
Add a default-compatible RecordCritical diagnostic seat for required failures/
witness groups. Preserve existing Core stage/message/ring capacities and use
complete correlated parts; loss never becomes a passing observation. Component
diagnostic query uses copied values and cannot revive a removed issuer.
Correlated diagnostic groups use registry domain plus a session-monotonic failure
serial, never reset on World travel or wrapped at exhaustion. Every retained
part carries that key, so old/new error fragments cannot fabricate a complete
observation.

For opt-in production validation, append componentProbe=false to SourceBootOptions
and the private bootstrap path. Use existing private diagnostic-flag adaptation
for JETENGINE_COMPONENT_PROBE / debug.jetengine.component_probe; do not add native
includes or enable it in ordinary shipping startup. Simultaneous old resource and
new component probes reject rather than changing the meaning of old evidence.
This observation seat does not introduce a new gameplay owner or lifecycle phase.

## Rationale

Extensibility is now an explicit engine product requirement rather than a
speculative extraction. Reusing native identity and safe-point ownership keeps
the component system focused on authoring and dispatch. Keeping transforms and
render values in World avoids replacing a working technical runtime with a new
ECS or exposing a gameplay graph to Renderer.

Default composition plus deferred runtime admission supports both data-driven
objects and dynamic gameplay without unsafe constructor authority or synchronous
callback recursion.

## Consequences

### Positive

- User components plug into PlayObject without modifying engine type switches.
- One object can combine behavior, multiple mesh parts and independent cameras.
- Data and runtime paths share identity, lifecycle and cleanup.
- No new engine module, native backend exposure, GC or property reflection.

### Negative

- Dispatch, component codecs, failure ordering and compatibility become more
  complex and require independent contract tests.
- Root wrappers consume bounded native objects/metadata even on legacy managed
  objects; allocations must be measured and charged.
- The first component feature is not full Unreal parity: root replacement,
  cross-owner attachment, arbitrary dependency/tick graphs, material sections,
  editor UI, networking and runtime save-state serialization remain separate.

### Follow-up work

1. Synchronize only the exact accepted authority changes above.
2. Specify and implement generic ownership/registration/checked access first.
3. Implement lifecycle, dynamic mutation and SceneComponent graph.
4. Add mesh/camera adapters and prove old visual/viewpoint compatibility.
5. Add Level-v3 codecs/cooking and real user-defined component consumers.
6. Continue material sections/model composition, import/reimport and project tools.

## Validation

Required tests and observations before this feature can close:

- Two independent project-owned user component types beyond built-ins. Exercise
  reuse across different owner classes and runtime add/remove, not engine
  hardcoded dispatch or two renamed copies of the same demonstration.
- Registration, duplicate keys, multiple instances/type, wrong-type lookup,
  Pending/Ending/Expired, foreign owner/World/Level, ABA reuse, borrow escape,
  wrong-thread and candidate/cleanup ceilings.
- Constructor/binder/Compose/Prepare/Start/Update/Stop/Release errors and
  exceptions; exact once-only hooks, first cause, Stop-before-Release and
  unsafe-cleanup retention.
- Add/remove self and peers inside callbacks/borrow visitors; finite cohorts,
  deferred preparation, no owner restart and no iterator invalidation.
- Scene attachment cycles, KeepLocal/KeepWorld, singular parents, reserved root,
  apply-time pose semantics, operation outcome/eviction, cascade/reject-child
  removal, key reuse and owner/Level/session closure.
- Multiple mesh components share assets, owner/local visibility is independent,
  active cameras can be changed/removed, and surface reload preserves components.
- Level-v3 round-trip/canonical wire/dependencies, malformed/unknown component
  data rejected before constructors, exact shared-pool accounting, explicit
  old-schema migration and continued v1/v2/Legacy/eager support.
- Every capacity and terminal-counter ceiling rejects before partial publication;
  native requested/metadata/capture/plan bounds retain their actual meanings.
- Same-source Windows and Android build/contracts, proportional module/integration
  suites and real production visual/resource observations for the selected device
  scope. Compilation does not establish device execution or physical ARM64.

No verification result is claimed by writing this ADR.

## Migration or removal strategy

First accept and synchronize the documented boundaries. Keep existing public
visual/viewpoint behavior behind the explicit compatibility lane while new
authoring uses components. Preserve old cooked semantics and introduce v3 through
the real host/runtime decoders together.

Before removing compatibility APIs, identify all authored/runtime consumers,
provide an explicit migration and recook path, preserve IDs where promised, and
record a separate accepted removal decision. Never silently reinterpret old
Level assets or rewrite original approvals/evidence.

The in-place Level upgrade uses a distinct migration-plan/receipt/journal
SchemaVersion=2 with Operation=LevelUpgradeV3. Existing schema-1 World-to-Level
validators, new-ID rules and nonexistent-destination guards remain unchanged.
Cross-operation replay rejects; only file/hash/locking/publication primitives
are shared after the corresponding typed validation.

## Revisit conditions

Observed content exceeds the declared aggregate limits; cross-owner/socket/root
replacement is needed; native type hot reload or persistence is required;
parallel ticks need a dependency graph; custom rendering/physics adapters need
new lower contracts; or current ObjectTable/borrow ownership cannot support the
measured workload.

## References

- [Constitution](../../../.specify/memory/constitution.md).
- [ADR-0008](0008-handle-based-entity-core.md), [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md), [ADR-0025](0025-authored-worlds-and-additive-levels.md), [ADR-0026](0026-level-centric-management.md).
- [Gameplay lifecycle](../Contracts/gameplay-lifecycle.md), [World](../../../Engine/Source/Runtime/World/README.md), [ObjectRuntime](../../../Engine/Source/Runtime/ObjectRuntime/README.md).
- [Public PlayObject](../../../Framework/Source/GameFramework/Public/PlayObject.h), [existing dispatch](../../../Framework/Source/GameFramework/Private/PlayDispatcher.cpp), [explicit codecs](../../../Framework/Source/SceneFramework/Public/WorldTypeRegistry.h).
- [User workflow roadmap](../../Plans/engine-user-workflow-roadmap.md).
- [Unreal Components](https://dev.epicgames.com/documentation/en-us/unreal-engine/components-in-unreal-engine): reusable component capabilities, spatial versus non-spatial components and explicit registration.
- [Unreal Actor Lifecycle](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-actor-lifecycle): composition/initialization before play, and teardown after logical ending. JetEngine retains its own hooks and lifetime machinery.
