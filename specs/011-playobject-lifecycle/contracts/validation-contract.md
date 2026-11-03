# Validation Contract

Date: 2026-11-02; execution update2026-11-03. Feature: [spec](../spec.md).
The requirements below originated in planning; actual execution and the55-scenario
oracle map are recorded in [executed evidence](../executed-evidence.md) and
[closure](../closure.md). Native matrices, Legacy gates, final managed runs and
representative capture reviews passed. Release's unavailable debug counters and
platform fixture limits are explicit; document checks do not replace runtime evidence.

## Evidence layers

1. Core/native unit and contract tests, including headless GameFramework.
2. Restricted header/negative compile and architecture/catalog fixtures.
3. Managed shipping composition, actual input/content/surface/session scenarios.
4. Visual inspection and explicit device/profile facts.
5. Resource/ownership/counter reconciliation and source-bound archive.

Keep Legacy regression separate from PlayObjects adoption. Feature010 P1/P2 bundles remain Feature010-specific. A legacy capture, fake RHI result or native CPU suite alone cannot close this feature.

## Inventory and build registration

Register GameFramework library, GameFrameworkTests and GameFrameworkPublicContractCompile in the shared catalog, ExpectedTargets/ExpectedNativeSuites for each platform, validation inventory and Android StableOutputKey map. Framework integration tests remain Framework-owned and use existing TestSupport/HeadlessHost under the test exception. Production Framework never depends on TestSupport.

Use the existing Windows executable-family convention: target GameFrameworkTests emits JetEngineSandboxGameFrameworkTests.exe and the public-contract target emits JetEngineSandboxGameFrameworkPublicContractCompile.exe. Android stable keys remain GameFrameworkTests/GameFrameworkPublicContractCompile. The resolver/receipt uses target metadata, not a guessed filename. A local code-integrity rejection remains an execution failure, never a test pass.

Use the same authored test sources on Windows Debug/Release/Automation and Android Debug/Release. Verify compiler include/dependency evidence. Keep v142/NDK21.4; separate instrumentation builds do not replace shipping-toolchain evidence.

Every fresh receipt/report binds CompositionProfile, project, configuration, platform, source/catalog/descriptors, toolchain, generated composition, executable/APK and fixture hashes. SkipBuild requires matching fields. Historical missing-profile reports remain historical Legacy archives and cannot silently certify PlayObjects.

Profile generation/staging/output/cache paths are separate. Managed harnesses refuse Legacy/mismatched receipts before launch.

## Test groups

| Group | Assertions |
|---|---|
| GF.Lifecycle | Five hook oracles; Prepare/Start failures; self-removal; default no updates; settings/visibility independence |
| GF.Dispatch | Admission order/fixed cohorts; no nested lifecycle; finite cascades; managers outside object callbacks |
| GF.Access | Root lifetime; scope/session reuse; wrong-thread-before-provider; cleanup ceilings; no rebinding |
| GF.BorrowInput | Exact Inspect/Find result/state/borrow matrix and validation precedence; immutable input; epoch expiry; nested visitors preserve enclosing views |
| GF.NativeAdmission | Caught factory/constructor exceptions versus allocation-free noexcept binder false rejection; unchanged out/unpublished rollback/no lifecycle; raw Create/Register rejection; generation burn; nested admission guards |
| GF.NativeDestroy | Raw normal request route; unsupported phase rejection; NativeReleaseReady; no destructor-driven hooks; removal then returned/throwing update failure retains Removed with independent error and exactly-once cleanup |
| GF.Close | Ready failure; two passes; checked-close/shutdown propagation; retained candidate; retry without replay |
| GF.Numeric | Delta conversion before dispatch; placement/viewpoint checks; unchanged output/state |
| GF.Visual | Scope/tuple/device/surface observation; upload/pipeline readiness; fixed failure feedback; query admits no work |
| GF.Limits | Object/preparation/command/type/arena/visual/requested-byte bounds; pre-constructor reservation |
| GF.Compatibility | Legacy defaults/factory/classes/traces; profile provenance and no fallback |
| GF.Production | Both actual managed projects; movement/managers; complete populations; input/focus; reset/surface |

## Scenario ranges (all 55)

| Journey | Scenarios | Primary groups |
|---|---|---|
| US1 authoring/lifetime | US1.1–US1.8 | Lifecycle, Dispatch, NativeAdmission, Compatibility |
| US2 spawn/settings/removal | US2.1–US2.9 | Dispatch, NativeDestroy, Access |
| US3 placement/input/visuals | US3.1–US3.9 | Numeric, BorrowInput, Visual, Production |
| US4 scope/display/cleanup | US4.1–US4.8 | Close, Access, Production |
| US5 failures/limits | US5.1–US5.11 | NativeAdmission, Close, Limits, Numeric |
| US6 managers/World | US6.1–US6.7 | Access, Dispatch, BorrowInput, Production |
| US7 adoption/compatibility | US7.1–US7.3 | Compatibility, Production, restricted headers |

Tests can cover multiple scenarios. Reports identify exercised scenarios/configurations, not a hardcoded future total case count.

## Requirement traceability (all 36)

| Requirement | Design authority | Verification |
|---|---|---|
| FR-001 | Inheritance/registry/admission | Same ClassInfo/ObjectId, no entity inheritance |
| FR-002 | Ownership/scope model | One World association, non-owning refs, no retained graph |
| FR-003 | PlayGame/source entry | Initial declaration and plain-manager issuance |
| FR-004 | Authoring headers | Restricted compile, no manual dispatch/low-level includes |
| FR-005 | Admission/attempt flags | Prepare-release pairing; caught factory/constructor exception and binder false unpublished rollback, no lifecycle |
| FR-006 | Lifecycle/ready seat | Start/Stop pairing and ending reasons |
| FR-007 | Boundary cohorts | Pending callback-created instances; no recursion |
| FR-008 | Close transaction | Entire reverse Stop pass precedes reverse Release |
| FR-009 | Eligibility | Default off, once/eligible step, no-update lifetimes |
| FR-010 | Independent setters | Hidden/updating and visible/non-updating; no activation |
| FR-011 | Coalesced changes | Last request wins; visibility next scene; removal dominates |
| FR-012 | Input/numeric | Same sample; checked float conversion before dispatch |
| FR-013 | Pause/control | Zero update but cleanup/start/removal/shutdown progresses |
| FR-014 | Placement | Finite/unit/matrix and unchanged-state rejection |
| FR-015 | Visual/query | No per-object demand fan-out; true completion; independent lifetime |
| FR-016 | Viewpoint | Same-scope selection; expired selection gives empty view |
| FR-017 | Ref/borrow | All states, type/scope rejection, native reuse |
| FR-018 | Removal protocol | Self/peer/manager/native paths, idempotency; Removed stays stable after returned/throwing update failure, peers continue |
| FR-019 | Resource distinction | Scene omission; packet lease/fence retention |
| FR-020 | Hook self-removal | Prepare cancel; successful/failed Start pairing |
| FR-021 | Replacement/reset | Fresh population; no migration; old access expires |
| FR-022 | Cleanup permissions | Stop restricted; Release/cached-view bypass denied |
| FR-023 | Surface/session | Surface preserves objects/access; reset creates fresh identities |
| FR-024 | Failure locality | Initial unwind; object-update failure isolates |
| FR-025 | Checked World/session close | Errors reported; no replay; releaseReady retention |
| FR-026 | Failure summaries | Identity/event/reason, bounded truncation/counters |
| FR-027 | Limits | All caps; pre-constructor reservation; finite drain |
| FR-028 | Arena/authority | No public context/global resolver/unsupported-thread dispatch |
| FR-029 | Real consumers | Input/time behaviors in both managed shipping projects |
| FR-030 | Guide/contracts | Manager, removal, cleanup, limits documented |
| FR-031 | Compatibility | Legacy defaults/factory/resource/input regression |
| FR-032 | Project ownership | No shared project literals; new type needs no dispatcher edit |
| FR-033 | Placement | One native World; no Engine→Framework or Renderer→Runtime edge |
| FR-034 | GetWorld/issuance | Normal/Stop/Release/constructor distinctions |
| FR-035 | Arena expiry | No RC; slot reuse; pointers clear; root lifetime and finite metadata |
| FR-036 | World operations | Manager outside object callback; exact result/state/borrow matrix, validation precedence and stale reuse, no object inheritance |

## Outcome workloads

| Outcome | Passing oracle |
|---|---|
| SC-001 | Both projects use public types/manager APIs, zero manual object loop or permission plumbing |
| SC-002 | Exact event oracle for every scenario, including attempted flags and cleanup errors |
| SC-003 | 1000 mixed objects ×10000 steps; exact eligibility/order/state; tiny-cap variants separate |
| SC-004 | 100 level changes,20 resets; closed gameplay/demand counts zero; fixed arena separately accounted |
| SC-005 | 20 surface cycles plus headless; same scope/state/settings, display eligibility changes only |
| SC-006 | Every failure/reservation/delta injection; no partial startup or silent peer ending; removal-before-update-error keeps reason and once-only hooks |
| SC-007 | One second at30/60/120 steps, error≤0.001 units; no movement update when paused/disabled/zero-time |
| SC-008 | Required native/profile/header/legacy gates and matching receipts/device facts |
| SC-009 | Plain manager in both apps creates/finds/removes with no object callback; exact non-ready/type/scope/phase/thread results, invalid scopes reject |

## Additional safety oracles

- Force generation saturation and terminal epoch thresholds with tiny limits. Reserved epochs complete required closing/Stop/Release/Shutdown once; slots retire, never wrap.
- Retain views through World/session recreation while the explicit app root lives; no retained/rebound provider. Calling after root destruction is unsupported and not falsely tested safe.
- A.Update → borrowB.Use → RequestDestroy(A): no A cleanup until outer hook/visitor stack unwinds. Outer input remains valid; checked borrows expire after the enclosing hook.
- Factory/constructor exceptions caught by CreateInitialized and false from the allocation-free noexcept binder both restore the outer denied/normal stage, preserve output, unwind unpublished native/Framework reservations and burn the candidate generation, with no lifecycle hooks. A binder exception escaping noexcept terminates; no recoverable binder-throw test is required or claimed. Nested same-table create/register rejects before a nested factory. Raw managed publication rejects without claiming its C++ constructor never ran.
- A concrete managed type missing its own class declaration cannot pass typed Register/Create/Find by inheriting StaticClass. Verify the JetDeclaredClass compile-only guard and unchanged four-field ClassInfo layout on both compilers.
- Native destructor requests reject for uncleaned managed peers during native flush. No author lifecycle runs inside ObjectRuntime.
- NativeReleaseReady permits disposal after provider detach. Retained unsafe close skips native flush/DestroyAll, not only World reset.
- Failed managed OnTick takes the actual early-return path, retaining pending ownership for checked shutdown. Object-local hook errors complete safe drain and return adapter success.
- OnShutdownChecked error reaches final result: completed failure may reach Terminated; incomplete ownership cannot. Test destructor terminal behavior in a child process.
- Source Create throws/fails/null-success/modifies failed output: no adapter/arena lease escapes.
- Candidate Start requests another level then fails: no pending transition survives rollback. Worldless manager recovery still works.
- Render query reports actual upload/pipeline failure, matches scope/device/surface, admits no work and never reuses old-cache Ready for another World.

## Review-resolution oracles

| Resolution | Required exact oracle | Planned tasks |
|---|---|---|
| I1 | Inject constructor/factory throw and binder false separately; each returns failure with unchanged output, no published ready object/hooks, restored stage and unwound reservations/burned generation. Assert binder/hook signatures remain noexcept; do not throw through them expecting catch/rollback. | T011, T013, T031 |
| U1 | Execute every row of the [API matrix](gameplay-api.md#inspection-and-typed-lookup-result-matrix) on both native compilers. Non-ready same-World observations succeed without borrow; only compatible Ready Find borrows. Check live type-mismatch precedence, malformed/foreign reference errors, closed-view Cancelled, phase InvalidTransition, wrong-thread ThreadViolation and stale-slot isolation. Inspect is allowed in Stop/GameClosing; Find is not. | T032, T080, T081, T083, T087 |
| C1 | Started A.Update successfully requests A removal then returns failure; repeat with throw. OnStop receives Removed, EndingReason stays Removed, Update failure has independent object/type/session/World/event provenance, required Stop/Release attempt once after outer unwind, no later A update and unaffected eligible B still updates. A control with no earlier ending cause chooses UpdateFailed. | T041, T069, T071, T072, T078 |

These are planned assertions; document consistency checks do not execute them.

## Managed production fixtures

Use existing cooked content. Sandbox has194 drawable objects plus invisible viewpoint; ContentValidation132 plus viewpoint. Each has an input mover, time target and ordinary manager; remaining objects are static/no-update.

Managed witnesses use ObjectId/full World scope, hook counts, input sequence/effect and command outcomes. Do not fabricate legacy entity markers or use Legacy captures as managed proof.

Shipping probes demonstrate positive input and drop/disconnection controls, complete submission, World replacement, same-process reset, stale-view rejection and surface-only survival. Capture only after actual resident/eligible submission, then inspect separately. Record PID, app/profile/artifact hashes, session/World/surface identity and current/peak pools/process memory.

Last-actor removal need not evict the technical content cache. World close clears logical gameplay ownership; cache owners, packet leases and real fences govern eventual native release. Validate their existing completion protocol rather than immediate GPU-free fiction.

## Execution discipline

Fresh ignored Saved/Validation/011-* directories; do not rewrite Failed/Inconclusive records. No concurrent authored edits during fixture snapshots and no parallel device-mutating probes. Feature010 bundles cannot sign off Feature011. The original planning phase performed no builds or device work. Subsequent executed gates are recorded in closure.md; no commit/push or unrelated source cleanup was performed.
