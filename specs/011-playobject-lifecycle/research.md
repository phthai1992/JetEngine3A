# Research: PlayObject and PlayWorld

Date: 2026-11-02. Feature: [spec.md](spec.md). Research is complete; no product or technical clarification remains unresolved. These implementation decisions are governed by [Accepted ADR-0024](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record), explicitly approved on 2026-11-02; source work remains pending.

## Research method and planning gate

At the original pre-design checkpoint, the constitution check permitted research/design only, and ADR-0024 remained Proposed. The owner subsequently explicitly accepted the reviewed ADR on 2026-11-02, satisfying Constitution IV for this scope. No repeat approval is required; authoritative module/lifecycle synchronization and native/device evidence remain implementation obligations. No constitution waiver, Foundation change or runtime implementation is made by this record.

Three read-only research workstreams inspected actual access/identity rules, runtime integration and build/content validation. Their findings were reconciled against authored source rather than historical README checkpoints. Research questions and dispositions are below.

## R1 — Keep the gameplay facade in GameFramework

**Decision:** Add GameFramework at the existing Framework ownership boundary. PlayObject derives from ObjectRuntime::Object; PlayWorld is a checked value facade over the one engine World. Native entities remain flat simulation records.

**Rationale:** World already implements placement and extraction and is explicitly forbidden from depending on gameplay. GameFramework can translate handles, choose viewpoints and implement behavior through public Engine contracts. A generic provider inside World would enlarge the technical public contract without another implemented provider.

**Alternatives considered:** Direct World APIs via an Engine-owned object-operation interface; moving the gameplay base into Engine; a second simulation World. The requester selected the thin facade; none of the alternatives is required.

**Evidence:** [runtime layers](../../Docs/Architecture/09-runtime-layers.md), [dependency rules](../../Docs/Architecture/03-dependency-rules.md), World/Public/World.h, Framework/Source/GameFramework/README.md.

## R2 — Safe stale access without reference counting

**Decision:** A Framework implementation of a new Engine-owned IGameInstanceSource owns an application-lifetime validation arena: 64 scope slots, at most 64 KiB of aligned validation storage, allocated once. Session and World bindings use slots from that arena. Slot generations advance on close and retire at saturation; no generation/operation epoch wraps or resets across session recreation. There is no per-copy allocation, tombstone chain or reference count.

PlayWorld contains an opaque arena borrow and captured slot/generation/session-domain/World identity plus an access ceiling and, for cleanup views, an operation epoch. PlayObjectRef is pure value data: existing ObjectId plus full WorldId/WorldGeneration. Neither owns a World/provider. Reserve 2*maxObjects+8 terminal epochs per World slot and eight per Session slot before normal dispatch issuance; near exhaustion use that reserve for exact terminal cleanup and retire the slot without wrap/reset.

**Rationale:** ObjectAccess and AssetAccess currently contain raw owner pointers and are explicitly session borrows. They cannot validate a copied value after session destruction. A stable, explicitly owned arena can reject stale slot generations before dereferencing a provider. The application's source survives Launcher Init/Exit resets.

The accepted dependency rules prohibit reference counting at any layer. Private intrusive counters would violate that rule even though the mechanical checker mostly scans ObjectRuntime public headers. ADR0022's existing resource-pin ownership is a separate exception and is not extended.

**Root lifetime:** Arena-bearing values are borrowed until the application source itself is destroyed. Guaranteed safe World/session expiry applies while that source lives. Invoking a value after destruction of its entire application root is unsupported native borrow misuse, not a promised post-free check. Sources outlive sessions and all supported uses of their values. Object references and copied input snapshots contain no arena/provider pointer and may remain inert data.

**Alternatives considered:** shared/weak pointers, private intrusive reference counting, process-global registries, stale raw World/adapter pointers, one retained metadata record per copied view. Rejected for authority, lifetime or unbounded-retention reasons.

**Evidence:** dependency rules 19–20 and pointer conventions; ADR0011; ObjectTable.cpp domain dispenser; ObjectId.h; JetEngineApp.cpp bootstrapInitialized_ block; RuntimeResult.h ownership conventions.

## R3 — An application-owned source, not a static current game

**Decision:** Add IGameInstanceSource::Create(GameInstancePtr& out) -> RuntimeResult. Launcher bootstrap owns `Core::Owned<IGameInstanceSource>` once; Runtime borrows the source and owns each created session adapter. Preserve the no-argument GameInstanceFactory constructor/path. Generated composition selects exactly one source path by profile.

Append read-only objectDomain and a session-borrowed diagnostic sink to GameInstanceContext. Runtime supplies its actual ObjectTable domain; Framework does not create a dummy table or another domain dispenser.

**Rationale:** The existing captureless factory cannot carry a persistent arena. Bootstrap is already initialized once and survives session reset. An Engine-owned virtual source preserves downward compilation; only the project-selected implementation knows Framework.

**Alternatives considered:** global factory state; resetting the arena with every adapter; modifying the Forge entry; changing the legacy factory ABI in place. Rejected.

**Evidence:** LauncherProjectBootstrap.h/.cpp; JetEngineApp.cpp: Init bootstrap, Exit and Runtime construction; EngineRuntime constructor; IGameInstance.h.

## R4 — Exact start and checked close need public Engine seats

**Decision:** Extend IGameInstance with default-success OnWorldReady(World&), invoked after native BeginPlay/settlement and before candidate publication. Settle again after it succeeds. Add OnWorldClosingChecked(World&, ObjectCloseAccess, WorldCloseReason) returning GameCleanupResult {RuntimeResult result; bool releaseReady}. Its default invokes legacy OnWorldClosing and returns completed success. Keep the legacy seat supported.

Reasons are Replaced, SessionEnded and StartupFailed. The current host does not provide reliable separate device-reset/shutdown provenance; both map to SessionEnded. Add a default-compatible OnShutdownChecked returning the same GameCleanupResult, so high-level shutdown errors are propagated instead of disappearing through the old void seat.

**Rationale:** OnWorldOpening runs in Created, not Playing. First-OnTick start would let Initialize succeed before a startup OnStart failure. Current close is void and ignores cleanup failures, so it cannot satisfy truthful failure outcomes.

**Close disposition:** Callback failure and unsafe ownership are distinct. Framework normally finishes both cleanup passes/native releases even if author callbacks fail, returns releaseReady=true with a failure result, and prevents replacement from being reported successful. If protected World borrows/native instances remain, releaseReady=false retains the active/candidate World and close state; it is excluded from Tick/extraction. Retry performs only unfinished internal cleanup, never repeated author callbacks.

Native close/Asset failure is aggregated without replacing the original startup/update failure. A retained local candidate must not fall out of unique_ptr scope. Completed shutdown may reach Terminated and return the recorded failure; incomplete shutdown retains ownership. Host reset/release is allowed only after Terminated. Preserve existing Runtime destructor termination if safe finalization is impossible.

**Alternatives considered:** starting inside OnWorldOpening; lazy start on first frame; destructor callbacks; ignoring close errors. Rejected.

**Evidence:** WorldContext.cpp ApplyPendingTransition/NotifyClosing; EngineRuntime.cpp Initialize, Tick, BeginShutdown, FinalizeShutdown and destructor; ADR0007/0012.

## R5 — Guard native admission and destruction backdoors

**Decision:** Add generic, default-accept ObjectRuntime admission/destruction-request hooks plus initialized client creation. They reference only Core/ObjectRuntime types.

Initialized creation reserves a candidate identity, constructs, runs a call-borrowed noexcept private binder, validates admission and publishes/stamps identity. Factory/constructor exceptions are caught, while the allocation-free noexcept binder rejects with false; either recoverable failure leaves output unchanged, unwinds unpublished reservations and advances/retires the candidate generation. Exceptions escaping the binder terminate rather than participate in rollback. A per-table guard rejects nested admission during binding. PlayObject's final admission override requires owned mode and a matching private Framework binding; external registration/unbound raw creation is rejected.

The final PlayObject destruction-request hook validates the current scope/stage, marks Ending and enqueues bounded cleanup, with no user callbacks or allocation. Raw ObjectAccess.Destroy during a permitted gameplay phase takes the same route; calls during native flush/release or unsupported phases reject. After cleanup a private NativeReleaseReady bit permits disposal without touching detached provider state. Legacy Object subclasses default-accept. Native owner apply remains gated by checked cleanup readiness; a failed adapter tick or retained close must not blindly flush pending managed instances.

**Rationale:** Merely hiding ObjectAccess leaves advanced-consumer bypasses. Derived callbacks cannot be recovered from a base destructor, and native ReleaseSlot clears identity before destruction. Framework must complete lifecycle before native ownership is released.

**Alternatives considered:** polling native pending flags; destruction callbacks from Object::~Object/PlayObject::~PlayObject; a second object table per World; TLS creation authority; unguarded immediate native destruction. Rejected.

**Preservation:** ClassInfo remains four fields, ObjectId remains 16 bytes, ObjectRuntime remains Core/standard-library-only. World:Object stage 3, entity IDs/storage, tracing GC, reflection and codegen stay deferred. Admission validation blocks publication, not arbitrary instructions inside an unauthorized raw constructor; constructor gameplay side effects remain unsupported misuse. The normal managed creation path denies gameplay for the whole constructor/binder/commit span and rolls back its private reservation on failure.

## R6 — Public callbacks and operation returns

**Decision:** All five overridable PlayObject hooks return Core::RuntimeResult, with the approved parameter lists; OnStop/OnRelease are not noexcept so the dispatcher can catch author exceptions and continue cleanup. Defaults return Success. Native destructors remain noexcept and dispatch no gameplay hooks.

RequestDestroy returns PlayRequestResult {result, Accepted|AlreadyEnding}. Rejection is a RuntimeResult failure. Creation returns PlayCreateResult {result, object}; failure contains no published reference. `Find<T>` returns a result/state plus an epoch-bound move-only `PlayObjectBorrow<T>` only for Ready. Borrow.Use(visitor) revalidates before lending T& for the call. The API matrix fixes successful same-World Pending/Ending/Expired without a borrow and compatible Ready with a borrow; invalid/foreign references, incompatible live types and scope failures return errors with unusable state. Inspect is untyped; a live Find type mismatch takes precedence over Pending/Ending, and stale target lookup never examines a reused occupant.

PlayObject::Input() returns a small checked PlayInputView; ReadSnapshot(out) copies only when requested. The arena holds the current borrowed committed-input pointer only during a permitted invocation. Retained views expire, while copied InputSnapshot values remain ordinary data.

**Rationale:** This reuses the repository's explicit error model and supports all failure scenarios. A bare returned reference cannot detect its own later expiry. Raw pointers are not persisted as gameplay references. Reusing ClassInfo/Cast avoids RTTI/reflection.

**Typed metadata guard:** Add a compile-only JetDeclaredClass alias to the existing JET_OBJECT_BODY macro. Gameplay Register/Create/Find require that alias to name T itself, and check requested metadata size/type before construction/publication. Otherwise an accidentally inherited StaticClass on an undeclared derived type could make typed lookup accept the wrong C++ sibling. This adds no ClassInfo field or second runtime type identity; existing macro users gain the alias automatically.

**Numeric policy:** Validate double-to-float delta once before any update callback; positive time converting to zero/non-finite rejects the update step without partial behavior dispatch. Gameplay input is the unchanged committed sample.

**Alternatives considered:** void hooks plus ambient last-error, throwing across the host boundary, mandatory PlayContext, unconditional pointer conversions, copying input into every record each frame. Rejected.

**Primary references:** [Microsoft virtual functions](https://learn.microsoft.com/en-us/cpp/cpp/virtual-functions?view=msvc-170), [Microsoft destructors](https://learn.microsoft.com/en-us/cpp/cpp/destructors-cpp?view=msvc-170), [Android C++ support](https://developer.android.com/ndk/guides/cpp-support). Existing ClassInfo.h and RuntimeResult.h define local constraints; compiler exception settings must be verified on both native graphs.

## R7 — Dispatch cohorts and permissions

**Decision:** Initial declaration precedes a fixed preparation cohort; OnWorldReady starts that cohort. During a frame: validate time, capture pending work/apply update settings, prepare/start the eligible cohort, invoke the high-level game's manager frame hook, then object updates in admission order. Creations from any author hook get native admission now but preparation/start no earlier than the next boundary.

Cleanup at an outer dispatcher-safe boundary drains the finite ending set before the Runtime native flush on successful adapter ticks, including cascading peer removal. Nested lookup visitors inherit the enclosing epoch and cannot trigger cleanup before the outer hook unwinds. On fatal adapter failure the existing failed-tick early return retains pending ownership for checked shutdown. Creation is forbidden during stop/release, so no new occupancy can replenish the drain. Whole-level close marks all ending and performs all reverse-order stops before all reverse-order releases. Candidate-origin level requests are buffered until commit confirmation and discarded on rollback; session-origin worldless requests can recover from completed transition failure. First ending cause and failure diagnostics are independent: accepted self-removal followed by an update failure keeps Removed, reports the failure, runs required Stop/Release once and leaves eligible peers updating; an update failure without an earlier cause uses UpdateFailed.

Permissions are per explicit arena/provider, never TLS/global. Normal views can span permitted gameplay invocations; callback-limited borrows/input/cleanup views also match the current epoch. Cached normal views intersect current-stage restrictions and cannot bypass OnRelease.

**Rationale:** Native object pending flags stay alive until Runtime's safe point; cleanup must run even if an author hook returns error. Counter flags are committed before invoking a callback so failure cannot replay it.

## R8 — Thin placement and visual selection, honest display readiness

**Decision:** Each admitted PlayObject has an internal root entity; no attachment/component model. Read/write placement uses existing World APIs; validate finite components, unit quaternion tolerance and finite composed matrix before mutation. Selected viewpoints additionally pass the existing checked view inverse; viewpoint parameters use NV1. Failed setters leave state unchanged.

Visual selection is logical mesh/material IDs; no per-object Asset scope or triplicated demands. Reuse the current World scope and RenderCore cache. Add a graphics-free read-only per-content status query on the EngineRuntime game-contract surface, backed by bounded Renderer/RenderCore feedback. Match World/scene scope, content, device epoch and surface generation. Ready requires real residency completion and compatible display pipeline, never just CPU Ready or aggregate draw counts. Query causes no Ensure/IO/upload/demand admission.

Feedback is at most 64 content records plus one fixed first-admission-failure witness, at most 32 KiB; retain codes/stamps, not unbounded strings. Surface loss makes display unavailable without ending gameplay. Never-observed hidden content is NotRequested. Native content caches may retain resources after the last object; frame leases/fences remain authoritative.

**Alternatives considered:** per-object asset scopes; CPU Ready as visual Ready; per-actor refcounted GPU eviction; widening the cooker/manifest. Rejected.

**Evidence:** AssetSessionService.h defaults 32 scopes/1024 demands/64 requests; GpuContentStore.cpp 64 entries; SceneRenderer.cpp retention and scope selection; ADR0015/0016/0022; fixed three-record ProjectContentDesc.

## R9 — Keep historical consumers; explicit PlayObjects composition

**Decision:** Retain SandboxGameInstance/ContentValidationGameInstance, existing factories/tests and default Legacy composition. Add SandboxPlayGame/ContentValidationPlayGame in the same project modules with ApplicationFactory metadata selected by CompositionProfile=PlayObjects.

Both profiles share the one Launcher and Engine sources. Managed profile outputs, staging, generation, receipts and Android IDs are separated. Source/profile mismatch fails closed. Managed Sandbox keeps 194 visuals plus an invisible viewpoint; ContentValidation keeps 132 visuals plus viewpoint. Each profile has an input mover, a time-driven target and a non-PlayObject manager. Their witnesses use managed identities, not fake legacy entity diagnostics.

**Rationale:** Legacy tests require concrete legacy class pointers, one object/class counts, exact entity counts and Sandbox marker/input payloads. A separate profile preserves those contracts while actual new consumers prove the public API.

**Alternatives considered:** rewrite historical evidence; reduce the apps to two drawables; duplicate Launcher; silently use Legacy when managed metadata is absent. Rejected.

## R10 — Limits, measurements and validation

**Decision:** Engineering defaults: 2048 admitted objects (including pending/ending); 2048 pending preparations; 4096 coalesced commands; 128 registered gameplay types; 64 distinct visual tuples per World/cache lifetime; 4 MiB requested Framework metadata per session; 8 MiB requested native-object bytes per session; 64 KiB maximum requested size per object. Arena/feedback limits are separate above.

Requested bytes are not actual allocator footprint and exclude game-owned nested allocations and existing ObjectRuntime/asset/GPU pools. Existing whole-process/resource ceilings stay binding. No frame-rate claim is invented. Reserve before constructor side effects; tests inject tiny caps.

Register GameFrameworkTests and GameFrameworkPublicContractCompile on both native graphs, preserve native Legacy/Fixtures checks, and add a new managed production harness for both projects/configurations. Correctness covers 1000 objects/10000 steps, 100 World changes, 20 resets/surface cycles and every spec scenario. MuMu is emulator/native-bridge evidence, never physical/thermal certification. Feature010 P1/P2 scopes do not certify feature011.

**Alternatives considered:** one-time Windows tests only; mock visual readiness as GPU evidence; uncharged arbitrary allocations; new toolchain/library upgrades. Rejected.

## Resolved design inventory

### Implemented two-consumer proof (T004–T006, 2026-11-02)

Sandbox's private `SandboxGameplayPrototypes.h` implements a D/A input mover
(3 units/second on X) and a time target (2 units/second on Y).
ContentValidation's private `ContentValidationGameplayPrototypes.h` independently
implements W/S movement (4 units/second on Z) and a target moving on X at
1.5 units/second. Each owns only its own handle/state and consumes the existing
public World, InputSnapshot and FrameTime contracts. Neither legacy scene
population nor its game factory was changed.

Four new native tests check hand-computed displacement, independent instance
state, pause/zero-time suppression, deferred release, duplicate removal and
old-handle rejection after real EngineRuntime World replacement. Existing
ContentValidation assertions still require exactly 133 legacy entities.
Windows Debug passed 428 cases and Android Debug passed 401 cases, including
all four tests, public-header/negative compile checks and compiler dependency
evidence. Android used MuMu `127.0.0.1:16768`, ADB5061, API35, `libnb.so`.
Fresh reports and copied receipts are preserved at
`Saved/Validation/011-prototypes/b8002e8200c14ee3a9a45401cb517132/`.

The demonstrated shared needs are automatic scheduling, association with one
World, independent per-instance state, common input/time delivery, and ordered
removal/close coordination. These prototypes require their project caller to
schedule steps and issue removal manually; a pure entity handle cannot notify
behavior before World replacement. Extract those lifetime/access needs only.
The movement axes/speeds/input interpretation remain project-owned. This proof
does not claim managed APIs, automatic lifecycle, visual readiness or shipping
adoption already exist.

Access-root lifetime, stale views, Object identity/admission, native destroy interception, callback errors, ready/close hooks, manager scopes, visual feedback, profiles, caps and validation all have decisions above. Full contracts are in [contracts/](contracts/gameplay-api.md); detailed application-root and finalization limits are explicit, not hidden guarantees. Research agents made no source edits.
