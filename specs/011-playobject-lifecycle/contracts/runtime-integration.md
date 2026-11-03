# Runtime Integration Contract

Date: 2026-11-02. Accepted authority: [ADR-0024](../../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record), approved on 2026-11-02. This file defines accepted target changes; source migration and native/device acceptance remain pending. Predecessor contracts remain binding except for the ADR's explicit extensions.

## Dependency and authority

GameFramework consumes Core/Application/ObjectRuntime/Asset public contracts, privately integrates World/RenderCore and EngineRuntime, and exposes the EngineRuntime source only through a separate Host integration header. No Engine module includes Framework.

World storage, hierarchy, extraction, EntityId and WorldId stay unchanged. ObjectRuntime remains Core/standard-library-only. Renderer/RenderCore observe content identities, never gameplay objects. No new Forge include or Foundation host role is introduced.

## 1. Application source and read-only session context

Add an Engine-owned public IGameInstanceSource with virtual destructor and:

```cpp
virtual Core::RuntimeResult Create(GameInstancePtr& out) = 0;
```

Success transfers a fresh session adapter; failure leaves out unchanged. Creation runs on the owner thread. A source can reject capacity before publishing an adapter. It owns no Runtime, World or graphics device.

Add an EngineRuntime constructor overload borrowing IGameInstanceSource& for its complete lifetime. Keep the legacy GameInstanceFactory constructor. A Runtime selects exactly one path. Catch source/factory exceptions, reject Success with a null adapter, and unwind any provisional output from a source that violates its unchanged-output-on-failure contract before publication.

LauncherProjectBootstrap owns `Core::Owned<IGameInstanceSource>` for selected PlayObjects composition. BuildLauncherProjectBootstrap initializes it once; JetEngineApp's existing bootstrapInitialized_ lifetime preserves it through Init/Exit resets. Generated composition chooses a project source factory; Launcher sees only the Engine interface.

The selected project ApplicationFactory returns RuntimeResult and fills `Core::Owned<IGameInstanceSource>`& on success, unchanged on failure. Add a checked bootstrap construction path: catch root-factory exceptions, reject null successful source and unwind provisional root ownership before any Runtime/view is published. JetEngineApp sets bootstrapInitialized_ only after this succeeds and reports failure through Init rather than unwinding through the Foundation callback. Legacy captureless factory selection remains unchanged.

Append defaulted GameInstanceContext fields:

- objectDomain: ObjectTable::Domain(), read-only by callback convention.
- diagnostics: session-borrowed IGameDiagnosticSink for startup/close as well as update.
- visualStatus: session-borrowed IGameVisualStatus defined below.

Existing positional construction/defaults and callers are migrated together; legacy consumers may ignore added fields. The source/arena outlives all sessions and supported view uses. Application-root destruction remains the outer native borrow boundary.

## 2. Ready notification and checked close

Engine-owned additions alongside IGameInstance:

```cpp
enum class WorldCloseReason { Replaced, SessionEnded, StartupFailed };

struct GameCleanupResult {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    bool releaseReady = true;
};

virtual Core::RuntimeResult OnWorldReady(World::World&);
virtual GameCleanupResult OnWorldClosingChecked(
    World::World&, ObjectRuntime::ObjectCloseAccess, WorldCloseReason);
virtual GameCleanupResult OnShutdownChecked();
```

OnWorldReady defaults to success. OnWorldClosingChecked defaults to invoking the existing void noexcept OnWorldClosing and returning completed success. OnShutdownChecked similarly delegates once to legacy OnShutdown by default; the managed override captures PlayGame.OnShutdown failure. Legacy seats remain supported with no-op defaults where necessary; existing overrides retain their behavior. No checked seat exposes Framework types or owner-control creation.

Fence exceptions escaping the new source/ready/checked-cleanup seats at their Engine-owned boundary. An escaping checked-cleanup exception reports failure with releaseReady=false; never infer safety from an exception. Existing legacy noexcept callbacks retain their native C++ contract. The managed adapter catches author-hook exceptions internally so ordinary author errors can still complete cleanup and return releaseReady=true.

Opening order:

1. Complete checked closing of old World before constructing/publishing a replacement.
2. Create native candidate and open its World asset scope.
3. OnWorldAssetScope, then OnWorldOpening while native phase is Created.
4. Managed adapter issues its facade, invokes PlayGame.OnLevelSetup, constructs the fixed initial cohort and attempts OnPrepare.
5. Native BeginPlay, then initial transform settlement.
6. OnWorldReady: managed adapter attempts initial OnStart exactly once.
7. Engine-owned settlement again, then commit candidate generation/publish as current.
8. Only after success may Initialize report success or rendering observe the new candidate.

Keep the opening candidate in owned transaction state once population access is issued. Exceptions from native begin/settlement or the ready seat take checked startup rollback while that World still exists, preserving the primary error; they must not unwind a local candidate past live Framework bindings. Failures before any population/access exists can release the unused candidate without inventing user lifecycle.

A candidate identity/scope is tracked privately during these calls, including visual-query validation; no callback sees an unrelated old current World. Any prepare/start failure preserves the primary error and invokes checked startup rollback.

Closing order:

1. Stop normal admission and end native play if begun. BeginCloseScope must reject Asset requests before game cleanup.
2. Open owner-issued ObjectCloseAccess.
3. Call OnWorldClosingChecked once per close attempt; Framework internally latches author hook attempts.
4. Framework marks all objects Ending, invokes the high-level manager closing hook, all reverse-order OnStop calls, then all reverse-order OnRelease calls.
5. Dispose fully cleaned native instances using close access; request/release backing entities and logical visuals.
6. Expire close access and inspect releaseReady. If false, skip native flush/DestroyAll and retain the pending native store/provider/World; pending native flags alone are not proof of safe release. Remove the current unconditional CloseWorldOutsideTheFrame flush on this path.
7. Only after managed release prerequisites are certified, perform Engine-owned flush/Asset-scope completion and reset World if all safety prerequisites permit it. Clear/expire the facade before provider destruction.

No terminal device-reset reason is invented: current ReloadReason/host paths group shutdown and reset, so PlayEndReason::SessionEnded covers both.

## 3. Failure disposition and retained ownership

GameCleanupResult distinguishes an author-reported failure from inability to release backing ownership.

- result failed, releaseReady=true: all managed World borrows/native instances are cleared despite hook failures. Release the old World safely, return/report failure and do not publish the requested replacement as a successful transition.
- releaseReady=false: retain the current or provisional candidate and its scope/provider; reject Tick/extraction/new replacement. Never let a local candidate unique_ptr fall out of scope and free a still-borrowed World.
- Retry obtains a fresh close capability and resumes unfinished internal cleanup only; hook attempt flags prevent replays.
- Keep the original startup/operation error primary; aggregate bounded cleanup failures separately.
- Independently captured IO/GPU ownership may remain in the existing service/pin owners without retaining a World pointer. Drain it according to existing acknowledgements/fences; do not conflate those services with author callback completion.

WorldContext gains explicit active/opening/retained-closing state, not another concurrent playable World. CurrentWorld returns only the usable active slot. Existing World::Tick has no Playing guard, so the context must exclude retained-closing candidates.

EngineRuntime BeginShutdown/FinalizeShutdown/rollback propagate close results. A fully completed shutdown may set Terminated while returning the recorded callback failure; failure is not turned into success. An incomplete shutdown must not reset adapter/ObjectTable/World/service ownership. Startup retry is allowed only after completed rollback, otherwise the Runtime remains in shutdown/retained-close disposition.

FinalizeShutdown invokes OnShutdownChecked after World close. It latches completed callback errors, still completes safe teardown, and returns them even after reaching Terminated. A releaseReady=false session outcome retains adapter/object ownership. Do not reset the adapter or call native DestroyAll before its checked session cleanup certifies readiness. OnInit failure is cleaned by the adapter before returning because the existing gameInitialized flag would otherwise skip native shutdown callbacks.

Preserve Runtime Tick's early return on a failed OnTick: it does not run DeferredRelease afterward. Successful managed OnTick certifies that all accepted managed native-release prerequisites are complete; object-local callback errors are recorded/handled locally and return success after safe drain. Fatal adapter failure retains pending ownership for checked shutdown, not an unconditional flush. A failed game/transition tick suppresses new frame publication until recovery or shutdown; initially successful opening can still render before the first Tick.

JetEngineApp checks Session()==Terminated before dropping Runtime/device/byte-source ownership or beginning another session. Preserve the existing Runtime destructor's fail-closed termination if finalization still cannot establish safety; do not turn that path into silent owner destruction or retry callbacks indefinitely. Log/report the original failure. Integration tests exercise the terminal path in a child process, not the user's session.

PlayGame.RequestLevel buffers a single coalesced request with origin provenance. A request from candidate setup/prepare/start is not forwarded during native opening: confirm commitment from a later GameUpdateContext.world matching that candidate, or discard it on rollback/retained close. A request from a live-session manager with no current World may recover from a completed failed transition. Safe-boundary forwarding of committed/session requests never invokes transition callbacks immediately. Closing/Release requests reject and cannot schedule surprise future levels.

## 4. ObjectRuntime managed admission

Add only generic ObjectRuntime types and protected hooks:

```cpp
enum class ObjectAdmissionMode { Owned, External };

virtual bool AcceptAdmission(ObjectAdmissionMode, ObjectId candidate) const noexcept;
virtual bool AcceptDestroyRequest() noexcept;
```

Defaults accept and preserve legacy Object behavior. The PlayObject overrides are final, private to the gameplay binding protocol and contain no author callback.

Add an ObjectAccess initialized-create seat with Engine-owned factory/binder types:

```cpp
using ObjectFactory = Core::Owned<Object> (*)(void* state);
using ObjectBinder = bool (*)(Object&, ObjectId candidate, void* state) noexcept;

Core::RuntimeResult CreateInitialized(
    ObjectFactory, void* factoryState, ObjectBinder, void* bindState,
    ObjectId& out) const;
```

The state values and function pointers are borrowed for this call only. Framework's typed Create erases a constructor thunk and supplies its private binder. Named Create validates ClassInfo and uses the existing default factory. ObjectFactory may throw; ObjectBinder is allocation-free/noexcept and signals rejection only by false. Tests recover from factory/constructor exceptions or binder false, not exceptions escaping the binder.

Algorithm/invariants:

- Reserve candidate/store bookkeeping and Framework quotas before the user constructor where the initialized path controls construction.
- Fully construct, bind private Framework association to candidate, validate admission, then stamp/publish native ObjectId/owner. No Resolve/Ready reference is published during initialization.
- Hold a per-table initialized-admission guard across factory/constructor, binder, AcceptAdmission and commit/unwind; reject nested same-table create/register before invoking another factory. No TLS/global creation context is used. Framework's NativeConstruction/NativeBinding stage spans its whole initialized call and restores the outer stage on all exits.
- Failed candidate generations advance/retire before slot reuse; output remains unchanged. Object factory ownership must be fresh transferred ownership.
- Apply AcceptAdmission to normal Adopt and external Register too. PlayObject requires owned mode and matching private store/scope/candidate binding; unbound raw Create/CreateByName and external registration reject.
- ClassInfo's four fields/static assertion and 16-byte ObjectId do not change.
- Add only a compile-time JetDeclaredClass alias to JET_OBJECT_BODY. Typed gameplay APIs reject a derived type that merely inherits another class's metadata; no runtime ClassInfo field or unrelated legacy Cast requirement is added.
- CreateInitialized catches factory/constructor exceptions and unwinds the unpublished candidate; binder false follows the same unpublished rollback. Both preserve out and advance/retire the reserved candidate generation. Binder/native admission/request hooks remain noexcept and allocation-free. A binder exception escaping noexcept terminates; catching it for normal rollback is not a supported path.
- Pre-reserve/check ObjectRuntime pending/free-slot bookkeeping before committing a request or invoking a logical admission hook, so allocation failure cannot leave Framework Ending without a recorded native operation. ObjectRuntime bookkeeping for managed native release must not allocate after author hooks have completed. This is not a new zero-allocation promise for unchanged World::FlushPendingRelease, which may retain its existing first-release reservation behavior.

On any failed admission, unwind the unpublished Framework reservation/private binding and native candidate together; failed unpublished destruction runs with gameplay authority denied. Raw legacy Create/CreateByName can still execute a C++ constructor before admission rejects it. The hook prevents publication, not arbitrary instructions inside that raw constructor. Constructor gameplay side effects or raw creation of managed classes outside the public managed path are unsupported misuse, not a promised security boundary; test rejection/no author lifecycle without claiming that the raw constructor never ran.

Current legacy Create return shape stays ObjectId; its managed-class rejection returns invalid identity. The new detailed initialized path returns explicit failure. No client gets ObjectControl, apply-scope construction or immediate destruction authority.

## 5. Native destruction requests and safe-point handoff

ObjectTable::Destroy validates native identity/thread, ensures bookkeeping can commit, invokes AcceptDestroyRequest for a new request and then records native pending destruction. Already-pending native requests can return their idempotent result without a second hook; they cannot mutate logical state or grant apply authority.

PlayObject's final hook has a provider-independent terminal branch: after native identity/thread validation, an internal NativeReleaseReady bit permits already-cleaned native disposal without accessing a cleared binding or expired arena. That bit is set only after author cleanup and backing-entity/visual detachment are complete; it is never game-settable. Unpublished rejected candidates have their own no-lifecycle unwind path.

For a not-yet-cleaned instance the hook:

- Validates application/scope/stage/thread and private binding.
- Reserves/coalesces ending work before changing logical status.
- Marks Ending immediately; permits no further update/usable Ready borrow.
- Runs no OnStop/OnRelease and allocates nothing.
- Rejects new requests during unsupported/native-apply/final-release phases; duplicate self-removal may report already-ending without a new World operation.
- Raw legacy ObjectAccess.Destroy while normal gameplay is permitted follows this hook too; a legacy native destructor cannot enqueue an unmanaged PlayObject release during owner flush.

Private adapter drains ending work only at a dispatcher-safe outer boundary after the enclosing author callback/visitor stack has unwound. Returning from a nested Borrow.Use never triggers lifecycle cleanup; A.Update → borrowB.Use → RequestDestroy(A) cannot release A before A.Update returns. Normal object-local failures are included in the finite drain. On successful adapter return, Runtime performs native object flush → entity release → transform settlement, then extraction later. On fatal/incomplete return it retains pending ownership for checked shutdown. Records awaiting native flush stay charged; reaping invokes no author hooks. Ending reason is write-once: accepted self-removal then a returned/throwing OnUpdate failure preserves Removed while recording the failure independently, dispatching required Stop/Release once and preserving eligible peer updates. If no ending cause was set, update failure chooses UpdateFailed.

At World close, only the owner-issued close capability performs immediate destruction, after two-pass user cleanup. Private Frame binding is cleared before native destructors. PlayObject/native destructors never call virtual derived lifecycle methods. Engine owner DestroyAll is a final fallback for ordinary objects; managed census must already be zero or the operation is an invariant failure, not an alternative lifecycle path.

Logical visual detachment clears the backing entity's drawable flag and any matching viewpoint before requesting deferred entity destruction. This also applies to startup self-removal: initial rendering may occur before a normal DeferredRelease step, so a pending native entity must not remain in a newly extracted scene merely because its slot has not yet flushed.

## 6. Graphics-free visual observation

Add GameContentStatus.h in EngineRuntime public contracts with:

- GameVisualQuery: session generation, full World identity, scene AssetScope, mesh/material AssetIds.
- GameVisualObservation: NotRequested/Loading/Ready/Failed/Unavailable, fixed RuntimeResultCode/stage ID, observation frame and scope/device/surface stamps.
- IGameVisualStatus::Query(query,out) -> RuntimeResult, owner thread, unchanged output on invalid query.

The normal game does not receive this internal service pointer; private adapter maps it to PlayObject.GetVisualStatus. Query validates current/candidate identity before observation. A valid opening World before display setup can report Unavailable/NotRequested, not an unrelated stale Ready.

RenderCore owns a separate technical RenderContentObservation type keyed by scene AssetScope/content and device/surface/frame stamps, using only Core/Asset/RHI-independent values. Renderer/cache use that lower-layer type. EngineRuntime translates it to GameVisualObservation after validating World identity. Renderer and RenderCore MUST NOT include GameContentStatus.h or acquire an EngineRuntime/World/Framework dependency for this query.

Runtime delegates to Renderer; Renderer/RenderCore read normal-render feedback only:

- Match scene AssetScope, not the cache's different technical lifetime scope.
- Resident requires all actual upload tickets complete.
- Display Ready also requires compatible pipeline/layout/binding preparation for current surface/device.
- Surface unload invalidates display Ready without dropping gameplay/native cache ownership.
- Query performs no Ensure, IO, demand or upload admission.
- Record per-content errors before early returns; at most 64 records plus one fixed first-admission-rejection witness, within 32 KiB.
- Do not retain RuntimeResult strings or consult aggregate LastRenderedItemCount to fabricate state.
- Preserve complete-scene/failure behavior and existing fence/lease retention; no cache eviction or new per-object resource pin scheme.

## 7. Composition profiles and compatibility

Add CompositionProfile=Legacy|PlayObjects to the resolver, platform generators/build/staging and validation receipt protocol. Legacy remains the default and preserves current outputs/factories. PlayObjects requires project ApplicationFactory and ApplicationHeader metadata; absence is a generation error, never a silent fallback. The integration header declares the checked Engine-owned source-factory signature; ordinary project behavior headers remain graphics/host-free.

Managed outputs:

| Area | PlayObjects location |
|---|---|
| Windows solution/projects | Build/Windows/PlayObjects/ |
| Windows runtime/tests | Binaries/Win64/PlayObjects/<Configuration>/ |
| Windows composition | Intermediate/Windows/ProjectSelection/PlayObjects/<Project>/ |
| Android generated/build/cache/staging | Build/Android/PlayObjects/ and Intermediate/Android/PlayObjects/ |
| Android APK/tests | Binaries/Android/arm64-v8a/PlayObjects/<Configuration>/ |
| Evidence | Fresh Saved/Validation/011-* directories with profile in every receipt |

Keep executable basenames in the existing family and derive managed Android IDs from project ID plus .playobjects (then existing Debug suffix), allowing explicit app selection. Cooked bytes/shader semantics remain unchanged; content-addressed cooked inputs may be shared read-only, while compiler/generation/staging caches remain profile-isolated. Staged provenance includes profile, descriptor, source, catalog and generated composition identity.

Legacy classes/tests remain. Add project-owned SandboxPlayGame/ContentValidationPlayGame and their types in the same modules. They use the shared adapter/application source. No Launcher project-name branch, second entry point or Framework-to-Project dependency is allowed. Ordinary managed examples require no backing entity/registry access or legacy marker payloads.

## 8. Documentation and ABI migration

Under the recorded ADR acceptance, synchronize module catalog, ownership/dependency docs, runtime lifecycle/layers, affected module README contracts, source/factory/close examples and validation inventory. Native Object vtable changes and new session fields require complete same-source rebuilds; no mixed-binary ABI compatibility is claimed. Existing low-level source consumers remain supported through default hooks/factory path and Legacy profile.
