# Managed gameplay lifecycle

Scope: L6 ordinary authoring, access and cleanup. Owner: GameFramework. Reviewed: 2026-11-07.
Authority: ADR-0024 through ADR-0027 in the [index](../Decisions/README.md).
The behavior below is implemented; the final section identifies the accepted
component target separately.

[PlayObject](../../../Framework/Source/GameFramework/Public/PlayObject.h) has five
hooks: Prepare, Start, Update(deltaSeconds), Stop(reason), Release. Constructors
have no identity/gameplay authority. Explicit ClassInfo/codec registration supplies
types and validated settings without reflection. Entered Prepare pairs with Release;
successful Start pairs with Stop. Attempts latch before entry and never replay.
All reverse Stop passes precede any reverse Release pass. Callback-created members
wait for a later cohort. Native destructors deliver no author hooks.

PlayGame holds session state; PlayWorld/PlayLevel expose checked access to the one
native World and its groups. PlayObjectRef holds inert qualified identity.
Compatible Ready Find alone yields a move-only checked borrow. Same-World Pending,
Ending or Expired observations succeed without a borrow; incompatible live types
and malformed/foreign references reject. Use revalidates; retain no supplied T&.

Input/borrow/manager access inherits the outer callback epoch and narrowest
candidate/cleanup ceiling. Removal immediately marks Ending, invalidates ordinary
access and fixes the first ending cause; cleanup waits until author stacks unwind.
Stop has restricted cached/inspection/removal access; Release grants no World
commands. Saved normal views cannot bypass these ceilings. Wrong-thread checks
precede mutable provider reads in every build.

The application source singly owns a fixed validation arena across sessions.
Views borrow it, pin nothing and reject closed bindings while it lives; supported
use ends when that root is destroyed. Clear provider pointers before generation
reuse; retire saturated epochs/slots with terminal cleanup reserves. No RC, TLS,
global current World or second simulation owner exists.

The private adapter contains exceptions and separates callback result from
releaseReady. Safe author errors remain reported after teardown; unsafe cleanup
retains native/provider/World owners and blocks tick, extraction, replacement,
flush and DestroyAll until explicit certified drain. Failed object updates can
end that object while eligible peers continue; failed game dispatch cannot publish
a new frame. SessionEnded covers shutdown/reset without invented host provenance.

Defaults: 2048 objects/pending, 4096 commands, 128 types, 64 visual tuples,
64 KiB/object, 8 MiB native object requests and 4 MiB Framework metadata. Requested
bytes exclude nested game allocations/allocator overhead. The fixed 64-slot/64-KiB
arena and unique 4 MiB plan pool have distinct ownership. See
[Level management](level-management.md), [module source/tests](../../../Framework/Source/GameFramework/README.md)
and [error conventions](errors-and-numerics.md).

## Implemented component admission/lookup slice

Feature 014 T013–T020 adds shared-family registration, counted sequential
owner/root admission, OnCompose with a restricted builder, initial graph
validation and checked owner/sibling lookup. Adds construct synchronously and
return Pending without dispatching component hooks. Initial component Prepare/Start and independently enabled updates are now
implemented by T022. Unprepared native members drain with their owner and
retain charges until certified reaping. Native object census now includes roots;
owner population and technical Entity counts keep their existing meanings.

The Start-only Ready predicate has both isolated private-state controls and
executed initial-hook tests; it does not publish a Level early. The
full target below and the
[scoped evidence](../../../specs/014-playobject-components/evidence/admission-lookup.md)
distinguish the earlier slice from [US1 execution](../../../specs/014-playobject-components/evidence/us1.md).
Compact component failures now emit bounded correlated critical parts with a
session-owned serial; copied diagnostic inspection includes Ending members.

PlayContentStatistics also copies actual component census: components includes
roots and retained native records, pendingComponents includes Pending/Prepared,
endingComponents counts Ending, retiringComponents counts Retiring, and
componentCommands counts tagged work within the existing shared queue. These
fields do not change the older content/resource counters or introduce storage.
PlayGame::RecordDiagnostic has an optional critical=false argument; required
bounded witnesses use the existing critical sink seat without changing sampling
for ordinary callers or weakening retention/export loss semantics.
Ordinary runtime additions now advance through frozen managed OnTick cohorts
before game OnFrame, including zero-delta ticks. Reference/GetOwnerRef/GetKey
copy immutable identity/settings; FindOwner remains Ready-only. Component World,
Level, input and manager facades retain their receiver identity and callback
epoch. Nested borrow visitors intersect every active captured issuer with the
outer callback, including owner/game getters. Runtime removal now reserves the
complete target set before Ending, invalidates ordinary authority immediately,
and drains Stop/Release outside author/visitor stacks. Keys/bytes stay charged
through Retiring until generation-qualified native reaping. Desired update flags
apply at the next boundary; removed peers are skipped. Pending cancellation,
scene RejectChildren/Cascade and 100 same-key cycles are covered by the
[T032–T037 checkpoint](../../../specs/014-playobject-components/evidence/runtime-mutation.md).
Lifecycle failure/close containment is implemented by T038–T047. Initial required
failure prevents publication; dynamic Prepare/Start failure ends the new member,
scene Update failure ends admitted descendants, and root failure ends its owner.
Finite global owner/component Stops finish before child-first component Release,
root last, then owner Release. Unentered owner hooks are skipped after removal.
Unsafe close retains native identities/charges and blocks Tick before Frame or
intent flush; safe author errors survive provider/native retry without hook replay.
Surface reload preserves components; scoped replacement expires their old refs.
The [lifecycle checkpoint](../../../specs/014-playobject-components/evidence/lifecycle.md)
records native/project verification separately from future device acceptance; the original
[T026–T031 checkpoint](../../../specs/014-playobject-components/evidence/runtime-add-access.md)
retains its narrower historical scope.

## Accepted complete component target (ADR-0027; integration pending)

T051–T058 implements checked scene placement and queued attachment at the existing
managed BeginFrame boundary, before Prepare/Start/Frame. @root shares the owner's
placement; other scene members own distinct same-Level Entities. Copied world reads
include same-callback local writes. Ending freezes final values for Stop/Release.
World::TryReparent owns apply-time KeepWorld settlement and atomic TRS rejection;
Framework receives no executor capability. Parent/target close cancels pending work.
One retained result per component survives until new acceptance or certified reaping;
owner QueryComponentOperation reads Ending results without borrowing the target.
Rejected requests preserve the prior witness. Native/public controls are recorded
in the [scene checkpoint](../../../specs/014-playobject-components/evidence/scene-attachment.md).

GameFramework will own user-extensible PlayComponent and scene/mesh/camera
adapters. Components are native Object siblings of PlayObject in the one session
ObjectTable, with one immutable same-World/same-Level owner. Keys are copied,
owner-local ASCII [a-z][a-z0-9_]{0,63}; @ keys are reserved. The counted @root
borrows the owner's Entity and cannot be removed/reparented independently.
No per-owner table, per-component arena/Asset scope or global resolver is added.

Reserve owner/root resources together, admit sequentially outside the native
binder, and publish no owner ref until both bind. Failed root admission retains
provisional owner charges until certified reaping. OnCompose's call-borrowed
builder admits initial members without ordinary gameplay/travel authority.
Validate the graph before Prepare; prepare components parent-first/creation-order,
then owner; preserve BeginPlay once; start components in that order, then owner;
publish only the complete required settled population.

Prepared maps to public Pending. Only owner Start or a later same-owner component
Start may borrow an already-started peer before publication under the exact
candidate ceiling. Ordinary Pending-owner borrowing remains denied. Component refs
carry native ObjectId plus qualified owner identity, own nothing and never rebind.
Every checked facade/borrow validates both captured component/owner issuer and
current outer issuer, epoch, thread and candidate/cleanup ceiling. Self-removal
invalidates saved/reacquired owner/game/World/Level/input/manager authority too.

Ordinary Add returns Pending and runs no lifecycle hook synchronously. At the
existing managed OnTick boundary, before game OnFrame/updates, freeze a finite
cohort for topology/Prepare/Start; callback-created work waits for a later cohort.
Zero-delta ticks still advance lifecycle work. Owner updates precede independently
enabled component updates in creation order; component updates default off.

Removal reserves teardown before Ending, fixes first cause and invalidates ordinary
borrows immediately; cleanup waits for author/visitor stacks. Behavior removal
ends one member; scene removal requires RejectChildren or explicit Cascade.
Keys/charges remain reserved through Retiring until certified native reaping.
For owner/Level/session close, stop owners in reverse admission order, owner first
then child-first/reverse-creation components. Finish every Stop before any Release;
release components child-first, @root last, then owner. Only owner detach destroys
the root Entity. Hook attempts latch and never replay; entered Prepare requires
Release and successful Start requires Stop.

Initial required failure rolls back publication; dynamic Prepare/Start failure
ends the new component. Non-root scene failure ends its subtree; root failure ends
the owner. Existing safe-error reporting and unsafe releaseReady retention remain.
Terminal invocation reserve uses checked arithmetic:
R = 2*(maxObjects+maxComponents)+8+3*maxLevels in arena and factory validation.
Creation/boundary/operation sequences never wrap. Compact failure stage/code and
shared detail use existing 31/95-byte UTF-8 diagnostic caps; correlated parts use
registry domain plus a session-monotonic failure serial, never reset on World
travel. Loss/incomplete groups remain explicit; Core buffers do not grow.

Exact planned APIs and negative controls remain in Feature 014's
[component API](../../../specs/014-playobject-components/contracts/component-api.md)
and [lifecycle/access](../../../specs/014-playobject-components/contracts/lifecycle-access.md).
The T004–T012 foundation adds declarations, counted fixed storage, tagged work,
issuer-validation primitives and checked terminal reserves. Component authoring
methods remain declarations until their story implementation; component runtime
admission/dispatch/cleanup acceptance is not implied by foundation compilation.
See the [G1 accounting record](../../../specs/014-playobject-components/evidence/layout-accounting.md)
for actual toolchain measurements and their limited scope.
