# Contract: Gameplay Access to Additive Levels

- Status: implemented under accepted ADR-0025; actual acceptance/limits in ../evidence/traceability.md
- Owner: GameFramework public authoring; SceneFramework content composition
- Related: [runtime](runtime-integration.md), [data model](../data-model.md)

## G1 - Values and ownership

PlayLevel is a checked application-root borrow qualified by World and Level
generation. PlayLevelRef and PlayContentRequestId are inert value identities, not
owners/global resolvers. PlayObjectRef preserves its existing ObjectId and World
binding; internal membership/publication checks add Level qualification without
widening the public runtime object identity. World/Level views allocate no new
validation state when copied and never keep a Level/provider alive.

PlayGame still owns session-long game rules/managers. PlayObject still implements
the five existing hooks. Add GetLevel to PlayObject, and expose
OnLevelInstanceSetup/OnLevelInstanceReady/OnLevelInstanceClosing seats on PlayGame
with checked Level access/read-only info and RuntimeResult author results.
Ordinary managers may store checked views and inert refs and use them inside
permitted gameplay invocations; no dummy PlayObject is required.

## G2 - Implemented public operations

The operations below are implemented in the authored public headers. Copied
status/view outputs use checked result-before-output parameters; ordinary
authoring compile contracts exercise the callable streaming surface.

| Surface | Operation and result |
|---|---|
| PlayGame | OpenWorld(AssetId): queue whole-World travel; checked request/status. |
| PlayGame | StartupStatus(), RequestStatus(token): copied session-level status, usable without a World; tokens cover World and Level operations. |
| PlayWorld | LoadLevel(slotKey): desired Active, additive; return request receipt. |
| PlayWorld | PreloadLevel(slotKey): minimum Loaded preparation, no construction or downgrade of Active/pending Active. |
| PlayWorld | UnloadLevel(slotKey): desired Unloaded, reject persistent. |
| PlayWorld | LevelStatus(slotKey), RequestStatus(token): copied state/outcome. |
| PlayWorld | GetLevel(slotKey): checked instance view when Activating/Active in permitted scope. |
| PlayLevel | Create<T>(spawn,args...), CreateByName, Inspect/Find<T>, RequestDestroy. |
| PlayLevel | SetVisible(bool): queued Level render gate; own object flags remain separate. |
| PlayObject | GetLevel(): checked access to its owning Level. |
| Existing PlayWorld | Create maps explicitly to persistent/root Level for compatibility; new authored children should use GetLevel().Create. |

Create/Find/RequestDestroy preserve existing result-before-output requirements.
Every non-result output is unusable on failure. Operations are owner-thread only.
No operation exposes ObjectControl/ObjectCloseAccess, direct provider pointers,
native Level mutation or graphics types. Cross-Level entity attachment is denied.

In LevelStreaming, old name-only RequestLevel is Unsupported and instructs callers
to choose OpenWorld or LoadLevel; it must not guess intent from a string. Legacy
and PlayObjects retain current StartupLevel/RequestLevel behavior. New composition
chooses startup from immutable config and does not invoke StartupLevel for it.

## G3 - Request receipts versus effects

Accepted means bounded intent has been queued, not that objects or visibility
changed. Same-target pending calls return Coalesced and the existing token. A
slot already at target returns AlreadyAtTarget with no new token. Rejected calls
leave desired state/output unchanged; CapacityExceeded may occur while old work
is still cancelling/retiring. Status records expose actual state, desired target,
attempt generation, outcome/code and bounded provenance.

Preload on Active returns AlreadyAtTarget and leaves Active unchanged. Preload
joining a pending/Activating Load-to-Active coalesces without lowering that target.
While an unload is pending/committed, Preload rejects InvalidTransition; explicit
Load may request a fresh post-unload instance. No Active -> Loaded transition.
A terminal failed revision never auto-retries; a new explicit request creates a
fresh attempt even for the same target.

During safe Deferred startup Preparing/Failed, PlayGame.OnFrame still runs in a
session-only scope. StartupStatus/RequestStatus/diagnostics/OpenWorld are allowed;
World/Level/object operations reject because no World is published. Uncertified
cleanup suppresses this ordinary frame path. Recovery does not require a World view.

The latest accepted desired target wins per slot. Independent slots remain queued.
Unload/visibility receipts do not mutate a graph or invalidate borrows in the
middle of an author callback. At the next WorldTransition commit, after callers
unwind, logical close expires that Level's normal views/bindings immediately.
Existing self/object RequestDestroy retains immediate Ending behavior.

Candidate-origin World/Level requests are buffered until successful publication,
eligible only at a later WorldTransition; rollback discards them. Cleanup cannot
request later content. Once Unloading, a new Load waits for complete retirement
and uses a fresh instance. Callers poll bounded copied status; no completion
callback may outlive its documented source/session scope.

## G4 - Creation, publication and configuration

Each object has one owner Level. Constructor arguments borrow prepared configuration
for that construction call and copy values into object-owned state; arena-backed
storage/views cannot move or escape into the object. Constructors have no World
gameplay authority. Native identity and configured
transform/visuals exist before OnPrepare. Prepared source plans contain no objects.

Authored and setup-created members form the activation cohort. Prepare/Start-
created children remain Pending until the next boundary, belong to the candidate
Level and are included in rollback even when never prepared. All candidate records
remain Pending/no ordinary borrow until the entire Level commits. Individual Start
success is insufficient for public readiness. An empty candidate may commit.

During candidate setup/Prepare/Start, creation/settings/removal are confined to
the candidate Level. Cross-Level mutable borrow access, global viewpoint changes
and external content effects are denied; supported request intent is buffered.
Arbitrary C++ globals/direct retained pointers are outside rollback guarantees.
After publication, normal gameplay may explicitly Find objects in another Active
Level through the World; scoped APIs never imply cross-Level ownership transfer.

## G5 - Lookup/error behavior

| Condition | Required behavior |
|---|---|
| Same-Level live candidate before commit | Success/Pending, empty borrow. |
| Published Level, member Pending/Prepared | Success/Pending, empty borrow. |
| Published Level, compatible member privately Ready | Success/Ready and checked invocation-bound borrow. |
| Logically ending/retiring object through surviving World | Success/Ending, no borrow. |
| Released object through surviving World | Success/Expired, no borrow. |
| Expired/closed Level view | Cancelled; never rebind to replacement. |
| Default/unissued view or malformed/foreign identity | InvalidArgument. |
| Same-Level scope used to target another Level | InvalidArgument; World access is required. |
| Live incompatible type | InvalidArgument; no borrow. |
| Wrong owner thread | ThreadViolation before mutable provider reads. |
| Unsupported phase, including cleanup mutation | InvalidTransition. |
| Evicted terminal request token | NotFound, no fabricated new status. |

Validation order: unissued view; immutable thread; scope/generation; supported
stage; captured invocation epoch; permission ceiling; target identity/membership;
exact live record/type/readiness. World access survives A unload; A's Level access
does not. Use(visitor) revalidates and lends T& only during the visitor; never retain
it. Nested visitors share the outer dispatch epoch and cannot trigger cleanup
before it returns. No unbounded per-object tombstones or UUID maps.

## G6 - End hooks and visibility

Unload runs reverse successful-Start Stop calls before reverse entered-Prepare
Release calls for the ending population; attempts are latched once even on author
error. First ending cause wins. Explicit removal uses LevelUnloaded. A safe later
additive setup/cohort/Ready failure ends candidate peers with LevelActivationFailed;
an object's already-recorded Removed, PrepareFailed or StartFailed cause is
preserved. A constructor that never admits an object has no invented lifecycle.
Initial required-population rollback uses StartupFailed for peers; whole-World
travel retains LevelChanged and session teardown SessionEnded. Add the two new
Level reasons without changing prior specific object causes. Never deliver hooks
from a C++ destructor.

Stop can read final self data, inspect/request removal of same-Level peers and
emit diagnostics through an attempt-bound cleanup view. It cannot create, borrow
mutable peers, alter other levels/viewpoint, read input or request content. Release
has final self data/diagnostics only and no World issuance. Copies expire on return.

Level visibility combines with member visibility at extraction; it never rewrites
member flags or enables/disables update. No extra Start/Stop on hide/show. Selecting
a viewpoint is a separate game operation; removing its owner clears selection.
Loading has no inherent player spawn/teleport, physics, UI, animation or networking
effect beyond the configured objects themselves.
