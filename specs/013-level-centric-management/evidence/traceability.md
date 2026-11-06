# Final Feature 013 traceability

Status: Passed, 2026-11-06. T109 reconciles executed observations after the final
quickstart. All 18 oracles, 24 functional requirements, six outcomes and 23 scenarios
below have current applicable evidence. No required observation remains open.

## Source and evidence authority

- Revision: `ad78f6e2ac331baee91cb1cd273bd9c11c504b53`, with the implemented dirty checkout.
- Native BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
- Unchanged resource profile: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Module catalog: `9DF4C3D9FFDB2147077D5C7C2F40B26A05170E0E4A1F0449F500D39E4118DBB7`.
- Validation catalog: `8FC7E81C86D3C883F9456421346C68C44A630EA4424AF22649C5A63CCAAE445C`.

`Saved/V013/p9/final-index.json` is the machine-readable final inventory. Its
selected native reports come only from `selected-windows.json` and
`selected-android.json`: 30 native selections and two fixture inventories, followed
by six top-level workload reports containing four production and four lifecycle
application observations, plus measurements and quickstart. Partial/superseded
directories are excluded explicitly.

The reconciliation checks original report/artifact hashes, actual compiler includes,
public compile-contract artifacts, cooked inputs, build receipts/toolchains,
production binaries/APKs/manifests/logs, and migration checker/codec bindings.
Per-report `artifact-snapshot.json` binds archived bytes to the original path,
expected hash, report hash and source fingerprint. A later relink cannot substitute
different bytes. The index also binds the selection inventories and measurement CSVs.
The current quickstart is byte-identical to its executed guide snapshot; all 83
original project Content/Config/metadata files remain unchanged by that execution.

| Key | Current receipt and scope |
|---|---|
| W | [Windows](native-windows.md): 18 selections; both projects, all three profiles, Debug/Release/Automation; 800/800 Debug/Automation and 778/778 Release each |
| A | [Android](native-android.md): 12 selections; both projects/all profiles/Debug+Release; 727/727 each, arm64 execution and actual APK inspection |
| F | Selected Windows/Android Fixtures reports: 18/18 checks each; actual host migration/cooker/closure and boundary workflows, independent wire oracle and legacy compatibility |
| P | [Production](production.md): four real application observations, 120 cycles/12 Worlds/81 historical tuples each, actual held packets/fences/uploads and exact trim |
| L | [Lifecycle](lifecycle.md): four separate same-process observations; preparation/play surface reloads, actual reset, expired access and two checked shutdowns each |
| M | [Measurements](performance-memory.md): 20 timing rows, 108 counter rows; exact named high-water versus sampled semantics |
| Q | [Executed quickstart](quickstart.md): both isolated starter/empty/checker/migration workflows and three registered native examples |
| C | [Named native cases](native-cases.md): 134 distinct current declarations matched to actual passing logs for both projects; runtime cases on Windows/MuMu, host-tool cases on Windows |

F's source-format/cooker/migration observations execute in host tools, including
when selected by the Android fixture inventory. They are not attributed to native
Android source parsing. Actual APKs and native/runtime observations are in A/P/L.

## Eighteen oracles

Every source family below has its exact executed case names and source links in C;
`Saved/V013/p9/coverage-cases.json` retains each observed log path. W/A provide the
full matrix, while the applicable real GPU/lifecycle/host observations are explicit.

| Oracle | Concrete executed coverage and source owner | Final evidence | Result |
|---|---|---|---|
| V01 | Both project `LevelStartupTests`: sole-Level starter without World/Common, saved selection and empty roots; L4 `LevelStartupTests`: empty main without fabricated camera | W, A, C, Q | Passed |
| V02 | `SourceSchemaTests`: exact separate INI keys, duplicate/unknown/missing/nonportable selections and schema-3 conflicts; `LevelSourceRecoveryTests`: excluded default before reads; both real project startup suites | W, A, F, C, Q | Passed |
| V03 | `PlayLevelManagerContractTests`: all members, receipts/output errors and both issuers; ordinary `GameFrameworkPublicContractCompile.cpp` instantiates all members for both bases | W, A, C, Q; activity table below | Passed |
| V04 | `PlayLevelManagerAccessTests`: exact epochs, outer issuer/self-removal, visitor ceiling, own-only candidate, cleanup/reset; `PlayLevelAccessTests`: generation/thread/phase and terminal reserve | W, A, C, L | Passed |
| V05 | `LevelOpenTests`: replace all Levels, same-main restart/session history; `PlayLevelOpenFailureTests`: fresh identities/session state; both project direct travel/initial-additive-as-main cases | W, A, C, P | Passed |
| V06 | `LevelOpenTests`/`LevelSourceRecoveryTests`: preflight preservation, post-close worldless failure, unsafe drain/retry; manager worldless recovery; direct replacement fault hook census | W, A, C, L | Passed |
| V07 | `DynamicLevelAdmissionTests`: 16 accepted/17th rejected before preparation, >16 successful/failed/cancelled assets, exact mapping, acknowledgement, no retry/rebinding and fairness | W, A, C, P | Passed |
| V08 | `PlayLevelLifecycleTests`: target authored/pending dynamic members end once, peers/time survive; dynamic native-index/admission-index mapping and reverse admission close | W, A, C, P | Passed |
| V09 | `PlayLevelStartupTests`: atomic all-required Ready, four-population reservation and rollback; `LevelContentSessionTests`: direct initial set/no recursive opening; host local-viewpoint/cycle/schema negatives | W, A, F, C | Passed |
| V10 | `LevelPreloadTests`: zero population, retained config/history, minimum Active, cancellation/four owners; `LevelContentSessionTests`: real constructor-only codec and held-byte acknowledgement; both issuer manager matrix | W, A, C, P, Q | Passed |
| V11 | `PlayLevelVisibilityTests`: member flags, viewpoint, lifecycle and updates survive; both real applications observe 60 hidden/60 shown updates and native draw counts 3/5 | W, A, C, P | Passed |
| V12 | `ContentOperationHistoryTests`/`LevelRequestTests`: shared 64 records, reject 65th, eviction independent of preparation, operation kind/asset/cancellation, terminal history across World reset; candidate/fairness tests | W, A, C; activity table below | Passed |
| V13 | `DocumentCodecTests`: exact v1/v2 DEPS, DVAL golden scalars, charged scratch/native unwind, codec/version/forged views; `SourceSchemaTests` and Asset `WorldLevelEnvelopeTests`; independent wire oracle | W, A, F, C | Passed |
| V14 | Host `AuthoringOperationsTests`: structural no-write plans, distinct entries/shared Common preservation, stale/missing receipt/input/checker rejection, partial resume/rollback/edit protection; both actual project integration workflows | W, F, C, Q; preserved [source migration history](migration.md) | Passed |
| V15 | Asset catalog typed edges without residency, exact envelope/dependency vectors; independent equal-cook/failed-publication/closure fixtures with never-loaded targets; both actual codec checkers and APK families | W, A, F, C, Q, P | Passed |
| V16 | `LevelBudgetTests`/`LevelPacketLifetimeTests`: exact caps/one-byte excess, four charged owners, lower generation pins; four real mixed workloads observe two main/two additive assets, 120 cycles, 81 tuples and exact final set | W, A, C, P, M | Passed |
| V17 | Source-recovery surface/reset tests and production arena negative-probe test; four actual captures each show two preparation reloads, one playing reload, fresh session/player/World, old manager Cancelled/token NotFound, checked shutdowns 1+2 | W, A, C, L, M | Passed |
| V18 | Root/provider contract tests: real factory lease forwarding/releaseReady/cancellation/unwind, explicit old World-root behavior; all Legacy/PlayObjects selections, v1 recook fixtures, ordinary header/private/parser/native/L3/global-manager negatives | W, A, F, C, Q | Passed |

## Six activities and issuer/history audit

Both `PlayGame` and `PlayObject` return the same `PlayLevelManager` through
`GetLevelManager()`. The ordinary public example instantiates the full surface for
both bases without native/Host/parser includes. Runtime verification is the actual
`for(bool object:{false,true})` exercise in
[PlayLevelManagerContractTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayLevelManagerContractTests.cpp),
observed in all four representative W/A logs recorded by C.

| Activity | Actual runtime observation for each issuer |
|---|---|
| Open | Accepted token reaches Succeeded after same-main fresh-World replacement; expired prior borrow rejects |
| Additive load | Accepted load reaches Active; preload joins the stronger load token; persistent load is AlreadyAtTarget |
| Preload | Loaded data has no live Level/population/hooks; discard and re-preload/activation work; Active is never downgraded |
| Unload | Additive removal reaches Unloaded; Loaded-data discard has zero hooks; persistent unload rejects |
| Lookup/status | Persistent/GetLevel/LevelStatus resolve the qualified actual population; Loaded has no instance; invalid requests preserve copied outputs |
| Request observation | Accepted is distinct from completion; kind/target/state are copied; the old successful load token still reports Succeeded after travel |

`ExerciseAll` explicitly observes `p.load` after `p.opened` succeeds, through a
new callback's manager, for both issuer choices. L4
[ContentOperationHistoryTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/ContentOperationHistoryTests.cpp)
independently covers membership reset, eviction/session expiry and retained owners.
Cleanup/candidate/worldless permissions are tested separately; the ordinary compile
example's silent successful exit verifies its lifecycle counters but is not used as
proof that it executes every operation.

## Twenty-four functional requirements

| Requirement | Observed behavior | Oracles | Current receipts |
|---|---|---|---|
| FR-001 | Standalone root; zero required World/extra Common; explicit migration | V01, V14 | C, F, Q |
| FR-002 | Engine-owned World/persistent root, including empty | V01, V05 | W, A, C, Q |
| FR-003 | Strict startup selection, no fallback, safe inspect/recovery | V02, V06 | W, A, F, C, Q |
| FR-004 | Same manager/getter/semantics for both bases and issuer restrictions | V03, V04 | W, A, C, Q |
| FR-005 | All six activities and distinct operation metadata | V03, V07, V10, V12 | W, A, C, P; activity table |
| FR-006 | Complete old-World replacement drains active/prepared/retiring obligations | V05, V08, V16 | W, A, C, P |
| FR-007 | Same-main/additive-as-main creates fresh identities | V05 | W, A, C, P |
| FR-008 | Preflight before close; no post-close rollback claim | V06 | W, A, C |
| FR-009 | Bounded queued/running/terminal receipts | V03, V12 | W, A, C |
| FR-010 | Included undeclared stream; survivor identity preserved | V07, V15 | W, A, C, F, P |
| FR-011 | One instance/asset, coalescence and acknowledgement before reuse | V07, V12 | W, A, C |
| FR-012 | Exact target/dynamic cleanup; persistent unload rejects | V08 | W, A, C, P |
| FR-013 | Main-only settings/viewpoint/initial set, atomic publication | V09, V13 | W, A, C, F |
| FR-014 | Data-only retained preparation; minimum Active/no downgrade | V10, V16 | W, A, C, P |
| FR-015 | Hide/show preserves flags/updates/lifecycle | V11 | W, A, C, P |
| FR-016 | Exact invocation/issuer/candidate lifetime; no replacement authority | V04, V18 | W, A, C, F, L |
| FR-017 | Safe worldless observation/open, stream rejection | V06 | W, A, C |
| FR-018 | Staged candidates, supersession/cancellation, latched faults/retry | V06, V08, V12 | W, A, C |
| FR-019 | Certified owner release; exact lower pins/fences survive removal | V08, V16, V17 | W, A, C, P, L |
| FR-020 | Reproducible complete packages; runtime has no source import | V13, V15 | W, A, C, F, Q |
| FR-021 | Guarded identity-preserving migration and legacy behavior | V14, V18 | W, A, C, F, Q; migration history |
| FR-022 | Aggregate population/plan/history/memory/render bounds unchanged | V07, V10, V12, V13, V16 | W, A, C, P, M |
| FR-023 | Both independent projects replace/stream real populations | V01, V05, V07, V14, V16 | W, A, C, F, P, Q |
| FR-024 | Qualified action/outcome/failure diagnostics; surface versus session reset | V12, V17 | W, A, C, P, L, M |

Every row is Passed within the stated target scope.

## Twenty-three scenarios

| Scenario | Current observed leg | Oracles / receipts | Result |
|---|---|---|---|
| US1-S1 | Both sole-Level starters and production Level-root startup, no wrapper/Common requirement | V01; C, Q, P | Passed |
| US1-S2 | Valid empty main publishes zero fabricated content/viewpoint | V01, V13; W, A, C, Q | Passed |
| US1-S3 | Missing/excluded/invalid codec startup and strict no-fallback recovery | V02, V06, V13; W, A, C, F | Passed |
| US1-S4 | New included root selected through copied INI alone; both project actual saved-selection native cases | V02; W, A, C, Q | Passed |
| US2-S1 | Same ordinary getter/type and runtime operation routes from both contexts | V03; W, A, C, Q | Passed |
| US2-S2 | Receipt acceptance versus completion, copied state/kind/target and shared bounded history | V03, V12; W, A, C | Passed |
| US2-S3 | Expired exact epoch/session/World/Level/object; cleanup/visitor/candidate ceiling | V04; W, A, C, L | Passed |
| US2-S4 | Worldless game inspects failure and explicitly opens; stream operations reject | V06; W, A, C | Passed |
| US3-S1 | A+B+C replacement closes old members; new World; session game survives | V05; W, A, C, P | Passed |
| US3-S2 | Same-main restart and additive-as-main both fresh | V05; W, A, C, P | Passed |
| US3-S3 | Invalid destination keeps old publication; failed revision/history never auto-retries | V06, V12; W, A, C | Passed |
| US3-S4 | Post-close hooks fail atomically, safe worldless recovery; retained unsafe drain blocks | V06; W, A, C | Passed |
| US4-S1 | Included undeclared B streams into A; current World/time/peers survive | V07; W, A, C, P | Passed |
| US4-S2 | Target authored/pending dynamic members end once; peers and views survive | V08; W, A, C, P | Passed |
| US4-S3 | Persistent unload rejects; repeated load coalesces; mapping/generation reuse is safe | V07, V08; W, A, C | Passed |
| US4-S4 | Streaming ignores B's opening/viewpoint/initial set; strict schema and atomic required startup | V09, V13; W, A, C, F | Passed |
| US5-S1 | Loaded has no live population/hooks; retained codec activates once; discard acknowledges | V10; W, A, C, P | Passed |
| US5-S2 | Minimum preload joins Active intent; unload/cancel cannot be reversed, history independent | V10, V12; W, A, C, P | Passed |
| US5-S3 | Hide/show preserves member flags/updates/hooks/viewpoint; real native draw census | V11; W, A, C, P | Passed |
| US6-S1 | Both guarded isolated migration workflows and preserved actual source-migration receipts | V14; W, F, C, Q; migration history | Passed |
| US6-S2 | Exact deterministic Level-root closure/manual targets, rejected publication preservation, real checkers/APKs | V15; W, A, F, Q | Passed |
| US6-S3 | Real mixed-cycle packet/fence/upload/trim plus preparation/play reload, native reset and checked shutdown | V16, V17; W, A, C, P, L, M | Passed |
| US6-S4 | Full old-profile matrix, explicit World-root/v1 compatibility and recook/boundary fixtures | V18; W, A, C, F, Q | Passed |

## Six measured outcomes

| Outcome | Current acceptance | Result |
|---|---|---|
| SC-001 | V01/V02: both sole-Level/empty roots, no required wrappers/extra Common, INI-only selection after authoring | Passed |
| SC-002 | V03/V04/V06/V12: six activities, both issuers, terminal history after travel, forbidden access/worldless cases | Passed |
| SC-003 | V05/V07/V08/V16: each real project/platform runs 120 cycles, >=2 main/2 additive assets and 81 historical tuples with exact survivors/trim | Passed |
| SC-004 | All 18 oracle and 23 scenario rows above; current Windows/MuMu runtime, host-only authoring and real GPU/lifecycle observations kept distinct | Passed |
| SC-005 | V15: independent wire/closure oracle, equal unchanged cooks, selected manual targets, previous package preserved on failure | Passed |
| SC-006 | V14/V18: preserved two-project explicit source migrations, freshly executed guarded isolated migrations, complete legacy matrix and current hash reconciliation | Passed |

## History and limits

The [Phase 7 migration record](migration.md) remains the authority for the earlier
explicit shipped-source changes. Final fixtures/quickstart execute both workflows
in new isolated trees with real checkers and recovery negatives; they do not replay
committed journals or delete old source Worlds. Current shipped inputs are bound by
the frozen source/cooked input hashes and the unchanged-original-files check.

Early `final/` was stopped for a timing diagnostic guard correction. `final-v2/`
passed Windows and Android native tests but failed the APK source-guard inspection;
the explicit Android Debug guard was corrected and the entire frozen-source matrix
rerun as `final-v3/`. An interrupted v3 run resumed without source changes. Three
Legacy Sandbox launcher hashes drifted after a later combined-project relink;
only those three cells were rerun, while still-matching reports were archived
byte-for-byte. Original partial/failed reports remain historical, never relabelled.
Quickstart attempts exposed missing RepositoryRoot, an incorrect empty-closure
helper expectation and a silent successful public-contract host; guide/helper fixes
were rerun to completion without changing native build inputs.

MuMu is serial `127.0.0.1:16768`, ADB server 5061, ASUS_AI2201_A/API 35, reported
ABIs `x86_64,arm64-v8a,x86`, kernel `aarch64`, bridge `libnb.so`. Arm64 execution
through that emulator bridge is the observed Android target. Physical hardware,
OS TERM/INIT, total-process heap, thermal/FPS/hitch guarantees and out-of-scope
seamless/network/spatial streaming are not acceptance claims. All mandatory legs
for the agreed Windows/MuMu scope are observed.
