# 0012: Restrict object mutation authority to the owning sequencer

- Status: Accepted
- Date: 2026-10-31
- Decision owners: ObjectRuntime, EngineRuntime, Framework consumers, Sandbox, Windows/Android build and verification owners; repository owner accepts the decision
- Scope: ObjectRuntime ownership/control capabilities, session accessors, world-closing callback context, registration and destruction lifecycle
- Supersedes: the unrestricted ObjectTable access and caller-created safe-point mechanism of [ADR-0011](0011-object-runtime-and-owned-object-model.md); no other object/entity or World ownership decision
- Superseded by: [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md), accepted 2026-11-02, only for the explicitly extended client admission/request and checked cleanup contracts.

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.

## Lineage update (2026-11-02)

Accepted [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md) adds generic initialized admission/request safeguards and checked World/session cleanup integration for the Framework gameplay layer. ObjectRuntime remains Core-only; owner apply authority, expiring close capabilities, finite release admission, native identity and World ownership remain binding. The historical decision body below is unchanged; source migration and verification remain feature011 tasks.

## Context

[Review R02 and R11](../Reviews/2026-10-31-aaa-architecture-review.md) demonstrate that game code can flush the session table from `OnTick`, or create its own `SafePointScope`. The session therefore cannot preserve the borrows whose lifetime the safe point is meant to protect. Destructors may also create objects and extend the release queue indefinitely. ADR-0011 requires a legitimate exception: an owner closing a World must release objects before their borrowed World disappears.

## Decision drivers

- Enforce which consumer may apply destruction, without an ObjectRuntime dependency on EngineRuntime.
- Preserve explicit ownership, generation-checked handles and same-frame entity release after object destruction.
- Keep world-close cleanup usable at transition, shutdown and startup rollback.
- Reject resurrection during release rather than claiming arbitrary user destructors have a fixed frame cost.
- Keep PC and Android contracts identical and headless verification possible.

## Considered options

1. Keep unrestricted access, add assertions and more comments.
2. Expose restricted client access and retain owner control at the sequencer; issue scoped close access only for the closing callback.
3. Add garbage collection or reference-counted ownership.

## Decision

Choose option 2. These names describe responsibilities; final signatures are implemented only after acceptance.

1. **Separate ownership, client access and control.** The ObjectRuntime-owned store creates its owner control and a restricted `ObjectAccess` view. The session retains ownership/control and passes only the view to games. Client access supports creation, resolution, destruction requests and counts; it exposes no flush, immediate destruction, unregister or capability factory. Constructing another independent store grants control over that store only.
2. **Keep dependencies downward.** ObjectRuntime depends only on Core and the standard library. Its capability implementation has no EngineRuntime friendship/include or upper-layer phase enum. EngineRuntime owns the placement of scoped apply operations in `WorldTransition`, `DeferredRelease`, shutdown and startup rollback. Tests own independent stores and exercise the same owner-control API.
3. **Make apply authority unforgeable through supported APIs.** Apply scopes have private construction through the store's owner control. Client views cannot recover control. A scope is bound to the exact store, owner thread and active epoch; passing a capability to another store or using it after expiry is rejected in every build. No caller-controlled boolean is accepted as proof of a safe point.
4. **Preserve immediate world-close cleanup.** Extend the world-closing callback with a narrow `ObjectCloseAccess` value issued by EngineRuntime after it opens the close apply scope. The value can immediately destroy owned objects on that session store; it cannot flush the whole store or open another scope. It expires when that callback returns, before the World is released. Copies carry the same epoch and do not extend lifetime; reuse after return, in `OnTick`, on another thread or after another close scope begins is rejected. The value remains a session-bound borrow and must not outlive the session store. A saved C++ pointer to a destroyed callback parameter is ordinary dangling-pointer misuse, not a supported token use.
5. **Apply in the existing order.** In `DeferredRelease`: object flush, entity release flush, then transform settlement. At world close: invoke closing callback with scoped close access, finish closing-object requests before their World borrow becomes invalid, then release the World. Shutdown and failed-start rollback use the same close rule. A scope cannot be nested to extend an expired callback epoch.
6. **Bound the set of destruction work.** Reject creation and registration while applying destruction, while running world-closing callbacks, and after session/store shutdown begins. Reject before invoking constructors/factories. A destructor may enqueue destruction of an already-existing object; duplicates are idempotent. Reentrant flush is rejected or serviced by the outer owner operation, never recursively executed. The drain can therefore consume only the finite live set admitted before apply, rather than newly spawned occupancies. This bounds object count, not destructor CPU duration; no hard latency guarantee follows.
7. **Keep external registration owner-only.** Record the issuing store binding on Object, and reject registration whenever the instance is already owned or registered by any store; do not rely on resolution in the destination store. Unregistration remains immediate, but requires owner registration control and precedes destruction of the external instance. Owner teardown must unregister every external instance before the store disappears; diagnose nonzero registrations and owned leaks with type/domain/identity. This does not introduce a hidden shared lifetime or a second global resolver.
8. **Keep raw memory safety obligations explicit.** Resolved pointers are borrows until the next applicable release boundary; direct `delete`, retaining borrows across apply or destroying an external instance before unregister remain unsupported C++ misuse. Public API restriction prevents supported flush/scope misuse, not hostile casts or arbitrary writes.

## Rationale

The component that owns the safe point must retain the power to apply changes. A narrow close capability preserves the one immediate-release use case without returning blanket control to gameplay. Refusing creation during release removes the self-replenishing queue failure and simplifies teardown independently of whether a collector exists.

## Consequences

### Positive

- Client code cannot call apply operations or mint same-store authority through its supported API.
- Retained close values fail by epoch rather than silently extending the callback lifetime.
- Release and teardown terminate over a finite admitted object set when user destructors themselves terminate.
- There is no new module, upward dependency, Forge boundary, GC or shared ownership.

### Negative

- `SessionObjects`, `EngineRuntime::Objects`, headless fixtures and world-closing callbacks require source migration.
- Destructor-driven creation currently supported by ObjectRuntime becomes a rejected operation; callers must schedule creation for a later normal phase instead.
- External registration still has an explicit lifetime obligation; it is not automatic ownership of external objects.
- Phase/thread/epoch validation and leak diagnostics add bookkeeping that must be measured.

### Follow-up work

- [ ] Record acceptance before editing the public contracts or lifecycle implementation.
- [ ] Migrate accessors and callbacks together; update ObjectRuntime/EngineRuntime README contracts, runtime lifecycle docs, ADR lineage and both authored build manifests.
- [ ] Convert existing destructor-spawn tests into rejection tests and add epoch/registration misuse coverage.

## Validation

- Negative compile consumers cannot flush, unregister session entries, construct owner scopes or recover control from `ObjectAccess`; run with MSVC and Android NDK Clang.
- Runtime tests reject an expired copied close value, foreign-store capability and wrong-thread use; cover transition, clean shutdown and every partial-start rollback.
- A close callback can release an object borrowing that World before World destruction; the same test passes on all three Windows configurations and the Android native graph.
- A destructor can request destruction of another existing object in the same flush, while creation/factory/registration attempts are rejected without side effects; self-replenishing and reentrant cases terminate.
- Duplicate registration across two live stores is rejected without changing either existing identity or owner binding. Retain zero-live-count and external-registration diagnostics after shutdown.
- Run the shared lifecycle tests on native ARM64 Android, plus surface recreation/device smoke to prove host interruption does not bypass the owner gate. No device means deferred, not passed.

## Migration and removal

First accept this ADR; then synchronize contracts and compile-fail fixtures before migrating all callers in one buildable change. Do not leave an unrestricted compatibility accessor publicly available. The duplicate-registration guard preserving ADR-0011's one-identity promise may be fixed independently before acceptance. Reverting the capability/lifecycle change requires a superseding ADR and caller migration; it must not restore the known unrestricted session access silently. [ADR-0013](0013-scope-object-identities-to-registry-domains.md) may widen IDs independently; neither change authorizes ADR-0011 stage 3 (`World : Object`).

## Revisit conditions

Jobs need read borrows across phases; teardown latency exceeds measured budgets; an external-registration owner cannot outlive its registration; or a real consumer requires creation from release callbacks. Any widening of apply authority needs an explicit decision and new negative tests.

## References

- [Constitution](../../../.specify/memory/constitution.md), principles I, III, IV, V and VI.
- [ADR-0011](0011-object-runtime-and-owned-object-model.md), explicit ownership and safe-point order.
- [Runtime layers](../09-runtime-layers.md), L2 and L4 responsibilities.
- [Remediation review](../Reviews/2026-10-31-aaa-architecture-review.md), R02, R03 and R11.
