# GameFramework

Scope: implemented module contract. Owner: GameFramework. Reviewed: 2026-11-07.

GameFramework provides PlayGame/PlayObject/PlayWorld/PlayLevel and the private session
adapter. Ordinary authoring headers avoid native World/store/render roots; Host
integration is separate. Register each concrete class in OnConfigure; constructors have
no gameplay authority.

Prepare uses validated settings, Start follows BeginPlay, Update receives delta, then
Stop/Release are once-only with every Stop before Release. Update defaults off;
visibility and updates are independent. Use Find<T> checked borrows only within the
issuing callback.

Reacquire GetLevelManager each invocation. Session state survives main opens; object
refs never rebind. No second simulation owner, global resolver or reference counting.

Detailed behavior: [maintained contract](../../../Docs/Architecture/Contracts/gameplay-lifecycle.md).

## Module ownership

GameFramework owns the accepted PlayObject/PlayWorld/PlayGame authoring layer
and private native session adapter. The Engine retains its single World and
ObjectTable ownership. Concrete rules stay in Projects. The application source
owns a fixed no-RC validation arena and outlives supported uses of copied views.
No global provider, reflection, GC or simulation container is added.

## Module contract

The public [PlayObject](Public/PlayObject.h), [PlayGame](Public/PlayGame.h),
[PlayWorld](Public/PlayWorld.h) and [PlayLevelManager](Public/PlayLevelManager.h)
define ordinary authoring. Use the linked current gameplay/Level contracts for
invocation ceilings, once-only hooks, borrows and release certification.

## Module errors

Every operation returns RuntimeResult or a result structure whose non-result
fields are usable only on success. Check it before using the output. Callbacks
return errors; exceptions are contained at the adapter boundary. Failed object
updates end that object and let peers continue. Failed game/manager callbacks
close the logical population and report the original error. Checked native
cleanup can retain ownership until release is safe. Destructors dispatch no
gameplay callbacks.

## Module compatibility

[ADR-0024](../../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md)
authorizes this module and the Engine seats while preserving
[ADR-0007](../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)
World ownership. Legacy factories/classes remain supported. New source/ABI
contracts require complete same-source Windows/Android rebuilds. PlayObjects
is opt-in; its tests and evidence cannot be replaced by Legacy results.

## Accepted component target (implementation pending)

[ADR-0027](../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
authorizes PlayComponent, scene/mesh/camera adapters, qualified refs/checked borrows
and runtime composition here at L6. Components are native Object siblings of
PlayObject in the session table, with immutable owner/World/Level; @root borrows
the owner Entity. OnCompose precedes parent-first component Prepare/Start and
owner hooks; ordinary Add returns Pending for a later managed OnTick cohort.
Combined close completes every Stop before component Release/root last and owner
Release. Keys/charges persist until certified reaping.

Every facade intersects component/owner issuer with the current callback ceiling;
self-removal cannot recover rights through saved views or owner/game getters.
Existing metadata/native/command/type/resource budgets include roots in aggregate.
Windows/Android layout fit gates adoption. Current owner visual/lens APIs remain
compatible. See maintained [gameplay](../../../Docs/Architecture/Contracts/gameplay-lifecycle.md)
and [resource](../../../Docs/Validation/resource-budgets.md) targets. Component
declarations, fixed storage, admission/lookup, initial dispatch and ordinary-add
cohorts, runtime removal and lifecycle failure/cleanup containment are present.
Checked scene operations are implemented by T051–T058. Mesh/camera adapters are
implemented by T059–T069. The default-compatible Host composition/view-selection bridge is implemented by
T075-T076. Full acceptance remains Feature 014 work.

## Component foundation (T004–T012)

[PlayComponentTypes](Public/PlayComponentTypes.h) defines copied keys, qualified
refs, descriptors and copied outcomes. Component/scene/builder/borrow headers
declare the authoring surface; the implemented slice is listed below.
Unbound native component admission rejects. Default hooks return Success and
native destruction dispatches no lifecycle. Private fixed component/mutation/order/
owner-link arrays are owned by PlayWorldState, with no per-component arena slot.

Component work uses the owner's tagged command buffer and creation/boundary
counters. Fixed keys stay reserved through Ending/Retiring. RequestedBytes counts
aligned arrays and adapter storage before game/provider creation; content admission
also includes its factory/session reservation, source and lease wrapper. Native
payloads and the distinct fixed application arena/plan pool retain their existing
budget meanings. No component native payload is admitted by this foundation.

PlayLimits adds 8192 total/64 per-owner component ceilings and lowering controls
for creation, boundary, operation and Level limits (16 by default). The arena and
factory use checked R = 2*(maxObjects+maxComponents)+8+3*maxLevels. Level cleanup is
prepaid for the entire configured ceiling, so Level acquisition/recycling does
not double charge it. Arena-only counter tests can set maxComponents and
maxLevels to zero; actual owner admission always requires root capacity.
Captured component issuers retain both native identities and
their callback epoch through getters; validation intersects the current outer
issuer without allocating another scope. Functional component paths remain gated
by the later story tasks. G1 measurements/results are recorded in
[layout accounting](../../../specs/014-playobject-components/evidence/layout-accounting.md).

## Component admission and lookup (T013–T020)

RegisterComponent<T> and explicit RegisterComponentClass share the owner type
budget; automatic SceneComponent root metadata consumes one shared type entry.
Each concrete template type declares its own metadata. Constructors have no
gameplay authority. Owner admission checks owner plus root count/bytes/sequences
before construction and admits them sequentially outside the native binder.
Failed second admission returns no owner ref and retains provisional charges
until certified native reaping.

OnCompose receives a limited ComponentBuilder before owner Prepare. Its adds
copy keys/settings and return Pending refs without author hooks. Root,
ReferenceByKey and SetScenePlacement configure the finite same-owner initial
graph; reserved-root edits, duplicates and cycles reject. Ordinary gameplay
operations remain forbidden in Compose. PlayObject AddComponent also returns
Pending. Initial compositions now run component Prepare/Start parent-first,
then the corresponding owner hook. Prepared remains Pending; owner Start can
borrow its already-started defaults before publication. Positive-delta updates
run owner first, then independently enabled components in creation order.
Zero-delta boundaries apply requested update-flag changes without updates.
Ordinary additions to an already prepared owner run through the frozen managed
OnTick cohort described below.

Owner and sibling facades support InspectComponent, typed FindComponent,
FindComponentByKey and bounded FindComponents. Lists include @root and Ending
records in creation order, with unchanged output on insufficient capacity.
Borrow Use revalidates exact component/owner identity, invocation, thread and
captured/current issuers. Initial hook execution and same-owner Ready borrowing
now have real dispatch tests, alongside the earlier isolated phase controls.
Initial close stops owners then their components, completes Stop passes before
Release, and releases components child-first/root last before the owner.
Runtime removal is implemented by the US2 checkpoint below. Complete failure
containment/retry and checked scene operations are documented in their checkpoints below.

## Component diagnostics and authoring checkpoint (T021–T025)

GetComponentDiagnostic copies same-owner identity/key/type, compact last failure
stage/code, first ending cause and available shared-detail identity. Ending members
can be inspected until reaped; no native instance pointer is returned. Only the
existing two World first-failure/cleanup summaries retain detail, extended with
World-owned component witnesses; member records remain at most 160 bytes.
An absent authored codec key is an empty copied key. A later error that no longer
has shared detail reports detailRetained=false and failureSerial=0.

Component failures emit critical groups with at most 16 parts, UTF-8 payloads at
most 48 bytes, and the unchanged 31/95-byte Core stage/message limits. Every part
carries g=<registry-domain-hex>:<session-serial-hex>;p=<index>/<count>;.
Concatenate payloads by index: the v=1 header records stage/code/reason and byte
lengths k/t/l/m, followed by owner/component identities and key/type/stage/message.
The session adapter owns the nonwrapping serial across World travel. Invalid UTF-8,
capacity or serial exhaustion emits Component.Loss; missing/conflicting parts and
sink retention/export loss invalidate observations. Returned/copied failures stay
available independently; detailRetained never certifies external export retention.

The ordinary-header checker compiles component-authoring.cpp and rejects
invalid-component-inherited-metadata.cpp, invalid-component-native.cpp and
invalid-component-unbound.cpp. They verify concrete metadata declarations, absence
of native gameplay access and private binding authority. Both project samples use
these public APIs without engine type switches. Scoped execution and remaining
limits are recorded in [US1 evidence](../../../specs/014-playobject-components/evidence/us1.md).

## Runtime addition and component access (T026–T031)

Ordinary AddComponent reserves the existing shared command allowance before
construction and returns Pending without running author hooks. BeginFrame freezes
the eligible creation sequence/boundary. Candidate due work retains its command
reservation until publication and its permitted boundary. Dynamic components
Prepare/Start parent-first before game OnFrame, including zero-delta ticks, without
restarting their owner. Work created by those hooks, OnFrame or Update waits for a
later cohort. Scene additions allocate their own Entity at Prepare, not at Add.

Reference/GetOwnerRef/GetKey return copied identity/key values, granting no
authority. FindOwner returns a Ready-only checked owner borrow. Component World,
Level, input and manager getters retain the receiver's full identity and epoch;
derived Level/owner borrows preserve it too. Active nested visitors intersect
their captured issuers with the outer callback through call-stack guards, without
heap allocation or extra arena scopes. Ending either issuer or owner cancels
ordinary access; wrong-thread calls reject before provider reads.

The original addition/access scope and its then-disabled removal tests are
preserved in [checkpoint evidence](../../../specs/014-playobject-components/evidence/runtime-add-access.md).

## Runtime removal and mutation (T032–T037)

PlayObject::RequestRemoveComponent and PlayComponent::RequestRemove reserve the
shared command capacity before immediate logical Ending. Ordinary access, saved
facades and updates expire immediately; repeating removal reports AlreadyEnding
and preserves the first cause. Removal never dispatches hooks on the caller or
Borrow.Use stack. Pending cancellation skips unentered hooks. Entered Prepare
requires Release; successful Start requires Stop, including self-removal in Start.

Behavior removal affects one member. Scene removal rejects children by default;
Cascade reserves the complete current/Pending subtree atomically and leaves
independent peers/owner alive. @root cannot be removed. Component Stops, including
further removals requested in Stop, finish before Releases. The idle managed
boundary detaches non-root Entities child-first and queues native destruction.
Retiring records retain keys/bytes until the exact native identity is absent;
generation-checked reaping clears links, topology storage and queued record work
before reuse. Owner bookkeeping survives until its component records are reaped.

Desired update flags apply at the next boundary. Positive-delta traversal uses the
frozen creation sequence, independently of the owner's update flag; peers removed
before their turn are skipped. Zero-delta ticks still drain lifecycle work.
Removal/access/100-cycle and rollback tests run unconditionally on both native
graphs. Scoped receipts and remaining US3/production exclusions are recorded in
[runtime mutation evidence](../../../specs/014-playobject-components/evidence/runtime-mutation.md).

## Component lifecycle and certified close (T038–T047)

Initial composition validates the graph before parent-first component Prepare,
owner Prepare, native BeginPlay, component Start and owner Start. Required
population publication remains atomic. Only the same owner's Start or a later
component Start may borrow an already-started peer before publication.
Removing the owner in a component hook skips owner hooks not yet entered.

Dynamic Prepare/Start failure ends the new member. Scene Update failure ends
its admitted subtree, including Pending descendants; root failure ends its owner.
Independent eligible peers continue. First ending causes remain fixed.

Close completes the finite global Stop pass before any Release: each owner Stop
precedes child-first/reverse-creation component Stops. Component Release is
child-first with root last, followed by owner Release. The root wrapper borrows
its Entity; only owner detach destroys it. Entered Prepare requires Release;
successful Start requires Stop. Attempts latch before author entry and never replay.

Checked cleanup separates reported error from releaseReady. Unsafe native close
retains World/native identities and charges; Tick rejects before cohorts, Frame,
updates or staged intent flush. Shutdown retains the provider/lease until safe
close. Completed author errors survive retry. Surface reload preserves component
identity/state; owner/Level/World/session close expires only its scope. Native and
project fixtures, limits and remaining delivery scope are recorded in the
[lifecycle evidence](../../../specs/014-playobject-components/evidence/lifecycle.md).

## Scene placement and attachment (T051–T058)

SceneComponent reads copy current local/world placement and parent identity.
Writes affect World in the same callback; @root reads/writes the owner's existing
placement. Ordinary members own distinct same-Level Entities. Compose-only
SetScenePlacement configures the finite Pending graph before any Prepare.
Stop/Release read final placement frozen at logical Ending. Rejected reads leave
outputs unchanged; component and outer issuer checks still apply.

AttachTo accepts same-owner scene parents (empty means @root), rejects root edits,
self/cycles and Ending participants, and reserves the shared command allowance.
BeginFrame applies the frozen work before author hooks, revalidating native and
qualified identities. KeepLocal preserves local TRS; KeepWorld uses settled
apply-time poses through World::TryReparent and rejects shear atomically.
No private executor is exposed to Framework.

One pending operation is allowed per component. Tokens are monotonic and qualified
by the complete component identity. QueryComponentOperation copies Queued,
Succeeded, Failed or Cancelled, including retained Ending targets without a borrow.
Only a new accepted operation evicts a terminal result; rejected requests preserve
it. Parent/target close cancels pending work. Reaping expires old tokens permanently.
Scene removal atomically rejects children or cascades current/Pending descendants,
preserving independent siblings and owner. See [scene evidence](../../../specs/014-playobject-components/evidence/scene-attachment.md).

## Mesh and camera adapters (T059–T069)

[StaticMeshComponent](Public/StaticMeshComponent.h) owns a whole-mesh/material
pair and local visibility. Constructor StaticMeshSettings copies both values;
Prepare validates them before author entry. SetVisual changes a complete pair;
SetMesh/SetMaterial require the opposite valid selection. Empty pair clears it.
Owner visibility gates every mesh while retaining each local flag/selection.
Parent mesh visibility does not change children. Showing restores native content
before setting drawable. Legacy owner visual APIs affect only the root lane.
All selections, including hidden/retiring members and legacy visuals, share the
existing 64-tuple ceiling. Shared tuples count once; no component owns an Asset
scope. GetVisualStatus uses the owner's existing qualified content observation;
gameplay Ready does not imply display readiness.

[CameraComponent](Public/CameraComponent.h) copies CameraSettings (FOV 1, near
0.1, far 1000 by default). Prepare/writes require finite 0 < FOV < pi and
0 < near < far. PlayWorld::SetCamera explicitly selects a Ready camera with an
invertible current pose. Adding/configuring never takes over. SetViewpoint and
SetCamera replace each other's selection; ClearCamera/ClearViewpoint clear both.
Public global view changes reject candidate and cleanup ceilings. Only the
private Host main-startup helper may stage a started camera before publication;
the authored key bridge is implemented by T075-T076. Invalid/Ending/unpublished
camera targets clear to an empty view with no fallback. Visibility and surface
reload do not change camera identity/selection. Native Entity/lens and render
snapshot contracts stay unchanged. See [scoped evidence](../../../specs/014-playobject-components/evidence/mesh-camera.md).

## Component census and consumer probes (T086–T092)

Copied PlayContentStatistics reports actual non-reaped component records, including
roots. pendingComponents counts Pending and Prepared; endingComponents and
retiringComponents distinguish logical close from retained native ownership.
componentCommands counts tagged component work in the existing shared queue.
Manager and game statistics use the same checked adapter path; old resource fields
retain their meanings. No count is supplied by a project probe.

PlayGame::RecordDiagnostic accepts an optional critical flag (default false).
Required bounded probe witnesses use the existing RecordCritical sink bridge to
survive Release sampling. Existing retention/export loss still invalidates an
observation; neither Core text storage nor queue capacities grow.
