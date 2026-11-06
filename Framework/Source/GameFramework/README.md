# GameFramework

GameFramework supplies native C++ gameplay authoring over the Engine's World
and ObjectTable. Projects use PlayGame, PlayObject and PlayWorld; the private
adapter handles admission, boundaries, callbacks and native retirement.

## Module ownership

GameFramework owns the accepted PlayObject/PlayWorld/PlayGame authoring layer
and private native session adapter. The Engine retains its single World and
ObjectTable ownership. Concrete rules stay in Projects. The application source
owns a fixed no-RC validation arena and outlives supported uses of copied views.
No global provider, reflection, GC or simulation container is added.

## Module contract

### Implemented Level-centric contract (ADR-0026)

[ADR-0026](../../../Docs/Architecture/Decisions/0026-level-centric-management.md)
was accepted for all affected scopes on 2026-11-05. Feature012 remains the source
baseline; [Feature013 tasks](../../../specs/013-level-centric-management/tasks.md)
track delivery. Phase 3 implements direct-root startup; Phase 4 implements one
PlayLevelManager value, issued by the same
GetLevelManager getter on PlayGame/PlayObject, for open/load/preload/unload,
lookup/status, visibility and statistics/trim. It owns no World/provider/queue.

Phases 5-6 add full direct replacement and bounded dynamic AssetId admission over
that facade; the implementation and remaining production acceptance are described
below and in the phase evidence.

Manager access borrows this application arena for the exact issuing outer invocation;
reacquire each callback and retain only inert tokens/copied observations. Both
getters inherit outer object/candidate origin and the narrowest ceiling, including
after object self-removal. No global/TLS manager or silent replacement-World rebind.
Safe worldless game frames permit open/status/statistics; Configure/construction/
cleanup/outside-invocation access grants no usable manager. Candidate lookup and
visibility are own-only, intents are staged and global trim is denied.

The existing Host factory/provider seam must forward tagged root/attempt arguments
and releaseReady unchanged through ContentSessionLease. A real factory-through-lease
test precedes two independent project-owned v1-Level providers; no shared semantic
provider/manager extraction occurs before both observed proofs. Root Level IDs use
new explicit fields, never legacy World identities. Compatibility declarations
remain for explicit World-root/eager consumers; Level-centric examples use the
manager exclusively. Both production projects have migrated; limits do not multiply.

### Existing authoring contracts (implemented)

The [gameplay API](../../../specs/011-playobject-lifecycle/contracts/gameplay-api.md)
and [integration contract](../../../specs/011-playobject-lifecycle/contracts/runtime-integration.md)
define the callable surface. Ordinary headers consume Core/Application/ObjectRuntime/Asset;
private integration consumes public World/RenderCore/EngineRuntime contracts.
Host integration is a separate public header surface. No Engine module depends
on Framework; no production target consumes TestSupport.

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

## Add a type

Include `PlayGame.h` and, when needed, `PlayInput.h`. Every concrete object needs
its own metadata declaration and implementation. Register it explicitly in
`PlayGame::OnConfigure`. Constructors have no identity or World access; put
configured initialization in OnPrepare.

```cpp
using namespace JetEngine::GameFramework;
class GuideBeacon final : public JetEngine::GameFramework::PlayObject {
    JET_OBJECT_BODY(GuideBeacon,PlayObject)
protected:
    JetEngine::Core::RuntimeResult OnPrepare() override {
        return SetVisible(false);
    }
};
JET_OBJECT_IMPL(GuideBeacon,PlayObject)
// OnConfigure: return types.Register<GuideBeacon>();
// OnLevelSetup: auto made = world.Create<GuideBeacon>({});
// Check made.result before retaining made.object.
```

Use the namespace imports shown in
[the compiled example](Tests/GameFrameworkPublicContractCompile.cpp). That file
adds GuideBeacon without changing shared dispatch and runs under the restricted
ordinary authoring include roots. `JET_OBJECT_IMPL_NO_FACTORY` supports types
whose constructors need arguments; pass those arguments to `Create<T>`.

The five protected hooks are OnPrepare, OnStart, OnUpdate, OnStop and OnRelease.
Prepare sees the admitted native identity and configured transform/visuals.
Start follows native World BeginPlay. Successful Start pairs with one Stop;
entered Prepare pairs with one Release, including initialization failures.
Entire reverse Stop passes precede reverse Release passes. Attempted failed
hooks are not replayed. Callback-created objects wait for the next boundary.

Updates default off. Set `PlaySpawnDesc::updateEnabled=true` or call
SetUpdateEnabled; setter changes coalesce at the next boundary. OnUpdate takes
delta seconds; integrate speed times delta. Hidden objects may still update,
and visible objects may have updates disabled. Zero-time steps do not update.
GetTransform/SetTransform use local placement; values must be finite with a
unit quaternion. SetViewpoint selects a managed object and valid projection.
This movement API supplies no collision, gravity or skeletal animation.

`Input().ReadSnapshot(out)` explicitly copies the committed sample. Keep the
snapshot value when needed; the Input view expires with the outer invocation.
Nested borrow visitors share that invocation. Keyboard/touch interpretation
belongs to each project. See both independent managed project implementations.

## Managers, references and borrows

A manager can retain PlayWorld and PlayObjectRef values and use them in
PlayGame callbacks. It does not need a dummy PlayObject. Inspect observes
Pending, Ready, Ending or Expired. Find<T> returns a move-only checked borrow
only for compatible Ready objects:

```cpp
auto found = world.Find<GuideBeacon>(ref);
if (!found) return found.result;
if (found.borrow) {
    auto result = found.borrow.Use([](GuideBeacon& beacon) {
        return beacon.SetVisible(true);
    });
    if (!result) return result;
}
auto removed = world.RequestDestroy(ref);
return removed.result;
```

Use revalidates before supplying T&. Do not retain that reference or pointer.
The borrow expires at the enclosing callback boundary, upon removal or close,
and never pins an object. An inert PlayObjectRef preserves the sole native
ObjectId plus World identity; it cannot resolve globally or keep anything alive.

Same-World non-ready Inspect/Find succeeds without a borrow. A compatible Ready
Find borrows; a live type mismatch is InvalidArgument. Malformed/foreign refs
are InvalidArgument; ended scopes/invocations are Cancelled, disallowed phases
InvalidTransition, and wrong-thread calls ThreadViolation before provider reads.
See the linked API matrix for validation precedence and unchanged outputs.

RequestDestroy makes an object Ending immediately and records its first cause.
Cleanup waits until the outer hook/visitor returns. Duplicate requests report
AlreadyEnding. Normal World access closes on replacement; old views never
rebind. Stop receives restricted cleanup access (read cached data, inspect and
request existing removals). Find, create, settings, input and level requests are
denied there. Release has no World issuance; only final cached own data is
available. Cleanup views expire with their attempt.

## Source and content lifetime

Host integration alone includes `Host/PlayApplication.h`. CreatePlayApplication
accepts a fresh PlayGame factory and limits, and transfers an IGameInstanceSource
on success. The application root must outlive Runtime, all sessions and every
supported use of retained views. Preserve it across full resets. Views after
root destruction are unsupported native borrows. There is no reference counting.

StartupVisual returns the selected startup mesh/material IDs. Setting visuals
does not request per-object Asset demands. None/NotRequested/Loading/Ready/
Failed/Unavailable describe logical selection and qualified technical feedback.
Ready requires matching scope/device/surface preparation, and does not promise
that the object is visible or captured. Hidden/removed objects omit draws;
packet leases, cache ownership and actual GPU fences govern physical release.

Defaults cap objects/pending at2048, commands4096, types128, visual tuples64,
native object size64KiB, requested native bytes8MiB and metadata4MiB. The fixed
64-slot application validation arena is separate and below64KiB. Nested game
allocations and actual allocator/process memory are separate measurements.
Capacity errors occur before constructor admission and leave outputs unchanged.
Failure summaries retain bounded provenance; production probes separately check
callback census, input correlation, visual stamps and complete scene submission.

## Feature013 implemented technical seats

Accepted ADR-0026's tagged Host opening/finish and stream root/target values now
cross the real factory/ContentSessionLease/private adapter without losing cleanup
releaseReady. Copied status adds explicit Level/main-Level/root/kind/asset values;
legacy World fields keep authored World meanings and remain invalid for Level roots.
The existing one session history survives native World replacement; it owns no plans.
Two independent real project v1 proofs exist without World wrappers. These are
the earlier technical foundation checkpoint. Level-v2 startup and the checked
manager, dynamic admission and source migration are described below. [Feature013 progress](../../../specs/013-level-centric-management/tasks.md)
and [foundation evidence](../../../specs/013-level-centric-management/foundation-validation.md)
distinguish implemented seats from full acceptance. Existing invocation checks are
not relabelled as the manager's future exact-epoch/outer-issuer implementation.

## Feature012 Level/provider foundations

PlayLevel and PlayLevelRef are checked application-root borrows/inert identities.
Current supported creation targets the persistent/root group through PlayWorld,
while PlayLevel creation passes explicit native membership and PlayObject.GetLevel
reports its owning instance. ObjectId/EntityId/ClassInfo layouts stay unchanged;
gameplay refs privately qualify membership. LevelUnloaded and LevelActivationFailed
extend ending causes without replacing a prior specific object cause.

The same bounded arena supports parent-qualified Level slots, generation expiry,
inherited invocation epochs, candidate/cleanup ceilings and terminal close reserves.
Closing a parent clears children/provider pointers before reuse. Views allocate
no state, pin no providers and never use TLS/global current-Level authority.
Selective managed dispatch/publication and public declared-slot load/unload/status
routing are implemented; the existing eager five-hook path stays compatible.

The separate public Host surface owns optional content factory/session interfaces.
The application source owns a 4 MiB plan/config/boot pool and creates a fresh idle
provider per admitted session. One provider leases the aggregate pool at a time;
a new provider rejects before factory/constructor side effects until checked close
certifies release. Failed/null/throwing provisional outputs unwind. Uncertified
provider close retains the adapter/source borrow and pool lease for explicit retry;
no author hooks are delivered by destruction. Legacy sources allocate no pool and
declare zero resource bytes. Decoder/config semantics still belong to SceneFramework.


## Feature012 saved startup

The LevelStreaming source uses the public Host content provider and never calls the legacy StartupLevel/OnLevelSetup placement path. Configure registers explicit codec ClassInfo values; every required plan validates before native groups and managed scopes are reserved. Population is persistent first, then declared initial Levels and source object order. OnLevelInstanceSetup receives a candidate-only PlayLevel; all Prepare/Start calls and native settlement precede OnLevelInstanceReady. Ordinary lookup remains Pending without a borrow until the whole transaction commits. Hook-created children stay in their later cohort. Required failure closes every initial member with Stop before Release; failed revisions do not retry each frame.

Plan/config storage is uniquely source-owned, and source/factory/provider metadata is checked against the existing Framework allowance. Existing eager profiles keep their behavior. New-profile name-only RequestLevel is Unsupported; public World recovery and the fault/cancellation matrix are implemented; preload is implemented with the minimum Loaded target. Views and constructor configs are borrows, with no RC, global current Level or native apply capability.

## Feature012 additive lifecycle

PlayWorld.LoadLevel/PreloadLevel/UnloadLevel queue declared-slot intent; LevelStatus and
RequestStatus copy bounded observations, and GetLevel issues a generation-bound
instance view. PlayWorld.Create still targets persistent/root; GetLevel().Create
uses explicit membership. Persistent unload rejects without mutation.

Later activation keeps the native World Playing. The candidate alone enters
Prepare/Start/Ready, settles and publishes; ordinary candidate lookup remains
Pending. Failure rolls back that candidate with LevelActivationFailed and keeps
prior specific causes. Hook-created children retain the later-boundary rule.

At WorldTransition, selective close expires only the affected normal Level views
and clears its viewpoint before extraction. Cleanup has same-Level inspection/
removal authority; reverse Stop completes before reverse Release. Native objects,
entities, transforms and the CPU scope drain at DeferredRelease before the group
and arena slot become reusable. Certified author errors report on the operation;
uncertified cleanup retains ownership and blocks traversal/publication. Whole-World
close orders reverse declarations with persistent last in each hook pass.

See [US2 evidence](../../../specs/012-world-level-streaming/evidence/us2-additive.md).

## Feature012 recovery and access

PlayGame.OpenWorld(AssetId), StartupStatus and RequestStatus are session-scoped
operations. Safe worldless Preparing/Failed still runs OnFrame with status,
diagnostics and recovery authority. GetWorld issues no view there. Name-only
RequestLevel remains Unsupported for saved content. Destination preflight retains
the old published population; failed preflight restores its declarations.

Candidate-origin World/Level intents reserve bounded tokens, wait for commit and
run at a later WorldTransition; rollback cancels them. Candidate and cleanup
ceilings reject other-Level mutation, mutable borrows and global viewpoint edits.
Parent close invalidates saved Level views as well as the World view.

Hook attempts and first ending causes latch before entry. Safe additive/cleanup
errors have Recoverable severity and operation outcomes, while uncertified native
cleanup blocks ordinary frames, publication, apply and replacement. The native
owner explicitly calls RetryContentCleanup; already attempted hooks never replay.
The application source must outlive sessions and providers. Destroying a leased
source violates that contract; copied views never extend the root lifetime.

## Resource inspection and explicit trim

AvailableVisuals copies bounded catalog AssetIds through a checked World or Level
view. Candidate access remains confined to its Level. PlayGame.ContentStatistics
copies bounded plan/class-storage/metadata/CPU/GPU/claim/packet counters in a valid
session invocation. TrimContentCache is restricted to ordinary GameFrame authority;
candidate and cleanup invocations cannot globally trim resources. These operations
expose no native graphics handle or apply/close capability.

Visual status uses the object's live Level demand scope. Logical tuple admission
counts current/retiring records instead of every historical selection. Native
class-storage byte counters describe admitted C++ object storage (including type
padding); game-owned nested allocations and platform heap/process overhead are
separate categories. They are not a claim about total process heap size.

## Prepared Levels and presentation

PlayWorld.PreloadLevel queues a minimum Loaded target: Active returns
AlreadyAtTarget, a pending Active load coalesces to its existing token, and
pending/committed unload rejects InvalidTransition. Loaded contains no gameplay
objects and GetLevel returns no instance view. LoadLevel activates its retained
configuration; UnloadLevel cancels/discards it without lifecycle hooks.

PlayLevel.SetVisible queues a render gate for the next WorldTransition. It uses
the existing checked mutation permissions, including candidate confinement and
cleanup/thread rejection. The gate combines with publication and member drawable
flags; updates, transforms, viewpoint selection and lifecycle are unchanged.
Resource readiness does not promise a visible capture of hidden content.

## Unified Level manager (Feature013 Phases 3-8)

Include `PlayLevelManager.h` for the complete management surface. PlayGame and
PlayObject expose the same `GetLevelManager() const noexcept` getter. Use it in
supported setup/Prepare/Start/Ready, frame or update callbacks:

```cpp
auto levels = GetLevelManager();
auto requested = levels.LoadStreamLevel(includedLevelAsset);
if (!requested) return requested.result;
requestToken_ = requested.operation; // inert data may survive this invocation
```

The surface offers OpenLevel, LoadStreamLevel, PreloadStreamLevel,
UnloadStreamLevel, LevelStatus, RequestStatus, StartupStatus, GetLevel,
GetPersistentLevel, SetLevelVisible, ContentStatistics and TrimContentCache.
An accepted receipt means queued intent; observe its outcome on later callbacks.
RequestStatus uses the existing shared bounded session history across travel.
Failed calls leave caller-owned observation/view outputs unchanged.

Reacquire the manager on every callback. Its exact arena epoch, session/World
qualification and outer object issuer expire independently of a retained request
ID or copied status. Both getters inherit the outer issuer and current candidate
ceiling; calling a retained game reference after object self-removal does not
restore authority. Nested visitors preserve that issuer. A value captured in a
constructor/binder retains its denied ceiling after the nested stage returns.

Candidate lookup/visibility can address only its own generation-qualified group;
content intents are staged for a later boundary or cancelled on rollback. Global
trim rejects during activation. Safe worldless game frames allow OpenLevel,
StartupStatus, RequestStatus and ContentStatistics; other World operations reject.
Configure/cleanup/shutdown/outside-invocation calls grant no fresh authority.
Terminal hook failures and copied cleanup diagnostics keep their existing seats.

OpenLevel replaces every population in a fresh World, including same-main reopen.
Safe preflight failure preserves the old World; safe activation failure permits
worldless recovery. Candidate same-main opens reserve their own token and wait
for publication before becoming eligible at a later boundary.

LoadStreamLevel accepts any included Level AssetId. The native owner maintains
sixteen bounded admission associations including persistent slot zero. Drained
unloaded/failed/cancelled associations can be reused; their terminal tokens remain
in the existing 64-record session history until eviction. Neither history eviction
nor metadata reclamation releases a preparation or schedules a retry. Lookup,
membership and Asset scope routing follow stored native handles, independent of
admission indices. Whole-World teardown uses reverse admission rank with persistent
last and all Stop callbacks before any Release callback.

Included unadmitted assets report Unloaded; unloading them is AlreadyAtTarget
without admission. Loading the persistent asset does not duplicate it; selective
persistent unload rejects. String-slot adapters are supported only in explicit old
World-root mode and return Unsupported in Level-root mode. Eager and old World-root
meanings remain compatible; OpenLevel never reinterprets a World AssetId. Both
production projects have migrated. The four-owner/4 MiB preparation reservation
and all aggregate caps remain. [Final closure](../../../specs/013-level-centric-management/closure.md)
records Phase 9 whole-feature acceptance.

PreloadStreamLevel targets minimum Loaded data, without a live Level view, native
population or gameplay hooks. An Active target is AlreadyAtTarget; pending Active
coalesces to its stronger token. Pending/committed unload rejects preload rather
than reversing discard. UnloadStreamLevel also discards Loaded data. A later
LoadStreamLevel constructs from the retained configuration without decoding again.
Terminal history eviction cannot release that configuration or its charges.

SetLevelVisible queues the qualified group's existing extraction gate for a later
WorldTransition. Hide/show preserves each member's visible/update flags, viewpoint
selection and lifecycle. Hidden members keep updating. Reacquire the manager for
each callback; neither presentation nor preparation grants cleanup authority.

The [Phase 4 checkpoint](../../../specs/013-level-centric-management/evidence/us2-manager.md)
verifies both compiler graphs, all supported native configurations, actual includes
and selected MuMu execution; production migration/full cross-story acceptance is
explicitly separate.

The [Phase 8 checkpoint](../../../specs/013-level-centric-management/evidence/us5-preload-presentation.md)
verifies data-only preparation/discard/retained activation and independent
presentation through both real games, with current native/header/profile/package
regressions. [Final traceability](../../../specs/013-level-centric-management/evidence/traceability.md)
now reconciles all six manager activities, both issuers, terminal history after
travel and actual production/lifecycle acceptance on Windows/MuMu.
