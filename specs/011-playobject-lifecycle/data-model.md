# Data Model: PlayObject and PlayWorld

Date: 2026-11-02. Authority: [spec](spec.md), [ADR-0024](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md). C++ structures below describe native logical records, not a serialized format or frozen ABI.

## Ownership graph

| Owner | Owns | Borrows |
|---|---|---|
| Launcher bootstrap/application | `Core::Owned<IGameInstanceSource>`; source's Framework application/arena | Host/device facilities under existing rules |
| Framework application source | Immutable PlayGame factory/configuration; fixed access arena | Nothing global; never retains a closed World |
| EngineRuntime session | ObjectTable/ClassRegistry, IGameInstance adapter, Asset service, current native World | Application source; host graphics/byte source |
| Private PlaySessionAdapter | `Core::Owned<PlayGame>`; type catalog; fixed record/command arrays; one PlayWorld provider | Session ObjectAccess/ClassRegistry, native World while open, Asset access, diagnostic/query seats |
| Native ObjectTable | `Core::Owned<Object>` for each PlayObject | No gameplay-layer owner/control dependency |
| PlayWorld / input / object-borrow values | Captured validation data only | Application arena until root destruction |
| Renderer/RenderCore | Existing technical cache/upload/residency ownership | Extracted values; no PlayObject/World pointer |

Framework owns logical gameplay lifetime. Native store ownership and apply authority remain in EngineRuntime. PlayObject has a private binding to one provider/record and one root entity, never a second object identity.

## 1. Application validation arena

One fixed aligned reservation, at most 64 KiB, at most 64 slots. Session and World slots share this budget; kinds do not change without generation advancement. No reference counts, shared ownership, global resolver or per-copy allocations.

Immutable root fields: owner thread ID, selected limits, allocation/accounting data. A slot contains:

- Kind: Session or World.
- Slot generation (32-bit, nonzero, never wraps; saturating slots retire).
- State: Free, Bound/Opening, Open, Closing, Closed or Retired.
- Captured ObjectTable domain, WorldId/WorldGeneration for World slots.
- Private provider pointer and, only while bound, private native World pointer.
- Monotonic operation/callback epoch; current permitted stage and current object/caller tag.
- Current borrowed committed-input pointer only during permitted invocation.
- Access/failure flags and fixed diagnostics, not a retained graph.

Session slots support setup/type-registration and high-level session access. World slots bind one candidate/current World. Source allocates a session slot before OnInit, fills its real objectDomain before issuing access, and allocates a World slot during opening. Failure expires every acquired binding.

Invalidation order: deny new normal operations; finish required cleanup; clear provider/World/input pointers; advance generation or retire; recycle. World views cannot address a recycled binding. Callback epochs never wrap. Before normal issuance, reserve 2*maxObjects+8 terminal epochs for a World slot and eight for a Session slot. Near exhaustion, reject further normal dispatch, end the scope with a recorded capacity failure, and use the reserved unique epochs for required closing/stop/release/shutdown attempts. Retire that slot after cleanup instead of resetting/wrapping its epoch. Visitors/construction guards consume no new hook epoch. Tiny-counter fixtures verify terminal cleanup still completes exactly once.

The source outlives all supported uses of arena-bearing values, including across session reset. Calling through a value after the entire application root is destroyed is outside the native borrow contract. Pure object references and copied snapshot values remain inert data without that pointer lifetime.

## 2. PlayWorld value

Private logical payload:

- Opaque arena borrow.
- Slot index/generation.
- Captured session object domain and full World identity.
- Access ceiling: Normal or Cleanup.
- Optional bound invocation epoch/caller tag for cleanup-limited access.

Normal values can be retained across permitted invocations while that World remains open. Effective permission is the intersection of slot state, current internal stage, owner thread and view ceiling. A cached normal value cannot grant normal rights during Stop/Release.

Validation precedes provider access: valid root borrow → owner thread → slot range/generation → domain/World identity → state/stage → ceiling/epoch → provider. Wrong-thread calls read no mutable provider state.

## 3. PlayObjectRef

Value payload: existing 16-byte ObjectId plus 64-bit WorldId and WorldGeneration. No provider pointer or ownership. All construction is framework-controlled. Equality/hash compare the complete value. A syntactic nonzero identity is not an IsAlive/global lookup.

Liveness is observed through a live PlayWorld:

| State | Meaning |
|---|---|
| Pending | Native object admitted; prepare/start not yet both successful |
| Ready | OnStart succeeded and no ending request was accepted |
| Ending | Logical ending/cleanup/native retirement is in progress |
| Expired | No live matching instance in that World/session |

Inspect/Find use the [public result matrix](contracts/gameplay-api.md#inspection-and-typed-lookup-result-matrix): well-formed same-World Pending/Ready/Ending/Expired are successful observations; only compatible Ready Find issues a borrow. A present record of incompatible T is InvalidArgument for Find even when Pending/Ending; Inspect is untyped. A stale record returns Success/Expired without inspecting a reused occupant. Invalid/malformed/foreign references return InvalidArgument, expired World access returns Cancelled, unsupported stage returns InvalidTransition and wrong thread returns ThreadViolation before mutable reads. State/ref fields are usable only on success; every failure has an empty borrow.

## 4. Native admission and Framework record

Reserve Framework capacity/requested bytes before invoking a constructor. Native initialized creation reserves slot/admission metadata, constructs, privately binds the candidate, validates it, then stamps/publishes the native identity. Constructors see no valid identity/World. No author lifecycle executes during binding. The factory/constructor may throw and is caught by CreateInitialized. The private allocation-free noexcept binder rejects with false; it is not a throwing failure source. Both recoverable paths unwind unpublished native/Framework reservations, advance/retire the candidate generation and leave output unchanged, with no lifecycle hooks.

Per-object record fields:

- Existing ObjectId and captured World binding; private native EntityId; cached static ClassInfo reference for typed lookup and failure context, never a new type identity.
- Admission order (never reused as identity).
- Lifecycle stage and attempt/success flags.
- Prepared/started/stop-attempted/release-attempted flags committed before callbacks.
- Pending-preparation boundary number.
- Current/desired update-enabled flags, visibility.
- Initial/current/final placement values, explicitly identity-initialized.
- Optional PlayVisual tuple and last fixed visual status.
- Stable first ending reason, independent of the first bounded failure summary. Accepted self-removal followed by an OnUpdate return/exception failure keeps Removed; the update failure is still recorded (as the first failure if none preceded it). Required Stop/Release attempt counts and peer updates do not change.
- Requested native object bytes; metadata charge.
- Native-retirement status.
- Private NativeReleaseReady terminal bit, mirrored into the native object before binding detachment; native disposal needs no provider after that point.

Records remain charged while native instances are still pending destruction. End-of-tick release may leave a cleaned native object awaiting the Runtime's next safe-point flush. Reap it at the next adapter boundary or checked close; public lookup never provides Ready access to it. On close, ObjectCloseAccess destroys fully cleaned native instances before releaseReady=true.

Existing ObjectId is the sole object identity. Private record indices/queue indices are not public object IDs.

## 5. Spawn configuration and type catalog

PlaySpawnDesc contains an identity-initialized Transform, updateEnabled=false, visible=true, and optional PlayVisual. Class metadata remains the existing four-field ClassInfo.

Typed `Create<T>`(desc,args...) invokes T's native constructor during admission; arguments are call-borrowed/forwarded now, not captured in an unbounded deferred command. OnPrepare/OnStart are deferred. Constructors may store project-owned initial data but cannot run gameplay commands. Named creation uses an explicitly registered default factory; types with a null factory remain typed-only.

The per-session gameplay type catalog stores at most 128 ClassInfo references and validates descent from PlayObject before native construction. Names/factories do not self-register. Registering the same class is idempotent; different classes with the same name reject.

## 6. Lifecycle states and transitions

| Stage | Next allowed actions |
|---|---|
| Admitted / Pending | Prepare at eligible boundary, or cancel without lifecycle if never entered |
| Preparing | Mark prepare attempted; failure/self-removal goes to Ending |
| Prepared | Start once when the native World is Playing |
| Starting | On success mark started; a self-removal then requires Stop |
| Ready | Eligible updates; settings/placement/visual requests; removal |
| Ending | No further update or new mutation; current callback may finish |
| Stopping | One stop attempt only if start succeeded |
| Releasing | One release attempt only if prepare entered; no World access |
| NativeRetiring | User hooks complete; native safe-point ownership still charged |
| Expired | No lookup borrow; no reactivation/resurrection |

Whole-level close: mark complete population Ending → reverse-order Stop pass → reverse-order Release pass → native disposal → expire World slot → release backing World. Startup rollback uses the same two passes. Unprepared native objects are disposed without invented hooks.

Per-object runtime cleanup may discover more ending peers. It drains only the finite admitted set before native flush. No creation is admitted during cleanup/native release, so occupancy cannot replenish the drain.

Cleanup requires an outer dispatcher-safe boundary: no author hook or nested lookup visitor may still be on the stack. NativeReleaseReady is set only after required hooks and internal detachment complete. Failed adapter ticks do not cause Runtime native flush; pending instances remain owned for checked shutdown.

## 7. Invocation stages and temporary values

Stages: Configure, LevelSetup, NativeConstruction, NativeBinding, Prepare, Start, GameFrame, ObjectUpdate, LookupVisitor, GameClosing, ObjectStop, ObjectRelease, SessionShutdown, NativeRelease, Idle. These are Framework-private permissions, not public engine phase replacement. NativeConstruction/NativeBinding allow no public gameplay commands, including through a previously saved normal World view. SessionShutdown uses the Session slot's reserved terminal epoch, latches its attempt before dispatch, permits local session cleanup/bounded diagnostics and rejects all World commands.

- Each framework-dispatched user hook has a fresh operation epoch. LookupVisitor is an ordinary nested visitor, not another lifecycle dispatch: it inherits the enclosing epoch/permission ceiling and does not advance/restore the active epoch. Outer input views/borrows therefore remain valid until the enclosing hook returns. The lent T& remains call-only even though a checked value may be used again within that enclosing scope.
- `Find<T>` captures that epoch in a move-only `PlayObjectBorrow<T>`.
- Borrow.Use validates epoch, scope, native identity, Ready state and type before lending T& for one ordinary call. It neither owns nor pins the target.
- PlayInputView captures the current allowed invocation epoch. ReadSnapshot copies from the committed input only after validation.
- Retained checked values reject after expiry. Retained naked C++ references/pointers obtained inside a borrow remain unsupported misuse.
- The high-level game-frame hook supplies a normal manager operation scope with no PlayObject callback active.
- OnStop is cleanup-only. OnRelease and NativeRelease reject all World commands; duplicate self-destroy can report AlreadyEnding without reaching World.

## 8. Placement, visuals and viewpoints

All object entities are roots. Get/SetTransform operates on logical local placement (also world placement in this scope). Validate finite fields, quaternion squared norm within 1e-4 of one, and finite composed matrix; reject without mutation. Zero/nonuniform scale can be geometric placement, but a selected viewpoint must also satisfy TryMakeViewFromWorld's NV1 affine/conditioning rules.

PlayVisual is mesh/material AssetIds. Empty visual is valid logical gameplay. Selected IDs must belong to the authored selected content and have compatible kinds. The World-level visual association table coalesces at most 64 distinct tuples over the cache lifetime; individual release does not reclaim renderer cache quota.

PlayViewpoint contains object reference, vertical FOV, near/far with explicit defaults. SetViewpoint accepts a pending same-World reference and resolves only when Ready. Parameters use NV1; a selected object's later invalid view placement is rejected. Expired viewpoint produces the existing empty-view extraction outcome.

Renderer feedback key: current session/World, scene AssetScope, tuple, device epoch, surface generation. Public visual states: None, NotRequested, Loading, Ready, Failed, Unavailable. Ready denotes content/pipeline eligibility, not a promise of scanout or every future frame's admission. Query only reads the latest normal-render observation.

## 9. Failure and close records

Use RuntimeResult at call boundaries. Persist only fixed bounded summaries: code, severity, callback/event, object/type identity, ending reason, stage≤48 bytes and message≤192 bytes. Extra failures increment counters; first failure/provenance is retained under existing bounded diagnostics.

PlayRequestResult: RuntimeResult plus Accepted/AlreadyEnding (meaningful on success).
PlayCreateResult: RuntimeResult plus reference (valid only on success).
`PlayLookup<T>`: RuntimeResult, reference state and optional checked Ready borrow. Success carries the state and an optional borrow only for compatible Ready. Pending/Ending/Expired success has no borrow; error state/ref fields are unusable and borrow is empty.

Ending reasons: None, Removed, LevelChanged, SessionEnded, StartupFailed, PrepareFailed, StartFailed, UpdateFailed. SessionEnded intentionally groups shutdown/device reset because current host provenance does.

GameCleanupResult: result plus releaseReady. A callback error can have releaseReady=true after all Framework-owned World borrows/native actors are cleared. Protected incomplete cleanup has releaseReady=false and retains closing/candidate ownership. Retry uses recorded attempt flags and resumes internal cleanup only.

The same checked shape covers session OnShutdownChecked, so PlayGame.OnShutdown failures cannot disappear into the old void seat. Session teardown retains the adapter until safe release is certified. Candidate-origin level-transition requests are tagged with the candidate identity, buffered until a later committed boundary and discarded on startup rollback/retained close; cleanup cannot schedule a future level.

## 10. Default bounds and accounting

| Resource | Default | Accounting |
|---|---:|---|
| Application validation slots | 64 | Session and World bindings; saturation retires slots |
| Application validation storage | 64 KiB | One aligned fixed reservation; no per-view metadata |
| Admitted objects/session | 2048 | Pending, Ready, Ending and NativeRetiring included |
| Pending preparation entries | 2048 | References to admitted native instances, not closures |
| Coalesced commands | 4096 | Fixed admission; duplicate idempotent requests do not add entries |
| Gameplay types/session | 128 | Existing static ClassInfo references |
| Distinct visual tuples/World cache | 64 | Lifetime quota, not just currently visible tuples |
| Framework metadata/session | 4 MiB requested | Records/queues/catalog/fixed summaries; charge aligned capacities |
| Native object storage/session | 8 MiB requested | ClassInfo.size/sizeof(T), charged until native disposal |
| Individual requested object size | 64 KiB | Checked before factory/constructor |
| Render observation feedback | 32 KiB | 64 records + one fixed rejection witness |

Requested bytes exclude allocator overhead, ObjectRuntime table storage and game-owned nested allocations. Existing Asset/GPU/packet/diagnostic pools and whole-process RSS ceilings remain separately binding. No per-object Asset scopes or three-demands-per-object design is allowed.
