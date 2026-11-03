# 0024: Add a thin PlayObject and PlayWorld gameplay layer

- Status: Accepted
- Date: 2026-11-02
- Decision owners: GameFramework; ObjectRuntime; EngineRuntime; RenderCore/Renderer; Launcher/FoundationHost; Sandbox/ContentValidation; Windows/Android build and validation owners; repository owner
- Scope: Framework gameplay module and public authoring API; Engine-owned application source/ready/checked-cleanup/status seats; generic Object admission guards; selected project composition and evidence
- Supersedes: ADR0012 only where client creation/request handling and checked cleanup are explicitly extended below; the project-only session-adapter wording in runtime lifecycle documentation
- Preserves: ADR0007 World ownership, ADR0008 entity storage/two-consumer condition, ADR0011/0013 identity/ClassInfo/no-GC rules, ADR0015/0016 resource ownership, ADR0019/0020 unchanged Foundation host, ADR0021–0023 work/publication/retention policies
- Superseded by: none

## Acceptance record

- **Accepted**: 2026-11-02.
- **Approver**: Repository owner / current task requester, for all affected owner scopes listed below.
- **Explicit evidence**: `ok, duyệt ADR-0024` in this chat, after the I1/U1/C1 fixes were synchronized and speckit-analyze reported no open findings.
- **Approved scope**: The complete reviewed decision D1–D8, including the Engine integration seats, no-RC application-root lifetime, native admission/request protocol, exact lookup result matrix, stable ending-cause oracle, limits, compatibility profiles and verification requirements. The earlier facade choice alone was not approval; this explicit acceptance satisfies Constitution IV for this scope.
- **Implementation status**: Source migration, prototype/baseline work, architecture/module documentation synchronization and native/device acceptance remain implementation tasks. This acceptance record implements no runtime behavior and claims no test pass.
- **Execution rule**: Do not request this approval again for the accepted scope. Follow the remaining dependencies and verification gates in [tasks.md](../../../specs/011-playobject-lifecycle/tasks.md); a later change to the accepted boundary requires a superseding decision.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Architecture and ownership policy | Repository owner / task requester | 2026-11-02 | Explicit `ok, duyệt ADR-0024` in this chat |
| GameFramework gameplay API and private adapter | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| ObjectRuntime admission/request contracts | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| EngineRuntime source, ready and checked cleanup | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| RenderCore/Renderer observation and resource contracts | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| Launcher/FoundationHost application-source ownership | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| Sandbox and ContentValidation consumers | Repository owner / task requester | 2026-11-02 | Same explicit approval |
| Windows/Android build and validation | Repository owner / task requester | 2026-11-02 | Same explicit approval |

## Context

The engine has native session/World/entity/render/asset/input machinery and ObjectRuntime, but no managed gameplay base. Games currently coordinate entities and callbacks themselves. Feature011 requires PlayObject, automatic prepare/start/update/stop/release, manager access through PlayWorld and no public PlayContext in update.

World is L5 and cannot depend on Framework. GameFramework is L6 and may consume public Engine contracts. A second simulation World, an Engine-to-Framework compile dependency and reproducing UObject/reflection/GC are outside the project direction.

Actual source has missing integration seats:

- OnWorldOpening occurs before native BeginPlay; no notification exists between BeginPlay and candidate publication.
- World close and session shutdown callbacks are void, so user cleanup failure cannot be propagated truthfully.
- The captureless factory cannot carry access-validation ownership through session recreation.
- ObjectAccess can publish unbound managed types and request native destruction without Framework lifetime knowledge.
- Asset CPU Ready and aggregate draw counts do not establish per-content display readiness.

Public stale World access must remain safe after level/session close. Accepted rules prohibit reference counting at any layer; hiding a counter in Framework would not become authorized merely because a checker misses it.

## Decision drivers

- Ordinary game code authors PlayObject behavior without entity/store/flush plumbing.
- Manager/system code uses the same World facade without inheriting PlayObject.
- Reuse the one native object identity and one existing simulation World.
- Make lifetime/failure semantics exact, bounded and testable on both native graphs.
- Preserve Legacy project behavior/evidence while independently proving managed adoption.
- Keep Foundation unchanged and the compile graph downward.
- Avoid a global current-World service or hidden object directory.

## Considered options

1. Thin Framework facade with a private session adapter over existing public Engine services.
2. Add gameplay object APIs to Engine World through a generic provider.
3. Move the gameplay base and object population into the Engine World layer.
4. Require every project to implement the low-level game/session contract and per-object loop.
5. Use private shared/intrusive ownership for stale-view metadata.

Choose option 1. Options 2/3 require broader ownership/semantic changes merely to unify an API name. Option 4 fails the authoring requirement. Option 5 violates existing policy; this decision requests no reference-counting exception.

## Decision

### D1 — Placement and supported API

GameFramework owns PlayObject, PlayWorld and the private IGameInstance adapter. PlayObject derives from existing ObjectRuntime::Object. Public callback parameter lists are OnPrepare(), OnStart(), OnUpdate(float deltaSeconds), OnStop(PlayEndReason), OnRelease(); all return RuntimeResult, with default Success and caught author exceptions.

PlayWorld is a checked value facade for one existing World. It exposes creation, typed checked lookup and RequestDestroy(ref). PlayObject exposes self RequestDestroy(), GetWorld(), update/visibility controls, placement, logical visuals and input access. Ordinary managers receive issued PlayWorld access through the high-level entry point. No PlayContext update argument, generic activation switch, second simulation owner or direct Engine entity/store access is required.

Ordinary authoring headers contain no World.h, ObjectTable.h, EngineRuntime.h, Renderer/RHI or private include requirements. Host integration is a separate public header.

### D2 — Explicit no-RC application root

Add Engine-owned IGameInstanceSource::Create(GameInstancePtr&). Bootstrap owns the selected source once across native Init/Exit resets; Runtime borrows it. Framework source owns the game factory and a fixed 64-slot/64-KiB arena. Legacy noarg factories remain supported.

Issued views borrow that application arena. They are safe across World/session close while the application source lives; invoking after root destruction is unsupported native borrow misuse. No value owns a World/provider or increments a reference count. Object references remain pure value IDs. No global mutable arena/current World is created.

Session/World slots capture native object domain and World identity, check owner thread before mutable reads, clear provider pointers before generation reuse, and retire at saturation. Reserve terminal invocation epochs (2*maxObjects+8 per World, eight per Session) so counter exhaustion can reject normal work yet complete exact cleanup without wrapping, then retire the slot.

### D3 — High-level game integration

PlayGame supports explicit class registration, startup descriptor, level setup, a manager frame hook, closing and checked session cleanup. The private adapter implements native IGameInstance.

Append native read-only objectDomain, diagnostic sink and graphics-free visual-status seat to GameInstanceContext. Source/factory boundaries catch exceptions, reject null successful output and unwind provisional failed output. OnInit creates no World-bound objects; failed setup is cleaned before returning failure.

The existing EngineRuntime/WorldContext still owns all simulation creation/destruction and frame phases. No Engine header includes Framework. Typed class construction reuses existing ClassInfo/factories and no reflection/codegen.

### D4 — Ready and checked cleanup contracts

Add default-success OnWorldReady after native BeginPlay/settlement and before candidate publication, followed by final settlement. Add default-compatible OnWorldClosingChecked and OnShutdownChecked returning GameCleanupResult {result, releaseReady}; legacy void hooks are delegated once by defaults.

A completed author failure is reported even after safe ownership teardown. Incomplete ownership retains provider/native objects/World or session; no Tick/extraction/replacement, native flush or DestroyAll proceeds on an uncertified retained-close path. Candidate ownership must never be lost by local unique_ptr destruction.

Callbacks latch attempts before invocation and retry internal drain only. Whole-level close marks the complete population ending, runs every reverse-order stop before any reverse-order release, then disposes cleaned native objects through owner-issued close access before World release. The first ending cause is never overwritten: accepted self-removal followed by an update error/exception keeps Removed, reports the error independently, delivers required terminal hooks once and preserves eligible peer updates.

Keep current failed-OnTick early return: managed success certifies safe logical cleanup before the existing native flush. Fatal adapter failure retains pending ownership for checked shutdown. Suppress new frame publication after a failed game/transition tick until recovery. Existing destructor fail-closed behavior remains if finalization cannot establish safety.

SessionEnded covers shutdown/reset because native host provenance does not reliably distinguish them. Candidate-origin level requests are buffered until commit is confirmed later and discarded on rollback/closing.

### D5 — Generic native admission/request guards

ObjectRuntime adds default-accept protected admission/request hooks and a narrow initialized-create seat with call-borrowed factory/binder. It remains Core/standard-library-only.

Reserve native and Framework bookkeeping, construct, privately bind/validate a candidate, then stamp/publish its ObjectId. Hold a per-table admission guard through constructor/binder/validation/commit or unwind. Rejected candidate generations advance/retire. Frame binding/metadata reservations roll back together. No TLS construction authority is introduced. CreateInitialized catches factory/constructor exceptions; the allocation-free noexcept binder rejects by false. Both recoverable paths unwind unpublished reservations, burn the candidate generation and preserve output; a binder exception escaping noexcept terminates and is not a recoverable rollback case.

PlayObject final admission requires owned mode and matching private binding; raw unbound publication and external registration reject. Final destruction-request admission performs bounded logical Ending only, without author hooks/allocation. A private NativeReleaseReady bit permits already-cleaned disposal without dereferencing a detached provider.

No new client apply/control capability is exposed. Native owner flush/DestroyAll is allowed only after checked readiness. Destructors never deliver derived gameplay lifecycle. Raw unauthorized creation can still execute a constructor before rejection: constructor gameplay side effects/arbitrary casts/direct delete are unsupported C++ misuse, not a new security boundary.

ObjectId remains 16 bytes; ClassInfo remains its four existing fields. Add a compile-only JetDeclaredClass alias to the existing declaration macro so typed gameplay APIs reject accidentally inherited metadata before unsafe casting; this is no runtime property/type schema. Object vtable changes require complete same-source native rebuilds, not mixed-binary compatibility. World/Object stage 3 and entity layout changes remain deferred.

### D6 — Ordinary manager scopes and temporary access

Public World values can span permitted gameplay invocations. Input and object borrows capture the enclosing dispatch epoch and expire on return. Borrow.Use visitors inherit the enclosing epoch/ceiling and cannot trigger cleanup before the outer author stack unwinds. Ready access expires immediately when removal is accepted. The API matrix fixes Success/Pending, Success/Ending and Success/Expired with no borrow for well-formed same-World references; compatible Ready Find alone issues a borrow. Invalid/foreign references and incompatible live types fail with InvalidArgument, expired World views with Cancelled, unsupported stages with InvalidTransition and wrong-thread use with ThreadViolation. Inspect is untyped; Find checks present-record type before returning state and never resolves a stale target to a reused occupant.

OnStop has only cleanup-limited World access. OnRelease/NativeRelease cannot obtain or reuse World commands. Copies of immutable input values can persist but convey no authority. All public gameplay operations enforce scope/phase/thread in every configuration, independently of optional Runtime diagnostic checks.

### D7 — Visual status without resource-policy migration

Use logical visual IDs and existing World/cache scopes, never per-object Asset scopes/demands. Preserve the existing 64-tuple cache-lifetime limit, no per-actor eviction/refcount policy.

Add a graphics-free Runtime query translating lower-layer RenderCore observation records. RenderCore/Renderer do not depend upward on EngineRuntime/World/Framework. Ready requires actual residency completion and compatible pipeline/device/surface state; CPU Ready and aggregate draw counts are insufficient. Observation is read-only and bounded to 64 records plus one fixed rejection witness/32 KiB.

Individual object release drops logical associations. Existing cache owners, frame leases and real fences determine native reclamation. Surface recreation preserves gameplay but invalidates display eligibility until setup completes.

### D8 — Limits, profiles and adoption

Defaults: 2048 admitted objects/pending preparations, 4096 commands, 128 types, 64 visual tuples, 4 MiB requested Framework metadata and 8 MiB requested object bytes/session, 64 KiB/object. Requested bytes exclude allocator overhead, native table storage and game nested allocations; whole-process budgets remain binding.

Keep Legacy default composition/classes/tests. Add PlayObjects profile in the same Sandbox/ContentValidation modules, selected by ApplicationFactory metadata. Isolate outputs/staging/Android IDs/receipts; no silent fallback. Preserve the one Launcher and unchanged Foundation pin.

Two project-owned concrete behavior prototypes precede generic Framework extraction. Both managed projects then demonstrate input mover, time target and ordinary manager using only public gameplay APIs. Existing legacy evidence is not reclassified as managed acceptance.

## Rationale

This design supplies the requested actor-like authoring experience without moving gameplay into the simulation container. The application source solves lifetime after session reset with explicit ownership, not policy-breaking hidden sharing. Checked ready/cleanup seats make failure and initialization observable before success is reported. Generic native guards close supported low-level bypasses without pushing gameplay vocabulary into ObjectRuntime.

The added Engine contracts are each tied to a concrete requirement and independently testable. The World/entity/render snapshot model remains intact.

## Consequences

### Positive

- One object identity, one native World, clear Framework ownership of gameplay semantics.
- Ordinary update receives only delta time; managers use a familiar World facade.
- Safe checked stale access within the application root lifetime.
- Startup, cleanup, raw admission and readiness errors have explicit outcomes.
- Legacy consumers remain supported and new adoption is independently measured.

### Negative

- Application source/root lifetime becomes an explicit host integration responsibility.
- Several source/ABI contracts require coordinated Windows/Android rebuilds.
- Checked borrows are more explicit than unchecked Actor pointers.
- Visual cache lifetime quota and requested-byte accounting remain product limits.
- Fatal native ownership failure still cannot be “recovered” by destroying retained state.

### Follow-up work

- [x] Record affected-owner acceptance before dependent implementation. Accepted on 2026-11-02 with the explicit evidence recorded above.
- [ ] Synchronize architecture overview/module map/dependency/lifecycle/layer docs; preserve accepted history through lineage notes.
- [ ] Add module README ownership/contract/errors/compatibility sections and public header examples.
- [ ] Register native suites/public-header guards/profile receipts on both build graphs.
- [ ] Complete independent managed app/input/surface/content evidence and limits/oracles.
- [ ] Execute the generated dependency-ordered implementation tasks under this accepted authority, preserving remaining prototype, documentation, source and verification dependencies.

## Validation

The [validation contract](../../../specs/011-playobject-lifecycle/contracts/validation-contract.md) maps all 36 requirements/nine outcomes and all 55 scenario ranges.

Required oracles include source/arena reset, copied stale views, counter saturation with terminal reserves, wrong-phase/thread/cross-World rejection, initialized and raw admission, native request backdoors, nested visitor quiescence, post-BeginPlay start failure, checked World/session cleanup failure/retention, caught factory/constructor exceptions and noexcept binder false rejection, the exact lookup result/state/borrow matrix, removal-before-update-failure reason stability, candidate level-request rollback, real-fence readiness and legacy/profile identity.

Windows Debug/Release/Automation and Android Debug/Release are required. Scope/borrow tests are headless; actual rendering/fence/input/surface evidence is separate. MuMu remains emulator/native-bridge evidence. No physical, thermal or race-free certification follows from mock/native unit success.

## Migration or removal strategy

Implement the Engine defaults first and prove legacy compatibility. Keep Legacy composition while opt-in managed consumers and fixtures land. Do not remove legacy classes/evidence in this feature.

If later retiring the facade, first migrate public consumers and source factories, expire all issued access, remove Framework callbacks/guards only after no managed instances remain, then withdraw module/profile metadata and owning contracts through a superseding ADR. Never replace issued views with a global current-World resolver.

## Revisit conditions

- Demand for object attachment/components, editor or script integration.
- Multiple gameplay providers justifying a World extension model.
- Required view safety beyond application-root lifetime.
- Measured Frame/arena/visual-cache limits blocking real content.
- New persistent scene/animation formats or physical-device requirements.
- A change to native ownership, source lifetime or accepted no-RC policy.

## References

- [Constitution](../../../.specify/memory/constitution.md), [layers](../09-runtime-layers.md), [dependency rules](../03-dependency-rules.md), [sequencing](../07-implementation-sequencing.md).
- [ADR0007](0007-engine-owned-world-lifetime.md), [ADR0008](0008-handle-based-entity-core.md), [ADR0011](0011-object-runtime-and-owned-object-model.md), [ADR0012](0012-restrict-object-mutation-authority.md), [ADR0013](0013-scope-object-identities-to-registry-domains.md).
- [ADR0015](0015-gpu-resource-retirement-and-binding-contracts.md), [ADR0016](0016-versioned-cooked-assets-and-async-residency.md), [ADR0022](0022-publish-bounded-frame-packets-with-leases.md).
- [Feature spec](../../../specs/011-playobject-lifecycle/spec.md), [research](../../../specs/011-playobject-lifecycle/research.md), [public contract](../../../specs/011-playobject-lifecycle/contracts/gameplay-api.md), [integration](../../../specs/011-playobject-lifecycle/contracts/runtime-integration.md).
