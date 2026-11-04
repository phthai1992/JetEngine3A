# Contract: Native Sequencing and Level Lifecycle

- Status: Accepted ADR-0025 target (2026-11-03); corresponding implementation/evidence tasks remain pending
- Owner: EngineRuntime/World and GameFramework/SceneFramework owners
- Related: [gameplay API](gameplay-api.md), [resources](resource-lifetime.md)

## I1 - Module seats and ownership

World owns native Level slots/groups, generations, entity membership, publication
and visibility eligibility. It never calls PlayObject hooks. EngineRuntime owns
the one World slot and the generic bounded Level request sequencer/scope control.
GameFramework's private adapter translates lower-owned callbacks into managed
population lifecycle. SceneFramework implements file/config/codec preparation.

Add optional default-compatible native seats for deferred World preparation,
Level prepare/activate/close results and read-only operation/startup status. Their
types contain values/AssetIds/tokens and narrow call-borrows, not Framework types.
The existing native game/source interfaces remain usable by eager consumers.

GameFramework Host exposes an optional uniquely owned content-factory interface.
Its application root owns that factory and a bounded plan pool; for each session
the private adapter owns a fresh content-provider instance created by it. A
SceneFramework factory implements these public interfaces and transfers them
through a new checked host-composition overload, never including GameFramework
Private headers. Project-supplied immutable codec descriptors are copied into the
bounded content registry; ClassInfo/factory function borrows have process lifetime.
The game factory still makes a fresh PlayGame. All provisional failed outputs are
destroyed before reporting failure; a successful null output rejects.

Launcher passes lower-owned immutable startup/catalog options into the checked
source factory and honors its declared resource reservation. Source and catalog
outlive sessions and all supported borrowed use; Runtime borrows them. Ordinary gameplay headers do not
acquire World/EngineRuntime/Renderer/private include roots. Native apply authority
stays private to the owner; selective unload grants no new client ObjectControl.

## I2 - Initial startup transaction

1. Initialize session services and the explicit content provider; configure native
   classes and codec descriptors, no World objects. The source declares Eager or
   Deferred startup explicitly; Eager is the compatibility default.
2. Deferred mode admits the configured World AssetId request and reports session
   initialized with Startup=Preparing. CurrentWorld remains null. Parse/validate
   root declarations, dependencies and budgets through Asset, with no constructors.
3. Prepare every required initial Level plan. Max four required initial levels,
   including persistent, fit the four-plan budget. No rendering of partial content.
4. At WorldTransition, own one native candidate World and its groups before any
   population callback. Create initial populations in persistent-first, declaration
   order, then object order; apply explicit startup viewpoint and setup extensions.
5. Prepare all initial-cohort objects. Native World BeginPlay occurs exactly once;
   settle placement; Start all initial cohorts and settle again. Run each
   OnLevelInstanceReady in persistent/declaration order under candidate restrictions
   before publication. Failure rolls back every required startup population.
6. Publish the World and its required Levels together, then Startup=Ready. No
   successful Initialize receipt or loaded surface substitutes for this event.

Any required failure preserves its original cause and checked-closes every issued
startup population; the World remains unpublished. Uncertified rollback retains
owners. Safe completion leaves no current World and Startup=Failed. Explicit game
recovery may request a different included World; no default filename fallback.
Eager Legacy/PlayObjects keep their existing Initialize ready-World guarantee.
During safe Preparing/Failed, the session's ordinary OnFrame seat continues with
only startup/request status, diagnostics and OpenWorld recovery authority. No
World view is issued there. Uncertified retained cleanup blocks that ordinary
frame path. Host startup status is also queryable without a World.

## I3 - Frame advancement and additive activation

Keep the existing nine phases. WorldTransition reconciles queued desired targets,
polls prepared attempts and performs at most one bounded activation batch. Asset
completions apply at the existing pre-World-Tick point, so newly applied bytes may
be consumed at the next WorldTransition. No same-frame completion guarantee, busy
wait, source parser, secondary host loop or new job policy.

Data preparation retains no live World/PlayObject pointer on workers. Existing
active Levels continue ticking/rendering while a later level prepares. Native
host scheduling is unchanged: an Android session with no drawable window may wait
for ordinary scheduling; a headless driver may advance the same phases without a
surface. World time advances only for a published playing World, not startup data.

For additive activation, keep the current World Playing. Reserve candidate group,
bindings/metadata/native capacity, construct and configure the authored/setup
cohort, Prepare/Start only that cohort, settle and publish the Level. Do not invoke
native World BeginPlay or whole-World ready/closing notifications again.
Run OnLevelInstanceReady after cohort Start/settlement and before publication,
with the same candidate restrictions; a failure rolls back only that candidate.
Use LevelActivationFailed for candidate peers while preserving earlier specific
object ending causes; initial required-population rollback uses StartupFailed.
Latch setup/ready/closing notification attempts before entry. Each author result
is reported separately from the owner's checked release-safety disposition.
Lookup/tick/extraction require the Level publication predicate in addition to a
member's private hook state; until commit, candidate refs report Pending/no borrow.

During candidate setup/Prepare/Start, deny mutation/borrow of other Level objects
and global viewpoint effects; stage supported request intents until commit. Pure
validation has no gameplay authority. Arbitrary C++ external side effects cannot
be undone and must not be described as transactionally rolled back.
Hook-created children retain the next-boundary rule and roll back with the owner
Level even when unprepared. Buffered candidate requests are forwarded only after
commit confirmation, then become eligible at a later WorldTransition.

## I4 - Selective unload and release safety

Request receipt only queues intent. At WorldTransition, after outer authors and
visitors unwind, commit logical Closing, disable new admission/update/extraction
and expire that Level's normal views/authored bindings. World/survivor slots stay
open. The native member can still exist while logically Ending, as with current
deferred object removal.

Call the Level closing notification, then all reverse Stop hooks for successfully
started members, then reverse Release hooks for entered Prepare members. Latch
attempts and retain the first ending cause. Cleanup views are attempt-bound and
restricted to that Level. A constructor-only/unprepared member gets native disposal
without invented Stop/Release. Additional same-Level destruction drains in the same
bounded pass; no cross-Level destruction is permitted through cleanup authority.

Queue native object/entity destruction. At DeferredRelease, the owner flushes
ObjectTable requests, native entity release and transforms; only after all member
release and CPU-scope acknowledgement may the Level group become Unloaded/reusable.
The descriptor slot remains available, but the next instance uses a new generation.
Routine Level unload never invokes whole-World immediate-close access.

A completed author error with certified safety is reported on the operation and
does not globally close surviving content. An incomplete/throwing native cleanup
cannot certify safety: retain provider/native/group/scope owners, suppress unsafe
traversal/publication/apply/replacement and report a fatal/degraded session result.
Continue only through an explicit safe retry/drain path; do not replay attempted
author hooks. Existing whole-World/session fail-closed rules remain binding.

GPU resources may outlive logical Level completion under explicit lower-service
packet/fence ownership. Unloaded certifies Level object/group/CPU-scope teardown
and dropped residency claims, not immediate physical release of shared GPU data.
Retiring GPU bytes remain charged; they contain no native Level pointer/handle.

## I5 - Request arbitration and cancellation

Each declared slot has one executing attempt and one latest desired revision.
Pending same-target repeats coalesce; different slots never share a World travel
pending descriptor. Reserve operation/scoped resources before changing a target;
rejection leaves prior intent/output unchanged. A rotating round-robin cursor
advances after each considered slot, skips blocked/nonready slots and commits at
most one activation batch per transition. Repeated earlier-slot work cannot starve
a later eligible slot.

Qualify every completion with source/session domain, World-open token or live
World identity/generation, slot/generation and nonreused attempt token. Before the
startup World exists, its open token qualifies prepared data; native Level handles
are assigned only to the owned candidate. Never reuse failed/cancelled generations.

A newer target cancels queued/preparing work, retains all reservations until IO/
worker acknowledgement, then admits a fresh attempt if still desired. Loading
after logical close waits for Level object/CPU teardown, not for unrelated shared
GPU users. Cancellation arriving before activation is latched prevents it; owner-
thread activation never interrupts a hook midway. Cleanup/request permissions and
candidate-origin intent rules apply to calls made from the candidate itself.

Preload never downgrades Active or a pending Active target; it returns unchanged
or coalesces. It rejects while an unload is pending/committed. A terminal failure
latches that revision and never auto-retries per frame; a new explicit request
starts a fresh attempt. A newer accepted revision may continue after cancellation
acknowledgement without another call.

## I6 - Whole-World travel and shutdown

World travel remains a separate latest-World-request slot. While preparing the
destination, reject new old-World Level work and cancel/drain its pending plans,
but keep its active population published. Validate all destination initial plans
before closing the old World; a safe preflight failure preserves that World and
reopens its Level request seat. Once close begins, reject old-World Level requests
with InvalidTransition; only the session World-travel slot may retain newer intent.
Mark the
complete old population Ending before teardown. Preserve ADR-0024 whole-population
ordering: every required Stop finishes before any Release; within each pass close
streamed populations in reverse declaration order and persistent last. Game code
must not depend on another Level being usable during teardown.

Then perform existing checked World close/owner flush and native World release.
Session shutdown follows service cancellation/drain, packet/fence obligations and
source teardown in reverse lifetime order. Source root is never destroyed while
sessions/providers or unacknowledged work remain. Supported view use ends at root
destruction; inert retained copies neither pin it nor remain supported afterward.
World travel failures after old
close cannot restore the old World; no second live simulation is retained for it.

## I7 - Errors and diagnostics

Synchronous invalid shape/membership returns InvalidArgument; missing declared key
or evicted terminal token NotFound; unsupported old name-only operation Unsupported;
bad thread ThreadViolation; forbidden stage InvalidTransition; expired scope or
cancelled request Cancelled; data/schema/hash/config error DataInvalid; missing
bytes IoFailure/NotFound; budget CapacityExceeded; caught constructor/hook error
GameFailure. Unsupported versions use Unsupported with explicit version provenance.

Safe request failures have Recoverable severity and do not call today's global
FailStep/BeginClose path. Uncertified safety has Fatal severity and releaseReady=false.
Do not rely on RuntimeResult's default Fatal constructor for a recoverable status.
Keep first primary error and bounded secondary counts, not unlimited hook messages.

Status includes token, World/slot/attempt, actual state, target, result/stage and
bounded source/type/local-object/field provenance. Integrate ADR-0023 retention;
no per-frame full property dumps. Keep separate metrics for startup, preflight,
activation, unload, retained object/plan/scope bytes and visual/fence readiness.
