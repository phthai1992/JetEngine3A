# Public Gameplay API Contract

Date: 2026-11-02. Feature: [spec](../spec.md). These native C++17 target contracts are governed by [Accepted ADR-0024](../../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record), explicitly approved on 2026-11-02. The source headers remain to be implemented.

## Module and header surface

Namespace: JetEngine::GameFramework. Ordinary headers: PlayObject.h, PlayWorld.h, PlayGame.h, PlayTypes.h, PlayInput.h, PlayObjectBorrow.h, PlayTypeRegistry.h. They use Core, Application, ObjectRuntime and Asset public types plus the approved Math gateway. They require no World.h, ObjectTable.h, EngineRuntime.h, Renderer/RHI or private include paths.

Host/PlayApplication.h is a separate integration header returning an Engine-owned IGameInstanceSource. Applications using it still select the one existing Launcher, never implement another OS loop.

## PlayObject

The class derives from ObjectRuntime::Object; its base ClassInfo has no named factory. Concrete types use the existing JET_OBJECT_BODY / JET_OBJECT_IMPL or NO_FACTORY facilities, with the additive compile-only JetDeclaredClass alias in JET_OBJECT_BODY. Gameplay Register/Create/Find require T::JetDeclaredClass to be T itself, so an accidentally inherited StaticClass cannot authorize an unsafe typed cast. Validate ClassInfo size/actual class on admission. This is class identity/factory reuse, not property reflection/code generation or a new runtime identity.

Approved parameter lists and selected return types:

| Member | Return | Contract |
|---|---|---|
| OnPrepare() | Core::RuntimeResult | Protected virtual, default Success; once after native identity and initial placement/configuration exist |
| OnStart() | Core::RuntimeResult | Protected virtual, default Success; once in a Playing World before publication/first update |
| OnUpdate(float deltaSeconds) | Core::RuntimeResult | Protected virtual, default Success; only eligible positive-time steps |
| OnStop(PlayEndReason reason) | Core::RuntimeResult | Protected virtual, default Success; once iff start succeeded |
| OnRelease() | Core::RuntimeResult | Protected virtual, default Success; once after any entered preparation |
| GetWorld() const noexcept | PlayWorld | Checked value, normal or cleanup-limited; invalid before association/during Release |
| RequestDestroy() | PlayRequestResult | Public receiver-removal command; can be invoked by any permitted caller with a valid temporary receiver borrow |
| SetUpdateEnabled(bool enabled) | Core::RuntimeResult | Coalesced next-boundary setting; not a lifecycle transition |
| SetVisible(bool visible) | Core::RuntimeResult | Next produced-scene visibility, independent of updates |
| GetTransform(Math::Transform& out) const | Core::RuntimeResult | Copy-out; unchanged output on failure |
| SetTransform(const Math::Transform& value) | Core::RuntimeResult | Validated before write; invalid input leaves state unchanged |
| SetVisual(PlayVisual value) / ClearVisual() | Core::RuntimeResult | Logical content selection; distinct-tuple quota checked before changes |
| GetVisualStatus(PlayVisualStatus& out) const | Core::RuntimeResult | Reads qualified observation, not CPU-ready or aggregate counters |
| Input() const noexcept | PlayInputView | Checked current-invocation view; no naked snapshot reference |
| EndingReason() const noexcept | PlayEndReason | Own metadata; None until ending |

Lifecycle callbacks are not noexcept: dispatcher catches exceptions, records bounded GameFailure and continues required cleanup. Native destructors remain noexcept and deliver no gameplay callbacks. User code must not directly invoke lifecycle hooks or delete managed instances; arbitrary casts/stored raw pointers are not supported capabilities.

SetTransform validates finite fields/unit quaternion/finite matrix, and current-viewpoint NV1 conditioning when applicable. Individual object failure does not silently stop peers. OnPrepare/OnStart failure has no OnStop; OnRelease cleans partial work. OnStop/OnRelease failures are retained without repeated notifications.

## PlayWorld

PlayWorld is a copyable, allocation-free checked value borrowing the application access arena. It owns no simulation or object graph. GetWorld().RequestDestroy(ref) and manager world.RequestDestroy(ref) are the common peer-removal path. No peer-taking RequestDestroy overload on PlayObject is required.

| Member | Return | Contract |
|---|---|---|
| IsOpen() const noexcept | bool | Conservative status; false for invalid, expired or unsupported-thread access |
| `Create<T>`(const PlaySpawnDesc& desc, Args&&... args) const | PlayCreateResult | Explicitly registered PlayObject type; capacity before constructor; native admission now, hooks at eligible boundary |
| CreateByName(std::string_view typeName, const PlaySpawnDesc& desc) const | PlayCreateResult | Explicit registered default factory; null/unknown/incompatible factory rejects before construction |
| Inspect(PlayObjectRef ref) const | PlayInspectResult | Successful Pending/Ready/Ending/Expired for a valid same-World reference; no borrow; use the result matrix below |
| `Find<T>`(PlayObjectRef ref) const | `PlayLookup<T>` | Successful non-ready state without borrow; compatible Ready yields a checked borrow; live type mismatch is InvalidArgument |
| RequestDestroy(PlayObjectRef ref) const | PlayRequestResult | Accepted, AlreadyEnding or explicit rejection; marks Ending immediately, never nested hooks |
| StartupVisual(PlayVisual& out) const | Core::RuntimeResult | Resolves selected typed startup mesh/material roles into IDs, without exposing payloads/IO |
| SetViewpoint(PlayViewpoint value) const | Core::RuntimeResult | Same-World reference and NV1; Pending selection allowed, used only after Ready |
| ClearViewpoint() const | Core::RuntimeResult | Selects empty view; no implicit fallback camera |

Typed Create privately erases a constructor thunk with call-borrowed arguments; it does not capture arbitrary deferred closures. The private initialized-admission binder is not public game authority. Named/default and typed-only construction share the same native identity, budget and binding validation. CreateInitialized catches factory/constructor exceptions; its private allocation-free noexcept binder rejects with false. Either failure unwinds unpublished reservations and leaves output unchanged; no lifecycle hook is invented. An exception escaping a noexcept binder terminates and is not a supported recoverable test path.

A successful RequestDestroy is not immediate memory reclamation. A self-request can finish its current callback; no subsequent update runs. Ready borrows expire on accepted removal. World close expires every issued view before provider destruction; same-level reload uses new identities. Surface changes do not expire a World view. If a started object's OnUpdate requests removal successfully and then returns failure or throws, OnStop receives Removed, the update failure is reported independently, Stop/Release are each attempted once and unrelated eligible peers still update. With no earlier ending cause, an update failure selects UpdateFailed.

## Inspection and typed lookup result matrix

The rows below apply after validating the issued World access, owner thread, scope identity, current stage and view ceiling. Inspect never returns a borrow. Find additionally requires the existing compile-only JetDeclaredClass check for T. No returned state/ref field is usable on a failed RuntimeResult; its borrow is always empty.

| Access/target condition | Inspect result / state | Find<T> result / state | Find borrow |
|---|---|---|---|
| Well-formed same-World Pending, compatible live type | Success / Pending | Success / Pending | Empty |
| Well-formed same-World Ready, compatible live type | Success / Ready | Success / Ready | Checked, bound to enclosing epoch |
| Well-formed same-World Ending, compatible live type, including NativeRetiring | Success / Ending | Success / Ending | Empty |
| Well-formed same-World stale/released target | Success / Expired | Success / Expired | Empty; never resolve a reused occupant |
| Live Pending/Ready/Ending target incompatible with T | Success / actual state (Inspect is untyped) | InvalidArgument / unusable state | Empty |
| Default/malformed reference, foreign object domain or different WorldId/WorldGeneration | InvalidArgument / unusable state | InvalidArgument / unusable state | Empty |
| Default/unissued World value | InvalidArgument / unusable state | InvalidArgument / unusable state | Empty |
| Expired/closed World view, including after session reset while the app root lives | Cancelled / unusable state | Cancelled / unusable state | Empty |
| Stop/GameClosing, otherwise valid same-World target | Success / actual state (Inspect is allowed) | InvalidTransition / unusable state | Empty |
| Unsupported stage for both operations: Idle/render/NativeConstruction/NativeBinding/Release/SessionShutdown/NativeRelease | InvalidTransition / unusable state | InvalidTransition / unusable state | Empty |
| Issued value used on wrong owner thread | ThreadViolation / unusable state | ThreadViolation / unusable state | Empty |

The stage rows apply to the operation attempted: Inspect is allowed during Stop/GameClosing, but Find is rejected there even when no Ready borrow could be returned. Inspect and Find both reject during Release. A closed/expired World is a scope error, whereas an expired target queried through a still-live issued view for that same World is a successful Expired result. An expired invocation epoch on a retained cleanup-limited view returns Cancelled when the operation's current stage is otherwise permitted.

Validation precedence: reject unissued World values; check immutable owner thread before reading mutable arena/provider state; validate slot/generation and captured session/World binding (expiry => Cancelled); reject a current stage that forbids the operation (InvalidTransition); validate any captured invocation epoch (expiry => Cancelled), then the view ceiling (InvalidTransition); validate reference shape and full scope; locate the exact record by full native identity; if absent return Success/Expired without inspecting the current storage occupant. For a present record, Find checks cached ClassInfo compatibility before returning its state, so even Pending/Ending live type mismatch is InvalidArgument. Only a compatible Ready record can issue a borrow. No global resolver, new type identity, target pin or lifecycle dispatch is added.

## Lookup and input borrowing

PlayObjectRef is value data; it does not perform a global IsAlive lookup or own its target. Use a live PlayWorld to inspect it.

`PlayObjectBorrow<T>` is move-only, no allocation/pin. Its Use(visitor) returns RuntimeResult. The visitor takes T& and returns RuntimeResult; type/scope/epoch/state are checked immediately before invocation. A visitor inherits the enclosing framework-hook epoch and permission ceiling; it does not advance/restore that epoch or invalidate the outer hook's other views. Nested Use is permitted under the same checks. No implicit T* conversion or unconditional operator-> is supplied. A lent T& is valid only during that call; storing it is unsupported native misuse. Retaining the checked borrow beyond its enclosing hook and later calling Use returns expiry safely while the application root lives.

PlayInputView::ReadSnapshot(Application::InputSnapshot& out) const returns RuntimeResult. It validates the callback/operation epoch before copying the one committed snapshot. Copies can be kept as game data and cannot change the sample seen by other readers. Inactive view use leaves out unchanged. The interface performs no platform polling.

## High-level game entry and ordinary managers

PlayGame is a session-lifetime public base, owned by the private adapter, not a World object. Its default hooks are:

| Hook/member | Return | Use |
|---|---|---|
| OnConfigure(PlayTypeRegistry& types) | RuntimeResult | Register supported classes; no World/actor creation |
| StartupLevel() const | PlayLevelDesc | Native authored level name, not a new scene-file format |
| OnLevelSetup(PlayWorld world) | RuntimeResult | Initial population and manager World access before preparation |
| OnFrame(float deltaSeconds) | RuntimeResult | Ordinary manager phase before object updates; called also for zero/paused time so commands can be handled |
| OnLevelClosing(PlayEndReason reason) | RuntimeResult | Manager cleanup after population marked Ending, before object Stop pass |
| OnShutdown() | RuntimeResult | Session cleanup after World closure |
| GetWorld() const noexcept | PlayWorld | Active/candidate World access in permitted scope, invalid between levels |
| RequestLevel(PlayLevelDesc level) | RuntimeResult | Queue a level request; candidate-origin requests are buffered until a later confirmed-committed boundary and discarded on rollback; cleanup rejects requests |
| RecordDiagnostic(stage, message) | RuntimeResult | Bounded copied game diagnostic; no direct filesystem/host use |

`PlayTypeRegistry::Register<T>`() returns RuntimeResult and uses static ClassInfo. The issued registry access expires when OnConfigure returns. OnConfigure failure is cleaned privately before native OnInit returns failure, because the current Runtime does not call OnShutdown for unsuccessful OnInit.

Managers are ordinary project classes. They receive PlayWorld during OnLevelSetup or a permitted public invocation and can use it during OnFrame without any PlayObject callback active. Copying a World value does not mint operation authority. Gameplay members fail during Idle/render/unsupported threads and under cleanup restrictions.

Host/PlayApplication.h exposes CreatePlayApplication(PlayGameFactory factory, const PlayLimits& limits, `Core::Owned<EngineRuntime::IGameInstanceSource>`& out) -> RuntimeResult. Failure leaves out unchanged; success transfers the application source. The project ApplicationFactory has the checked shape RuntimeResult(`Core::Owned<IGameInstanceSource>`& out), so bootstrap can report invalid limits/allocation/source errors before publishing a root. PlayGameFactory creates a fresh `Core::Owned<PlayGame>` for each session. The source owns the arena across Runtime resets and must outlive all sessions/supported view uses. No singleton or additional World container is created.

PlayGame.OnShutdown uses the new native checked-shutdown seat, not the old void-only result path. A fully cleaned shutdown still reports an author error; an incomplete shutdown retains ownership. RequestLevel never lets failed startup callbacks leave a native pending transition behind. Live-session requests made by a worldless manager may recover a World; candidate-origin requests are forwarded only after commitment is confirmed by a later current-World callback. Flush requests at a dispatcher-safe boundary, with last-request-wins semantics; cleanup/rollback discards candidate requests.

## Permission table

| Operation | Configure | LevelSetup/Prepare/Start | GameFrame/Update/visitor | Stop/GameClosing | Release/SessionShutdown/NativeRelease/Idle |
|---|---|---|---|---|---|
| Type registration | Allowed through issued registry | No | No | No | No |
| Create/normal mutation | No World | Allowed | Allowed | Rejected | Rejected |
| World Inspect/Find | No World | Status; Ready-only borrow | Allowed | Inspect status only; no peer Ready borrow | Rejected |
| RequestDestroy(ref) | Rejected | Allowed | Allowed | Queue removal of existing peers; no creation | Rejected |
| Self RequestDestroy | Unbound/rejected | Allowed | Allowed | AlreadyEnding | Only AlreadyEnding, no World operation |
| Input copy | Rejected | Current/default committed snapshot within issued invocation | Allowed | Rejected | Rejected |
| Own transform/metadata read | Local defaults only | Allowed | Allowed | Final-state copy | Own cached final metadata only |
| GetWorld | Invalid | Normal checked view | Normal checked view | Epoch-bound cleanup view | Invalid |

World-derived effective permissions are never broader than current stage. NativeConstruction/NativeBinding reject public gameplay operations; constructors are local-default work even if a saved World view was passed as a native argument. A cached normal World view cannot create from OnStop or issue any World command from OnRelease. SessionShutdown permits local session cleanup and bounded diagnostics, but no World access; its attempted flag is latched before dispatch. Scalar copied state can be retained; it conveys no authority.

## Error and result rules

- Unissued value/invalid arguments: InvalidArgument.
- Wrong owner thread: ThreadViolation, before reading mutable slot/provider fields.
- Expired World/session/epoch: Cancelled.
- Unsupported stage/closing operation: InvalidTransition.
- Unknown type name: NotFound. A same-World expired target is NotFound for commands that require a live target (RequestDestroy/SetViewpoint); Inspect/Find instead return Success/Expired as defined in the matrix. Invalid/malformed/foreign references and incompatible live types return InvalidArgument.
- Limits/reservations exhausted: CapacityExceeded, before factory side effects or partial setter mutation.
- Invalid placement/view/content: InvalidArgument or DataInvalid with unchanged output/state.
- Author callback exception/failure: bounded GameFailure context. Runtime object failures end that object; PlayGame frame failure is session-critical after mandatory cleanup.
- Visual query without display: successful Unavailable state; unobserved content is NotRequested, never fake Ready.

Use existing RuntimeResult. Request disposition/ref/state fields are meaningful only on successful result. Persistent failure summaries are fixed-size; arbitrary callback-returned strings are truncated before retention.

## Not an implementation promise

This contract fixes public names/parameters and behavior for the planned feature. The source tree does not yet define these classes. It intentionally does not promise safety for a naked C++ pointer after its documented borrow or for an arena-bearing value invoked after application-root destruction.
