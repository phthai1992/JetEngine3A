# Phase 8: Requirement, scenario and oracle reconciliation

- Date: 2026-11-05; T112/T113 complete in the owner-approved Windows/MuMu scope.
- Source: revision `f8e196323703ada371b473534283df88d1199c0b`, preserved dirty tree;
  BuildFingerprint `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`, unchanged.
- [Native Windows](native-windows.md), [native Android/MuMu](native-android.md),
  [quickstart/production](quickstart.md), [timings/memory](performance-memory.md),
  [raw audit](../../../Saved/Validation/012p8-final2/audit.json).

**Verified** below means the named Windows/MuMu/native recipe has actual same-build
evidence, not physical hardware, arbitrary C++ side-effect rollback or a general
performance guarantee. Physical-device execution and OS TERM/INIT are unobserved
limitations outside the [owner-approved verification scope](../contracts/validation-contract.md#accepted-verification-scope-2026-11-05),
not failed or required closure legs. Native suites run both real projects; headless doubles prove local lifetime
and ordering only. Primary production and supplementary captures prove real
backend fences/uploads, selected surface reloads and checked reset/shutdown.

## All 26 oracles / 21 acceptance scenarios

All named suites are registered in JetEngineModules.psd1 / JetEngineValidation.psd1
and appear in the final 30-selection native matrix or platform fixture receipts.

| Oracle | Scenarios | Actual verification | Status |
|---|---|---|---|
| V01 | US1-S1 | SourceSchema/AuthoringOperations, both project LevelStartup tests, WorldLevelStartup fixture, actual saved production startup | Verified |
| V02 | US1-S2 | INI/default/alternate/editor isolation in WorldLevelStartup and SourceSchema tests; ordinary rebuild/cook fixture | Verified |
| V03 | US1-S3 | Bad/missing/duplicate/excluded defaults and dependencies; LevelStartup/LevelSourceRecovery safe worldless failure, no fallback | Verified |
| V04 | US1-S4 | AuthoringOperations + startup/cooker fixture: stable move/canonical identities, new duplicate identity, no overwrite/interrupted pair | Verified |
| V05 | US2-S1 | Native AdditiveLevelTests and both real project AdditiveLevel suites; production stable Common through 120 cycles | Verified |
| V06 | US2-S2 | PlayLevelLifecycle + both project AdditiveLevel suites: authored/dynamic/Pending membership, selective Stop/Release, surviving scopes | Verified |
| V07 | US2-S3 | Persistent removal rejection; both real project cooked travel and whole-population cleanup ordering tests | Verified |
| V08 | US2-S4 | RenderExtraction/PlayLevelLifecycle/PlayLevelVisibility and project viewpoint tests: no additive viewpoint theft, selected-owner removal clears | Verified |
| V09 | US3-S1, US3-S4 | LevelPreload, LevelContentSession and both project Preload suites: zero construction, minimum targets, discard/cancel acknowledgement | Verified |
| V10 | US3-S2, US4-S2 | DocumentCodec/LevelContentSession, initial/additive cohort/Ready and both real registries; config before constructor, no partial borrow | Verified |
| V11 | US3-S3 | PlayLevelVisibility + project Preload suites: extraction gate, member flags/update/lifecycle independent; thread/phase rejection | Verified |
| V12 | US4-S1 | WorldLevelEnvelope/DocumentCodec/LevelFailure/real project content checkers: corrupt/version/type/config/dependency/viewpoint rejection before constructors | Verified |
| V13 | US4-S2 | LevelFailure's returned/throwing faults at every cohort position; specific first causes, peer reasons, exact pairing and failed-attempt latches | Verified |
| V14 | US4-S3 | LevelRequest/LevelPreload/LevelSourceRecovery: independent slots, latest target, coalescing, cancellation latch, fresh attempt and fairness | Verified |
| V15 | US4-S4 | PlayLevelAccess/PlayLevelLifecycle + native generation/scope tests: stale views/borrows, foreign refs, surviving World/Level scope | Verified |
| V16 | US4-S5 | LevelFailure/LevelSourceRecovery/PlayCloseFailure: retained uncertified owners block progress; explicit drain skips attempted hooks | Verified |
| V17 | US5-S1 | LevelAssetScope/ContentPin/LevelResidency/LevelPacketLifetime; four real production held-packet/incomplete-native-fence/trim workloads | Verified |
| V18 | US5-S2 | Native LevelBudget/LevelResidency bounds/reuse plus four actual 120-cycle/81-combination workloads and exact Common barrier | Verified |
| V19 | US5-S3 | WorldLevelCooker/Startup, real project content checkers, complete Windows staging and all 12 inspected Android project/profile/configuration APKs | Verified |
| V20 | US5-S4 | Real Foundation surface generations 1/2 during play; preseed preparation reloads and reset/shutdown on both projects/platforms; all old-profile regressions | Verified in accepted Windows/MuMu scope; physical/OS TERM/INIT not observed or required |
| V21 | US5-S2 | LevelBudget/DocumentCodec/LevelPreload/request/claim/packet tests: exact/over caps, charged native expansion/scratch/destructors, cancellation accounting; real profile peaks | Verified within stated counter/sampling scope |
| V22 | US4-S4, US4-S5 | PlayLevelAccess/WorldAccess/Visibility, ordinary authoring compile contracts and new parser/native/Private/Level-handle negative fixtures | Verified |
| V23 | US1-S3, US3-S1 | LevelStartup/LevelSourceRecovery + PlayGame worldless recovery tests; zero-time preparation and explicit AssetId recovery | Verified; no no-window scheduling promise |
| V24 | US1-S3, US4-S2 | Required initial cohort faults, all Stop before Release, <=4 initial-plan admission, no partial World Ready | Verified |
| V25 | US2-S3, US4-S3 | Source/request/cancellation/real project travel tests; preseed reset captures certify old worldless session drain before fresh domain | Verified for selected native hosts |
| V26 | US1-S3, US5-S4 | Null/throwing/provisional providers and resource unwind, both compiler header suites, actual includes, Foundation/module ownership fixtures | Verified |

## All 22 functional requirements

Oracle mappings are unchanged from the accepted contract. No unchecked checklist
criterion was silently used as an implementation result.

| Requirement | Evidence oracles | Disposition |
|---|---|---|
| FR-001 | V01, V05, V07 | Verified |
| FR-002 | V01, V04, V19 | Verified |
| FR-003 | V02, V03 | Verified |
| FR-004 | V01, V03, V04 | Verified |
| FR-005 | V05, V06, V07, V09 | Verified |
| FR-006 | V06, V10, V22 | Verified |
| FR-007 | V05, V06, V07 | Verified |
| FR-008 | V06, V10, V13, V24 | Verified |
| FR-009 | V15, V22, V25 | Verified |
| FR-010 | V09, V10, V12 | Verified |
| FR-011 | V09, V14, V21, V25 | Verified |
| FR-012 | V12, V13, V16, V24 | Verified |
| FR-013 | V17, V18, V20 | Verified in accepted Windows/MuMu scope |
| FR-014 | V01, V10, V20, V23, V24 | Verified in accepted Windows/MuMu scope |
| FR-015 | V03, V12, V19 | Verified |
| FR-016 | V08, V11 | Verified |
| FR-017 | V18, V21 | Verified; measured counter/sampling scope is explicit |
| FR-018 | V02, V20, V26 | All old-profile matrices and accepted MuMu surface scope verified |
| FR-019 | V01, V04 | Verified |
| FR-020 | V03, V13, V14, V16, V23 | Verified; bounded correlated outcomes, no invented reset cancellation row |
| FR-021 | V10, V13, V22, V24 | Verified |
| FR-022 | V09, V14, V25 | Verified |

## All six measurable outcomes

| Outcome | Same-source evidence | Disposition |
|---|---|---|
| SC-001 | Two real saved/configured project factories, additive/selective-close native tests and production | Verified |
| SC-002 | Stale-generation native oracles, real 120 cycles/81 combinations, unchanged Common and exact trim counts/bytes | Verified for selected matrix |
| SC-003 | All 26 recipes mapped above; unsafe close remains retained; no paper/mock substitute for required device legs | Verified in accepted Windows/MuMu scope |
| SC-004 | Deterministic atomic cook/full closure, 34 catalog entries/two shaders, Windows staging and both project APK families | Verified |
| SC-005 | Both projects x three profiles x all native configurations, actual reload/reset/lifecycle captures | Verified in accepted Windows/MuMu scope |
| SC-006 | Bounded outcomes, native monotonic startup/preflight/post-prepared/unload timings, current samples/service peaks, unchanged profile | Verified as measured; not allocation-exact total heap or hitch/FPS promise |

## Closure scope and task disposition

T106-T113 are complete. T110 executes all applicable Windows/MuMu recipes; T112
records actual evidence and its limitations. On 2026-11-05 the requester explicitly
confirmed that MuMu is sufficient and physical-device testing is not required.
T113 therefore closes in that approved scope. Actual MuMu surface reloads satisfy
the surface behavior oracle; no extra OS TERM/INIT mechanism is required for this
delivery. Neither unobserved physical hardware nor OS-window events are labelled
Passed. Original raw receipt statuses and historical phase reports are unchanged.

Keep original failed/inconclusive captures and the final hash-bound receipts.
Generated binaries/cooked content/logs remain ignored under Saved/Intermediate/
DerivedData/Binaries; only authored summaries and inputs belong to source control.
The 16-item requirement-quality checklist is unchanged. No extension hook file
was registered. See [feature closure](../closure.md) for the approval and limitations.
