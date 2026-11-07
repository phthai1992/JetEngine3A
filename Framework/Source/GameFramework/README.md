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
declarations, fixed storage and admission/lookup are present. Component dispatch,
runtime removal, scene operations and full acceptance remain Feature 014 work.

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
Pending. Initial component Prepare/Start/update dispatch is T022 work, so these
admitted user components remain Pending in this slice.

Owner and sibling facades support InspectComponent, typed FindComponent,
FindComponentByKey and bounded FindComponents. Lists include @root and Ending
records in creation order, with unchanged output on insufficient capacity.
Borrow Use revalidates exact component/owner identity, invocation, thread and
captured/current issuers. The initial Start Ready predicate has isolated private
state tests; these do not establish executed component lifecycle. Unprepared
members drain with their owner; no component hook is synthesized at destruction.

T015 diagnostic test sources are catalogued; their cases use the explicit
JETENGINE_COMPONENT_DIAGNOSTIC_CONTRACTS test-first guard until T021 supplies
the emitter/query/bridge and real-emitter driver. Their Release/travel/loss results are
not runtime acceptance. See the scoped
[implementation evidence](../../../specs/014-playobject-components/evidence/admission-lookup.md).
