# Feature Specification: PlayObject Gameplay Lifecycle

**Feature Branch**: `codex/010-architecture-remediation-p1` (existing checkout; no branch hook is configured)

**Feature Directory**: `specs/011-playobject-lifecycle`

**Created**: 2026-11-01

**Last Updated**: 2026-11-02

**Status**: Planned and tasked — ADR-0024 Accepted on 2026-11-02; implementation pending

**Input**: User description: "hãy là engine engeneer achitect, vận dụng kiến thức engine; tôi cần dựng giống Actor cho game egine, cung cấp các lifecycle, không để user phải dùng sâu bên trong, nhưng hãy đặt tên khác đừng giống y chang unreal"

**Review Focus**: Reuse the existing object base, expose a PlayWorld gameplay interface shared by object and non-object callers, retain a simple elapsed-time update callback, keep internal permissions private, and make cleanup predictable.

**Scope Confirmation**: On 2026-11-02, the requester confirmed "ok, chốt như vậy": retain a thin PlayWorld facade in Framework over the existing engine World. That scope confirmation alone did not accept the concrete architecture; the subsequent explicit ADR approval is recorded below.

**Architecture Acceptance**: The repository owner / task requester explicitly approved [ADR-0024](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record) on 2026-11-02 with `ok, duyệt ADR-0024`, for all affected owner scopes and the reviewed I1/U1/C1 corrections. Implementation and native/device validation remain pending.

The feature introduces **PlayObject**, JetEngine's gameplay concept for an independently authored object that can be placed in a level, react to input and time, and receive an automatically managed lifetime. Game developers author player, prop, target and other behavior through the gameplay surface instead of reproducing engine sequencing and resource bookkeeping.

The requested inheritance direction is **JetEngine::ObjectRuntime::Object → PlayObject → game-authored types**. PlayObject belongs to the gameplay layer. It reuses the existing object identity and class identity; backing simulation entities remain separate, internally managed simulation records. This does not make the entity storage inherit from the gameplay base.

The public lifecycle surface is **OnPrepare() → OnStart() → OnUpdate(float deltaSeconds) → OnStop(reason) → OnRelease()**. PlayObject supplies **RequestDestroy()** for self-removal, **GetWorld()** for access to its **PlayWorld**, and **SetUpdateEnabled(bool enabled)** / **SetVisible(bool visible)** for independent controls. The common referenced-object removal operation is **world.RequestDestroy(otherRef)**, usable by PlayObject behavior and managers/systems that do not derive from PlayObject. Inside a PlayObject the corresponding call is **GetWorld().RequestDestroy(otherRef)**.

PlayWorld is the gameplay-layer interface to the one existing engine World, with level-scoped creation, checked lookup and removal requests. It does not create, own or replace a second simulation World. Object behavior obtains it through GetWorld(); ordinary managers receive issued PlayWorld access through gameplay initialization or a public gameplay invocation. Game authors do not construct an authority token or receive/forward a PlayContext argument in OnUpdate. The framework retains execution permissions and lifetime validation internally.

Gameplay lifetime, update enablement and visual visibility are separate. This revision does not introduce a general active/inactive state or enable/disable lifecycle callbacks. Concrete return/reference types, input access, lookup outcomes, ownership integration and scheduling are defined in the plan/contracts and Accepted ADR-0024; source implementation remains pending.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Author an object and receive its lifecycle automatically (Priority: P1)

As a game developer, I define a type derived from PlayObject, supply its initial state, and request instances through the gameplay entry point. The framework performs preparation, starts gameplay once, invokes updates when enabled, and ends and releases the instance. I do not maintain a per-object dispatch loop.

**Why this priority**: A managed gameplay lifetime is the requested feature's core value. A class name without automatic dispatch and ownership would leave the current authoring burden unchanged.

**Independent Test**: Author an object that records its lifecycle and changes its own position. Create it through the gameplay entry point, run several steps, then remove it. Verify the sequence without direct simulation-storage or release-management calls.

**Acceptance Scenarios**:

1. **Given** a successfully admitted object with initial placement and parameters, **When** preparation runs, **Then** its object identity and initial values are available in OnPrepare, preparation is attempted once, and no OnUpdate occurs before successful OnStart.
2. **Given** a prepared object in a playable level, **When** gameplay starts for that instance, **Then** OnStart is attempted once even if updates are disabled or the object is visually hidden.
3. **Given** a started object whose updates are enabled, **When** an unpaused gameplay step advances time, **Then** the framework delivers one OnUpdate with that step's scaled deltaSeconds and makes the committed input available through the object's read-only gameplay surface.
4. **Given** an object whose updates are disabled, **When** gameplay advances, **Then** it receives zero OnUpdate calls and still receives its required preparation, start, stop and release notifications.
5. **Given** two instances of the same game-authored type, **When** one changes its private state, **Then** the other retains its independent state and identity.
6. **Given** a project using the gameplay entry point, **When** its level opens, **Then** initial object creation and lifecycle delivery require no game-authored engine phase loop or manual object dispatch.
7. **Given** several eligible objects admitted in a known order, **When** a step is repeated from the same starting state, **Then** updates follow that admission order and produce the same event sequence.
8. **Given** a game-authored PlayObject type, **When** its update callback and ordinary gameplay operations are authored, **Then** OnUpdate accepts only float deltaSeconds, input is read through the object surface, and no PlayContext parameter or game-owned context plumbing is required.

---

### User Story 2 - Spawn, control updates and remove objects during play safely (Priority: P1)

As a game developer, I create objects from gameplay, switch their updates on or off, and request removal from a lifecycle callback. Disabling an update does not pretend that the object's gameplay lifetime has ended or restarted.

**Why this priority**: Runtime object operations are normal gameplay. Their safety, timing and distinction from lifetime must not become hidden obligations on every game.

**Independent Test**: Have one object request another during OnUpdate, toggle the new object's update enablement, then request removal of itself and a peer. Check callback counts, order and reference status.

**Acceptance Scenarios**:

1. **Given** A is updating, **When** it requests B, **Then** admission or rejection is reported immediately, accepted B is pending, and B's lifecycle starts at the next gameplay boundary before the following step's updates; no B callback is nested inside A's.
2. **Given** started A precedes started B in update order, **When** A requests B's removal before B's turn, **Then** B receives no later OnUpdate in that step, and its OnStop and OnRelease occur only after the current callback has returned.
3. **Given** an object requests its own removal, **When** its current callback returns, **Then** it receives no further OnUpdate, receives OnStop once if OnStart succeeded, and receives OnRelease once if OnPrepare was entered. This includes an OnUpdate that requests removal and then returns failure or throws: the first ending reason remains explicit removal, the update failure is reported separately, and cleanup counts do not change.
4. **Given** repeated removal requests or a reference to a released object, **When** more operations are attempted, **Then** cleanup is not duplicated, invalid operations report their status, and no unrelated object is affected.
5. **Given** a started object with updates enabled, **When** its SetUpdateEnabled member disables updates for several steps and then enables them, **Then** OnStart is not repeated, OnStop is not called, instance state is preserved, and only eligible steps receive OnUpdate.
6. **Given** opposing update-enable requests before a boundary, **When** they take effect, **Then** the last accepted desired setting is used without lifecycle notifications; accepted removal overrides pending update-setting changes.
7. **Given** accepted runtime creation, **When** the level closes before OnPrepare begins, **Then** the pending reference expires without invented OnPrepare, OnStart, OnStop or OnRelease calls.
8. **Given** a permitted gameplay operation, **When** PlayObject behavior calls RequestDestroy() or GetWorld().RequestDestroy(otherRef), **Then** self or the referenced peer is targeted respectively, and the framework performs validation and safe removal without a public context or raw simulation lookup.
9. **Given** an expired or foreign-level/session reference, **When** world.RequestDestroy(otherRef) is called through live PlayWorld access, **Then** rejection is explicit, no new target is substituted, and neither the caller nor an unrelated instance is removed.

---

### User Story 3 - Build visible and input-driven gameplay through the same surface (Priority: P1)

As a game developer, I move a player proxy from input, move a target from elapsed time, assign existing visual content, and select a viewpoint using gameplay concepts. I do not create backing entities or manage asset demand tickets or graphics resources.

**Why this priority**: These are the concrete authoring tasks discussed before this feature. They prove PlayObject hides current low-level work and serves more than a lifecycle-only demonstration.

**Independent Test**: Run an input-controlled mover and a time-controlled target with distinct existing visual content and a gameplay-selected viewpoint. Observe both behaviors and remove them through the same public surface.

**Acceptance Scenarios**:

1. **Given** a started movable object, **When** its behavior changes placement, **Then** the next scene produced for display reflects the change without game-authored transform settlement or render extraction.
2. **Given** movement input and positive gameplay time, **When** the mover updates, **Then** displacement follows authored speed and elapsed time; partitioning the same duration into more equal steps does not change intended travel distance.
3. **Given** two objects read input through their object-level accessors in one step, **When** their updates execute, **Then** they observe the same committed sample and neither can change the sample observed by the other.
4. **Given** valid visual references whose content is still loading, **When** preparation and play proceed, **Then** gameplay remains responsive, visual loading is observable, and content completion does not repeat OnPrepare or OnStart.
5. **Given** an object with no visuals and no selected viewpoint, **When** it runs without display output, **Then** its lifetime and behavior remain usable.
6. **Given** a selected viewpoint is removed, **When** the next scene is produced, **Then** the documented empty-view outcome occurs until another live viewpoint is selected, with no stale-object access.
7. **Given** accepted placement, **When** invalid placement is requested, **Then** rejection is reported and the previous placement remains unchanged.
8. **Given** selected content fails to load or validate, **When** the outcome reaches gameplay, **Then** failure is observable, the content is not reported as ready or rendered, and the object's lifetime is not automatically restarted or ended.
9. **Given** a visible started object with updates enabled, **When** its SetVisible member hides and later shows it, **Then** its updates continue normally and no OnStart, OnStop or OnRelease is caused by either visibility change.

---

### User Story 4 - Preserve correct lifetime across level and display changes (Priority: P1)

As a game developer, I expect level replacement, shutdown, pause and display recreation to have distinct effects. Ending a level must automatically clean up its objects without treating a window resize as object destruction.

**Why this priority**: Managed lifetime only removes complexity when normal level and host events remain predictable.

**Independent Test**: Observe object state and callbacks while pausing, toggling update and visibility settings, recreating the display surface, replacing the level and ending the session. Repeat lifetime scenarios without display output.

**Acceptance Scenarios**:

1. **Given** started, prepared-but-not-started and already-ending objects, **When** their level closes, **Then** successfully started objects receive one OnStop, every object whose OnPrepare was entered receives one OnRelease, and old references cannot operate on replacement objects.
2. **Given** a live level with a display surface, **When** only the surface is lost or recreated, **Then** object identity, state, update settings, visibility and one-time callback counts remain unchanged, issued PlayWorld access remains valid for the same level, and updates follow the host's decision to advance time.
3. **Given** a started object and paused or zero-gameplay-time steps, **When** the steps are processed, **Then** zero OnUpdate calls occur, no OnStop or repeated OnStart is invented, and pending removal or shutdown can still finish.
4. **Given** a full session reset, **When** an equivalent level opens in the next session, **Then** its objects are fresh instances and old references remain expired.
5. **Given** an object is receiving OnStop or OnRelease, **When** it attempts creation or tries to resume gameplay, **Then** the request is rejected and cleanup remains bounded.
6. **Given** a known admission order, **When** the whole level closes, **Then** all required OnStop calls run in reverse admission order before any OnRelease call, followed by all required OnRelease calls in reverse admission order.
7. **Given** the current level is loaded again as a replacement, **When** closing and opening complete, **Then** the old population ends and a new population receives fresh OnPrepare and OnStart calls.
8. **Given** final cleanup is running, **When** OnRelease executes, **Then** it can clean its own full or partial preparation, GetWorld is unavailable, and World commands through any retained access are rejected rather than providing a cleanup bypass.

---

### User Story 5 - Diagnose failures without writing engine recovery code (Priority: P1)

As a game developer, I receive a useful outcome when admission, preparation, start or update fails. Cleanup still follows the object's completed stages and does not silently corrupt unrelated objects.

**Why this priority**: Failure handling is part of the lifetime contract and cannot be safely deferred until games depend on it.

**Independent Test**: Inject failures at admission and each callback, exhaust declared limits, and attempt use of expired callback-bound data or operations outside their permitted execution scope. Check outcomes, cleanup and unaffected peers.

**Acceptance Scenarios**:

1. **Given** admission fails before preparation, **When** creation returns, **Then** no live object or lifecycle callback is published and existing objects remain unchanged.
2. **Given** OnPrepare begins and then fails, **When** failure is handled, **Then** OnStart, OnUpdate and OnStop are not called and OnRelease is attempted once for partial cleanup.
3. **Given** OnPrepare succeeds but OnStart fails, **When** failure is handled, **Then** no OnUpdate or OnStop occurs and OnRelease is attempted once to clean both preparation and partial start.
4. **Given** an initial population member fails preparation or start, **When** opening is rejected, **Then** successfully started peers not already ending stop with the startup-failure reason before the rollback release pass; already-ending peers retain their first reason and completed hook flags. Every entered preparation has exactly one release attempt overall, and no partial population remains playable.
5. **Given** a playing level, **When** a new admission fails or one object's OnUpdate fails, **Then** only the affected runtime instance is ended, its outcome is reported, and unrelated eligible objects still receive their normal updates. An accepted self-removal followed by an update failure retains the removal reason while reporting the failure; without an earlier ending cause, update failure supplies the ending reason.
6. **Given** OnStop or OnRelease reports failure, **When** cleanup continues, **Then** other objects still receive required callbacks, the failure is reported, and no completed callback is delivered a second time.
7. **Given** an object, pending-operation or issued-World-access metadata budget is reached, **When** another request is made, **Then** rejection is explicit and creates no partial object, unsafe access or unbounded growth.
8. **Given** retained callback-bound input access or an object operation outside its permitted callback/thread, **When** that access is used after expiry or the operation is requested, **Then** it is rejected before mutation or callback delivery; no public PlayContext is needed to enforce the restriction.
9. **Given** self-removal is requested during OnPrepare or OnStart, **When** that callback returns, **Then** no OnUpdate follows, OnRelease occurs once, and OnStop occurs only if OnStart completed successfully.
10. **Given** cleanup still has protected engine resources awaiting completion, **When** those resources become releasable, **Then** their eventual release does not repeat OnStop or OnRelease, and incomplete cleanup is never reported as a fully successful close.
11. **Given** positive engine gameplay time whose conversion produces zero or a non-finite callback delta, **When** the update step is admitted, **Then** the conversion failure is reported before any OnUpdate is delivered, no object's behavior is partially advanced, and no invalid delta is silently clamped or delivered.

---

### User Story 6 - Control objects through PlayWorld from manager code (Priority: P1)

As a game developer, I use a level-scoped PlayWorld to create, look up and remove gameplay objects from an ordinary manager or system. That manager does not inherit PlayObject, and I do not add a dummy gameplay object just to issue a request.

**Why this priority**: A gameplay layer must support game orchestration as well as per-object behavior. Requiring every caller to be an object would recreate the low-level integration burden this feature is intended to remove.

**Independent Test**: Initialize an ordinary manager with issued PlayWorld access. During a permitted gameplay operation with no PlayObject callback executing, create an instance, look up a ready instance and request removal. Close the level and verify retained access and old object references cannot affect its replacement.

**Acceptance Scenarios**:

1. **Given** a manager that does not derive from PlayObject and has been supplied live PlayWorld access, **When** it requests creation, checked lookup or world.RequestDestroy(ref) during a permitted owner-thread gameplay operation, **Then** the operation is supported without a PlayObject caller or callback being active.
2. **Given** a PlayObject associated with a live level, **When** it obtains access through GetWorld, **Then** the access addresses the same gameplay level as the PlayWorld issued to that level's manager, without exposing raw simulation or registry access.
3. **Given** a manager retains issued access after its level closes, **When** it uses that expired access, **Then** the operation reports expiry/closure, retains no live population and never rebinds to a replacement level or session.
4. **Given** live PlayWorld access for one level and a reference issued by another level/session, **When** lookup or removal is requested, **Then** the operation returns an invalid-reference error with no usable state or borrow, without cross-level lookup, implicit routing through a global World or mutation of another instance.
5. **Given** valid issued PlayWorld access, **When** a manager calls from an unsupported thread/phase or from within final release, **Then** the operation is rejected; calling from a permitted gameplay phase outside PlayObject callbacks remains supported.
6. **Given** permitted live PlayWorld access and a well-formed same-level reference, **When** a manager performs inspection or checked lookup, **Then** inspection successfully reports Pending, Ready, Ending or Expired without a borrow. Typed lookup of a compatible live type successfully reports Pending/Ending without a borrow or Ready with only a temporary non-owning borrow; a well-formed stale target reports Expired successfully without a borrow. A live target of an incompatible requested type is rejected with no usable state or borrow; foreign references and expired World access are errors rather than successful Expired-target outcomes.
7. **Given** a manager has obtained a valid temporary borrow through ready-object lookup, **When** it calls that object's public RequestDestroy member, **Then** the receiver is targeted under the same World/phase checks without requiring the manager to inherit PlayObject or be inside that receiver's callback.

---

### User Story 7 - Use the feature in real projects without learning engine internals (Priority: P2)

As a game developer, I follow a short guide to define, create, move and remove my own PlayObject types. Independent game projects use the same gameplay concepts while keeping their own game rules.

**Why this priority**: Documentation and real adoption distinguish a reusable gameplay layer from an internal wrapper usable only by its author.

**Independent Test**: Follow the guide from an existing buildable game project and add a new type without changing the shared runtime. Run two distinct behaviors in each of two project consumers.

**Acceptance Scenarios**:

1. **Given** the guide and an existing project, **When** a developer adds a type, **Then** the required work is limited to its PlayObject specialization, initial configuration and declaration to the gameplay entry point.
2. **Given** two independent project consumers, **When** both run input-controlled and time-controlled behaviors, **Then** neither requires project-specific branches in shared lifecycle behavior.
3. **Given** a project that continues using existing lower-level engine contracts, **When** PlayObject is introduced, **Then** that project remains supported without a forced migration.

### Edge Cases

- Creation is accepted but the level closes before preparation begins.
- A callback requests its own removal or removes a peer before that peer's update turn.
- An object requests self-removal in OnPrepare; it must not proceed into OnStart.
- An object requests self-removal in OnStart; successful return still requires one OnStop, while failed return does not.
- Creation from OnPrepare, OnStart or OnUpdate requests further creation; callback delivery must not recurse or drain without bound.
- Creation or gameplay mutations are attempted from OnStop or OnRelease.
- Update enablement is toggled repeatedly or combined with removal before the next boundary.
- An object starts invisible, starts with updates disabled, or never receives an update before its level closes.
- Preparation or start fails after acquiring partial resources or after peers have started.
- OnStop or OnRelease fails, requests peer removal, or encounters work still awaiting safe completion.
- The session pauses, gameplay time becomes zero, input focus is lost, or final shutdown occurs without another host update.
- A surface is recreated, the same level is reloaded, or the entire session resets.
- Visual content is pending, failed or absent, or the selected viewpoint expires.
- A reference outlives its level or session, or storage is reused for a new object.
- Callback-bound input access is retained beyond its valid scope, a member operation is called from an unsupported phase/thread, or placement contains invalid values.
- A manager retains PlayWorld access across level close or session reset, or supplies a foreign object reference to a live PlayWorld.
- Non-PlayObject code issues a World command in a permitted gameplay phase while no object callback is executing.
- OnStop obtains cleanup-only PlayWorld access; OnRelease attempts GetWorld or reuses previously issued access to bypass final-cleanup restrictions.
- Positive engine gameplay time underflows to zero or overflows when converted to the public float callback delta.
- An unknown type is requested or an object/pending-operation limit is exhausted.
- Accepted self-removal is followed by a returned/throwing update failure; the first ending cause and failure diagnostics remain independent.
- Same-World non-ready lookup is distinguished from foreign/invalid references, incompatible live types and an expired World view; reused storage must not change the target.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The public gameplay base MUST be named **PlayObject** and derive from the existing **JetEngine::ObjectRuntime::Object**. Game-authored types MUST specialize PlayObject and retain independent instance state. Existing object identity and class identity MUST be reused; entity storage MUST remain separate. New public gameplay base names MUST NOT reproduce Unreal's Actor/Pawn/Character hierarchy.
- **FR-002**: A PlayObject MUST belong to exactly one gameplay level. The framework MUST own and sequence its gameplay lifetime while respecting the existing object store's ownership authority. A retained gameplay reference MUST NOT keep an object or its level alive.
- **FR-003**: A public gameplay entry point MUST let a project declare initial objects, supply configuration before OnPrepare and request later objects. It MUST issue level-scoped PlayWorld access to ordinary managers/systems during initialization or public gameplay invocation, without requiring them to inherit PlayObject. Ordinary gameplay authoring MUST NOT require implementing low-level engine session callbacks.
- **FR-004**: The ordinary path MUST NOT require creating backing entities, operating registries, flushing releases, driving engine phases, settling transforms, extracting render data or managing graphics resources. Per-object lifecycle dispatch MUST be automatic. Public lifecycle callbacks MUST NOT require a PlayContext parameter; authors MUST NOT construct or forward an internal execution-permission object to use ordinary gameplay members.
- **FR-005**: Every instance whose OnPrepare is entered MUST receive exactly one OnRelease attempt, including preparation or partial-start failure. Construction/factory failure, admission rejection or cancellation before OnPrepare MUST publish no live ready object and MUST invent no lifecycle callbacks; unsuccessful admission MUST unwind unpublished reservations. OnPrepare MUST begin only after existing object identity, initial placement and parameters are established.
- **FR-006**: OnPrepare and OnStart MUST each be attempted at most once per instance. OnStart MUST run after successful OnPrepare when the level is playable, before any OnUpdate. OnStop MUST be attempted exactly once if and only if OnStart completed successfully, including a successful OnStart that requested self-removal. It MUST receive an ending reason distinguishing explicit removal, level replacement, session shutdown/reset, startup rollback and update failure. OnRelease MUST follow any required OnStop.
- **FR-007**: Creation requested from OnPrepare, OnStart or OnUpdate MUST return a pending or rejected outcome immediately and deliver accepted new-object callbacks only at the next gameplay boundary before the following update traversal. Callbacks MUST NOT nest as an immediate side effect of public object operations. Cancellation before preparation MUST expire the pending reference without callback delivery.
- **FR-008**: Gameplay callbacks MUST run serially in the supported gameplay execution context. Eligible updates MUST follow successful-admission order. Whole-level close, including startup population rollback, MUST mark the outgoing population as ending, run all required OnStop calls in reverse admission order, then run all required OnRelease calls in reverse admission order, before releasing the backing World.
- **FR-009**: Updates MUST be explicitly selectable per type or instance and disabled by default. A successfully started, non-ending object with updates enabled MUST receive one OnUpdate for each accepted gameplay step with advancing scaled gameplay time. An instance may complete its entire lifetime without receiving an update.
- **FR-010**: PlayObject MUST provide SetUpdateEnabled(bool enabled) and SetVisible(bool visible) as member operations controlling independent settings. Changing either MUST NOT repeat OnPrepare/OnStart or trigger OnStop/OnRelease. Invisible objects may update; visible objects may have updates disabled. This feature MUST NOT introduce a general active/inactive object state or OnEnabled/OnDisabled notifications.
- **FR-011**: Update-setting changes requested during a callback MUST take effect at the next gameplay boundary; opposing requests before that boundary MUST use the last accepted desired setting. Visibility changes MUST appear in the next newly produced scene. Repeated requests for an existing setting MUST be idempotent. Accepted removal MUST override pending setting changes.
- **FR-012**: The update callback MUST use the public parameter list OnUpdate(float deltaSeconds), where deltaSeconds is scaled gameplay time elapsed for the accepted step. It MUST receive no additional PlayContext argument. Conversion to the public delta MUST be checked: positive source time that converts to zero or a non-finite value MUST report a numeric failure before any OnUpdate for that step, without partial behavior updates or silent clamping. Read-only committed input MUST be available through PlayObject members without platform polling or author-maintained timing; all readers MUST see the same sample. Existing focus-loss, cancellation and input-discontinuity guarantees MUST remain intact.
- **FR-013**: Pause or zero scaled gameplay time MUST suppress OnUpdate without ending or restarting gameplay lifetime. Admission, required one-time start, removal and close cleanup MUST still be processable, including shutdown without another host update.
- **FR-014**: Authors MUST be able to read and change position, orientation and scale through gameplay concepts. Accepted changes MUST reach the next newly produced scene without manual synchronization. Invalid placement MUST be rejected without changing previously accepted placement.
- **FR-015**: Authors MUST be able to select existing mesh/material content through portable content references and observe loading, ready and failed visual outcomes. Ready MUST mean eligible for display under existing completion guarantees. The framework MUST own demand/release bookkeeping. Visual status MUST remain separate from gameplay lifetime; pending or failed visuals MUST NOT automatically restart or end the object, though authored behavior may request removal.
- **FR-016**: Authors MUST be able to select and move a viewpoint through gameplay concepts without resolving a backing entity. An expired selection MUST produce the existing empty-view outcome until replaced and MUST never resolve to another object.
- **FR-017**: Non-owning gameplay references MUST distinguish pending, ready, ending and expired instances. An instance remains pending until OnStart succeeds; preparation/start callbacks may access their own configured state through inherited gameplay members under the framework's internal access scope. Foreign-level/session references MUST be rejected; commands requiring a live instance MUST reject released targets, even when storage is reused. Through permitted live access for the original World, inspection/lookup may successfully report a stale target as Expired without granting a borrow, as required by FR-036; no operation may substitute a new storage occupant.
- **FR-018**: PlayObject MUST provide RequestDestroy() for self-removal, forwarding to its associated gameplay World. PlayWorld MUST provide RequestDestroy(otherRef) as the common referenced-object removal operation for object and non-object callers; PlayObject behavior accesses that operation through GetWorld(). Both paths MUST return an observable accepted, already-ending or rejected outcome without a public context argument or raw simulation lookup. Validation MUST check issuing World access, target identity and permitted operation, not require that the caller derive from PlayObject. Accepted removal MUST immediately mark the target as ending, suppress later OnUpdate and reject new gameplay mutations to it; a currently executing callback may finish before OnStop/OnRelease. Duplicate requests MUST not duplicate cleanup. The first accepted ending reason MUST remain stable; later failures MUST be reported separately. In particular, accepted self-removal followed by an OnUpdate failure or exception MUST keep the explicit-removal reason while reporting the update failure, attempt the required OnStop/OnRelease only once, and preserve unrelated eligible updates. Authors MUST NOT directly delete managed instances.
- **FR-019**: After removal is applied, subsequent newly produced scenes MUST omit the object's visual contribution. Already submitted work may finish under existing resource-lifetime guarantees. OnRelease MUST NOT imply immediate memory/GPU-resource reclamation; the framework and engine MUST complete that work without requiring authors to drive it.
- **FR-020**: Self-removal during OnPrepare MUST prevent OnStart and OnUpdate and still require one OnRelease after OnPrepare returns. Self-removal during OnStart MUST prevent OnUpdate; successful completion requires OnStop followed by OnRelease, whereas failure requires OnRelease without OnStop.
- **FR-021**: Level replacement, including reloading the same level, and session shutdown/reset MUST end the outgoing population automatically, expire pending requests and references, and clean framework-owned object/visual demands under existing lifetime guarantees. Replacement objects MUST be fresh instances. Session-owned game data may survive level changes; PlayObject instances MUST NOT migrate between levels in this feature.
- **FR-022**: OnStop MUST run while the backing World exists and expose the object's final state, ending reason and cleanup-only PlayWorld access. That access may request queued removal of peers but MUST reject creation, renewed updates and new placement/visibility/viewpoint mutations. OnRelease MUST support cleanup of full/partial instance preparation without a usable gameplay World or peer resolution: GetWorld is unavailable and commands through previously issued World access MUST be rejected in that callback. Release/cancellation of already-owned work remains permitted; duplicate self-removal may only report already-ending. Cleanup MUST NOT re-enter lifecycle dispatch.
- **FR-023**: Surface-only loss/recreation MUST NOT recreate objects or repeat OnPrepare/OnStart, call OnStop/OnRelease, change update/visibility settings, or expire/rebind issued PlayWorld access. A full session replacement MUST create new objects and keep old object references and World access expired. Headless execution MUST preserve logical lifetime without visual residency.
- **FR-024**: Preparation/start failure during initial population MUST reject that population and unwind its full/partial lifetimes. The same failures for a runtime admission MUST reject only that instance. OnUpdate failure MUST end only the failing runtime object, report its failure and preserve unrelated eligible updates. Failed OnStart MUST never produce OnStop.
- **FR-025**: OnStop/OnRelease failure MUST be reported, MUST NOT prevent cleanup of peers and MUST NOT repeat either callback. Failed startup or closing MUST not be reported as fully successful. Incomplete underlying cleanup MUST retain protected ownership under existing guarantees; later engine completion MUST not trigger another author cleanup notification.
- **FR-026**: Operation and lifecycle failures MUST identify the affected object/type when one exists, the operation/event, owning level/session and reason. Existing bounded diagnostic policies MUST remain intact; successful gameplay MUST NOT require unbounded history.
- **FR-027**: Object admission and pending operations MUST have declared finite limits with explicit capacity outcomes. Rejection MUST leave existing objects and placement unchanged. Re-entrant creation, cascading removal and shutdown MUST NOT turn a single gameplay boundary into an unbounded drain.
- **FR-028**: The framework MUST keep execution-permission and lifetime-validation context internal. PlayObject members, issued PlayWorld access and borrowed input MUST validate level/session, permitted gameplay or cleanup phase, owner thread and access lifetime without accepting caller-created authority. Valid non-object callers MUST NOT be rejected solely because no PlayObject callback is active. Supplying issued PlayWorld access to a manager is supported public World access, not construction of internal callback authority. Expired or unsupported access MUST be rejected before mutation or dispatch. Immutable input copies grant no future operation authority. No path may add a global current-World service, relax cleanup restrictions or affect another level/session.
- **FR-029**: An input-controlled mover and a time-controlled target MUST exercise this public surface, existing visuals and managed lifetime. Both behaviors MUST run in two independent project consumers before reusable authoring support is accepted.
- **FR-030**: Documentation MUST cover inheritance, configuration, the five callback parameter lists, object-level input, self RequestDestroy(), GetWorld(), world.RequestDestroy(ref), checked World lookup and issuance/expiry of PlayWorld access to non-object managers. It MUST also cover update/visibility controls, placement, visuals, viewpoints, level replacement, failure handling and cleanup. Examples MUST include a manager that does not inherit PlayObject, use OnUpdate(float deltaSeconds) without PlayContext plumbing, distinguish commands from callbacks, and state that movement does not supply collision, gravity or skeletal animation.
- **FR-031**: Existing low-level game consumers, engine lifecycle ordering, input commitment, asset scopes and render-resource retirement MUST remain supported. PlayObject MUST NOT force every project to migrate or expose a bypass for managed ownership. Its gameplay base MUST NOT add engine dependencies on gameplay, tracing GC or general property reflection.
- **FR-032**: Concrete object types and game rules MUST remain project-owned. Common lifetime behavior MUST be reusable without project-specific branches. Adding a type in an already configured consumer MUST require no edits to shared runtime or lifecycle dispatch.
- **FR-033**: PlayWorld MUST be a gameplay-layer interface to exactly one existing engine World, providing gameplay creation, checked lookup and removal requests. It MUST NOT create or own a second simulation World, replace EngineRuntime's World ownership, move gameplay types into engine entity storage, or introduce an Engine-to-Framework dependency.
- **FR-034**: PlayObject MUST expose GetWorld() for issued PlayWorld access associated with its level. Valid preparation, start and update operations may obtain normal access; OnStop receives only cleanup access and OnRelease receives none. Access before valid association, including construction, MUST be rejected. The gameplay entry point MUST supply corresponding issued access to non-PlayObject managers without an object-inheritance requirement or a per-update PlayContext parameter. Exact access representation and return types are defined in the plan/contracts under Accepted ADR-0024.
- **FR-035**: Issued PlayWorld access MUST be non-owning and bound to its original level/session. Entering level close MUST stop ordinary gameplay admission/mutations while allowing only the required cleanup access; completion of close MUST expire all issued access. Copies or retention MUST NOT extend World lifetime or rebind to a replacement. Operations through expired access MUST report closure/expiry safely without dereferencing a released owner. Validation metadata MUST remain within declared finite budgets, with explicit capacity failure rather than unsafe access or unbounded retention. This requires checked gameplay access, not a raw simulation reference with an unspecified lifetime.
- **FR-036**: PlayWorld creation, lookup and removal MUST obey existing admission limits, pending-operation limits and permitted-phase rules. Through valid live World access in a permitted phase, untyped inspection of a well-formed same-World reference MUST successfully report Pending, Ready, Ending or Expired without a borrow. Typed lookup of a compatible live target MUST successfully return its state, granting a temporary non-owning borrow only for Ready; Pending and Ending MUST have no borrow. A well-formed same-World stale target MUST return successful Expired without a borrow or type-checking a new storage occupant. Invalid/foreign references and incompatible requested types for live targets MUST return errors with no usable state or borrow; expired World access MUST remain a scope error. The concrete result/code matrix and validation precedence are fixed in the gameplay API contract. Non-object callers may issue requests during supported owner-thread gameplay operations even when no PlayObject callback is active; this MUST NOT enable arbitrary-thread gameplay or bypass owner-controlled release.

#### Public Gameplay Member Operations

| Public operation | Author intent | Observable contract |
|---|---|---|
| PlayObject::RequestDestroy() | Request removal of the receiver PlayObject. | Forwards to its associated World and returns the outcome; accepted self-removal marks the receiver as ending without immediate deletion. A permitted caller with a valid temporary borrow may invoke this public member without itself being a PlayObject. |
| PlayObject::GetWorld() | Obtain the associated gameplay World interface. | Provides issued PlayWorld access for the same level/session, subject to operation/lifetime checks; restricted during OnStop and unavailable during OnRelease. |
| PlayWorld::RequestDestroy(otherRef) | Request removal of a referenced PlayObject from object, manager or system code. | The common peer-removal path: GetWorld().RequestDestroy(ref) inside object behavior, or world.RequestDestroy(ref) in non-object code. Rejects expired/foreign access and target references. |
| PlayObject::SetUpdateEnabled(bool enabled) | Allow or suppress subsequent OnUpdate calls. | Applies at the next gameplay boundary; does not start/end lifetime or change visibility. |
| PlayObject::SetVisible(bool visible) | Show or hide the object's visual contribution. | Applies to the next newly produced scene; does not change update eligibility or lifetime. |

PlayWorld also exposes scoped creation and checked reference lookup; their concrete names, result/state/borrow matrix and validation order are specified in the gameplay API contract. A manager receives issued PlayWorld access from gameplay initialization or public invocation and may keep it as a checked non-owning access value whose scope can expire. No global World lookup, public PlayContext argument or dummy PlayObject caller is required. A peer-taking RequestDestroy overload on PlayObject is not part of the required surface; PlayWorld is the common entry point.

Read-only committed input remains available through PlayObject members. All object and World operations preserve internal phase/thread/scope checks. Commands request behavior; the callbacks below are delivered by the framework. RequestDestroy does not directly invoke OnStop/OnRelease or grant permission to flush storage. PlayWorld is an interface to the existing World, not an independently owned simulation container.

#### Observable Lifecycle

| Callback | Meaning for the game author | Delivery and access rule |
|---|---|---|
| OnPrepare() | Establish instance state from supplied configuration and placement. | At most one attempt after identity and initial state exist; before OnStart. Constructors are not a gameplay-lifecycle stage. |
| OnStart() | Begin this instance's gameplay lifetime. | At most one attempt after successful preparation in a playable level, including when updates are disabled or visuals are hidden. |
| OnUpdate(float deltaSeconds) | Run authored behavior using elapsed scaled gameplay time; read input through object members. | Once per eligible step after successful start; suppressed by update disablement, zero gameplay time, pause or accepted removal. No PlayContext argument. |
| OnStop(reason) | End the successfully started gameplay lifetime; detach gameplay relationships and stop owned activity. | Exactly one attempt when a started instance ends, after any current callback returns and before its World is released. Cleanup access is restricted. |
| OnRelease() | Clean the instance's full or partial preparation and remaining owned data. | Exactly one attempt after OnPrepare was entered, after any required OnStop; must not depend on gameplay World or peer access. |

OnStop is the gameplay-ending notification. OnRelease is the last author cleanup notification; neither is a request to run garbage collection or a promise of immediate native-resource reclamation. The framework remains responsible for safe backing-object/entity and protected-resource release. The parameter-list shapes above are requested contract constraints. Return/error types, concrete reason/reference types and integration are defined by the plan/contracts under Accepted ADR-0024; the failure reporting required by this specification is preserved.

#### Removal and Replacement Cases

| Case | OnStop | OnRelease | Result |
|---|---|---|---|
| Explicit removal after successful OnStart | Once, with the explicit-removal reason. | Once, after OnStop. | No later update; references become expired after completion. |
| Level replacement or reloading the same level | Once for each successfully started outgoing instance. | Once for each outgoing instance whose preparation began. | Old references expire; replacement instances prepare and start fresh. |
| Session shutdown/reset | Once for each successfully started outgoing instance. | Once for each attempted preparation. | No dependency on another host update for final cleanup. |
| OnPrepare fails or self-removes | Never. | Once after the preparation attempt returns. | No OnStart or OnUpdate. |
| OnStart fails | Never. | Once. | No OnUpdate; partial-start cleanup belongs in OnRelease. |
| OnStart requests self-removal and succeeds | Once after OnStart returns. | Once after OnStop. | No OnUpdate. |
| Admission rejected/cancelled before preparation | Never. | Never. | No published ready instance; any pending reference expires. |
| Pause, update disablement, visibility change or surface recreation | Never solely for that event. | Never solely for that event. | Lifetime and instance state are preserved. |

During whole-level close or startup population rollback, all outgoing objects become ending first; the stop pass completes before the release pass begins. Both passes use reverse admission order. This lets successfully started gameplay end while the World exists, and makes final release independent of live gameplay relationships. No new level population becomes playable until successful closure of the old population.

#### Scope Boundaries

The feature includes the PlayObject gameplay base using the existing object base, the PlayWorld gameplay interface, a public gameplay entry point, the five callbacks, issued non-owning World access and object references, update/visibility controls, placement/input/time/visual/viewpoint access, safe runtime creation/lookup/removal, non-object manager usage, two behaviors and two project consumers.

It does not include a general active/inactive switch or activation callbacks, general components, object attachment/ownership hierarchies, player-possession/controller hierarchies, physics or character movement, skeletal animation, networking, save games, data tables or general data assets, editor/visual scripting, property reflection, code generation, tracing GC, project generation, background gameplay updates, a fixed-step simulation or a render thread. Existing lower-level transform hierarchies remain supported without adding a gameplay attachment model.

### Key Entities *(include if feature involves data)*

- **PlayObject type**: A game-authored specialization of the gameplay base with optional lifecycle behavior and initial parameters.
- **PlayObject instance**: One level-bound managed object with independent state, placement, update-enabled/visible settings, visual references and a one-time gameplay lifetime.
- **Gameplay level scope**: The lifetime boundary that admits objects, starts gameplay, ends the population and sequences cleanup.
- **PlayWorld**: The public gameplay-layer interface associated with the one existing engine World; serves object behavior and ordinary managers without acquiring simulation ownership.
- **Issued PlayWorld access**: Non-owning, checked access bound to one level/session and permitted operation scope. It can be supplied to a manager, expires with its scope and cannot be rebound by a retained copy.
- **Gameplay reference**: A non-owning reference tied to the existing object identity and intended level/session, with pending, ready, ending or expired status.
- **Creation request**: A type selection and initial configuration with an immediate pending or rejected outcome.
- **Internal gameplay access scope**: Framework-owned operation/callback phase, thread and level/session authority behind object members, PlayWorld operations and borrowed input. It is not a public PlayContext parameter and does not require a PlayObject caller; stop/release restrictions cannot be bypassed by a retained World view.
- **Visual selection**: Optional content references with loading/ready/failure status independent of gameplay lifetime.
- **Viewpoint selection**: A live gameplay object and view settings used to observe the current level.
- **Ending reason and outcome**: The stable cause of an instance ending, plus any separately reported preparation, start, update or cleanup failures.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: In each of two independent project consumers, a developer can author and run input-controlled and time-controlled types, create/remove instances and select a viewpoint using only documented gameplay concepts, with zero manual object-dispatch loops, direct engine-lifetime operations or author-constructed/forwarded execution-permission objects.
- **SC-002**: Every lifecycle scenario matches its exact event oracle on both supported platforms: at most one preparation and start attempt, one release after attempted preparation, one stop if and only if start succeeded, no update before successful start or after accepted removal, and no start/stop caused by update or visibility toggles.
- **SC-003**: A workload of 1,000 mixed visible/hidden and updating/non-updating objects over 10,000 gameplay steps has zero duplicate/missing eligible updates, zero delivery through expired references and zero cross-instance state corruption, including runtime creation/removal and setting changes.
- **SC-004**: Across 100 level replacements, including same-level reloads, and 20 full session restarts, old references/access stay expired and object/pending-request/resource-demand counts attributable to each successfully closed level return to zero. With no level open, session gameplay counts return to their pre-level baseline. Retained expired-access validation metadata is separately charged to its finite budget and owns no live World or object population.
- **SC-005**: Across 20 surface-only recreation cycles and a headless execution of the lifecycle scenarios, logical state, update/visibility settings and one-time callback counts remain correct for the host's accepted gameplay steps, with zero surface-driven object restarts.
- **SC-006**: Injected admission, preparation, start, update, callback-time conversion and cleanup failures and capacity exhaustion produce the documented outcomes in every case, leave no surviving partial startup population, never deliver stop for failed start, preserve the first ending reason when removal precedes a callback failure, and do not silently end unrelated runtime objects.
- **SC-007**: Equivalent movement over one second, partitioned into 30, 60 and 120 equal gameplay steps with the same held input, differs by at most 0.001 world units; pause, zero-time and update-disabled steps produce zero movement updates.
- **SC-008**: Existing projects and required platform/configuration checks continue to pass, with results distinguishing Windows execution, the selected Android validation environment and unsupported/unmeasured device coverage.
- **SC-009**: Each of two independent project consumers contains at least one ordinary manager with no gameplay-object inheritance that successfully requests creation, performs checked lookup and requests removal through its issued gameplay World interface outside object callbacks. Every tested expired-World, foreign-reference, unsupported-thread/phase and final-release attempt is rejected without affecting another scope or extending a closed level's lifetime.

## Assumptions

- **Primary need**: A native gameplay authoring layer over the existing engine. PlayObject covers players, targets and props but supplies neither physics nor skeletal animation.
- **Selected approach**: Keep PlayWorld as a thin Framework facade for gameplay creation, checked lookup, removal and scoped access. Engine World remains the sole simulation container and retains its existing ownership. The public gameplay facade must not mirror the full entity/storage API. Extending engine World with a generic gameplay provider is an alternative considered but not selected for this feature. Planning must formalize the selected integration in an ADR.
- **Requested contract constraints**: The public base is PlayObject, inheriting from [JetEngine::ObjectRuntime::Object](../../Engine/Source/Runtime/ObjectRuntime/Public/Object.h). Public callback parameter lists are OnPrepare(), OnStart(), OnUpdate(float deltaSeconds), OnStop(reason) and OnRelease(). PlayObject exposes self RequestDestroy(), GetWorld() and update/visibility controls; PlayWorld provides the common RequestDestroy(ref) for referenced objects. The plan/contracts define return/error types, reason/reference/access representations, input access, creation/lookup outcomes, storage and integration; implementation still requires ADR-0024 acceptance.
- **Internal authority, simple authoring**: Object and World members validate level/session, permitted phase, lifetime and owner thread internally. Managers receive public issued PlayWorld access rather than constructing callback authority, and do not need to inherit PlayObject. Input remains a read-only callback-bound view. No public PlayContext or global current-World pointer is required.
- **Identity and construction**: Existing object/class identities are reused. Constructors establish local defaults; gameplay work needing valid identity, placement or World context belongs to OnPrepare or later. Backing entity handles stay internal and distinct; no duplicate object identity, object-directory service or conversion of entity storage to gameplay inheritance is requested.
- **Update/visibility defaults**: Updates are disabled unless explicitly enabled for a type or instance. Visuals are visible by default when valid visual content is selected, subject to existing content readiness. Objects start once when their level becomes playable, regardless of these settings. There is no generic active/inactive state in this feature.
- **Level ownership**: The engine remains the sole owner of its simulation World. Framework PlayWorld supplies scoped gameplay operations over that same World; it is not another World container or a new simulation owner. The existing object store keeps its ownership authority; a new per-level store is not implied.
- **World access lifetime**: A PlayWorld access value is an issued checked non-owning view, not an unqualified raw reference that managers can dereference after destruction. Retention or copying grants no ownership and no rebinding. Public operations report an expired scope safely; the mechanism belongs in the accepted architecture design.
- **Cleanup ordering/access**: Whole-level teardown uses a reverse-admission stop pass followed by a reverse-admission release pass. OnStop may use cleanup-only PlayWorld access while the backing World exists. OnRelease cannot obtain or reuse World command access and cannot resolve peers; it only cleans its own preparation and cancels/releases owned work. Resource completion later does not repeat callbacks.
- **Placement scope**: Independent level placement is the first authoring scope. Attachments, gameplay ownership trees and generalized components need separate demonstrated consumers and decisions.
- **Existing content**: Demonstrations use the current cooked asset path. Model/animation import and a new persistent scene/configuration format are not prerequisites.
- **Reuse evidence**: The two concrete behaviors must first exercise the requirements as project consumers; they do not justify speculative general component/reflection machinery. The two-consumer rule in [Implementation Sequencing](../../Docs/Architecture/07-implementation-sequencing.md) remains binding.
- **Constitution compliance**: [Constitution 4.0.0](../../.specify/memory/constitution.md), particularly principles I–VI, remains authoritative. Gameplay belongs to the gameplay layer; simulation/storage/services must not gain upward gameplay dependencies or backend exposure.
- **Architecture decision dependency**: [ADR-0024](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record) was explicitly accepted on 2026-11-02 and covers inheritance integration, PlayWorld placement, checked access/expiry, manager usage, lifecycle, ownership, entry points, cleanup restrictions and migration. No repeat approval is required for that scope. Synchronization of the [runtime lifecycle](../../Docs/Architecture/04-runtime-lifecycle.md) and other authoritative ownership/module contracts remains task T007 before generic Engine/Framework implementation; no source completion is claimed.
- **Existing authority to preserve**: [Runtime Layers](../../Docs/Architecture/09-runtime-layers.md), [ADR-0007](../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md), [ADR-0008](../../Docs/Architecture/Decisions/0008-handle-based-entity-core.md), [ADR-0011](../../Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md), [ADR-0012](../../Docs/Architecture/Decisions/0012-restrict-object-mutation-authority.md) and [ADR-0013](../../Docs/Architecture/Decisions/0013-scope-object-identities-to-registry-domains.md) remain binding. Deferred World object registration and entity layout changes remain deferred.
- **Platform validation**: Windows and Android remain required. Existing selected MuMu coverage is emulator evidence and implies no physical-device, battery or thermal acceptance. Headless validation establishes logical lifetime independently of display availability.
- **Measurement intent**: Repetition/object counts specify correctness and cleanup workloads, not an unsupported frame-rate or whole-engine performance claim.
- **Design references**: [Epic's actor lifecycle](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-actor-lifecycle) informs the separation between ending gameplay and later reclamation. [AActor::Tick](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/AActor/Tick), [AActor::Destroy](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/AActor/Destroy) and [UWorld::DestroyActor](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UWorld/DestroyActor) inform simple callbacks and object/World removal entry points usable from other code. [UActorComponent](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UActorComponent) documents component-specific activation, not a required general PlayObject active switch. [Godot's node lifecycle](https://docs.godotengine.org/en/stable/classes/class_node.html) remains an ordering reference. These references do not override JetEngine's naming, ownership or no-GC/no-reflection decisions.
