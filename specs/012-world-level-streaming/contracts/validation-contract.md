# Contract: Validation and Requirement Traceability

- Status: accepted Windows/MuMu scope verified, feature closed 2026-11-05
- Owner: World/Framework/Asset/render, project and native validation owners
- Related: [spec](../spec.md), [quickstart](../quickstart.md), [plan](../plan.md)

All rows below are required verification recipes, not automatic Passed results.
Actual disposition is in [Phase 8 traceability](../evidence/traceability.md), with
same-source native/production receipts and explicit unobserved, out-of-scope
physical/OS-window mechanisms. Use public
contracts/headless doubles at the lowest effective boundary; real IO/GPU/input/
surface evidence is separate. Inject lower limits/counters deterministically to
reach saturation without changing shipping defaults or claiming performance.

## Accepted verification scope (2026-11-05)

The repository owner / task requester clarified: `không cần trên thiết bị vật lý,
tôi nói trên mumu emulator là được`. Android acceptance for this feature is on
the selected MuMu emulator; a physical device is not a closure prerequisite.
Windows verification remains unchanged. The observed real Foundation
RenderTargetChange unload/load, display requalification and identity/callback
checks on MuMu satisfy V20/US5-S4 for this scope. An additional OS ANativeWindow
TERM/INIT event is not a separate gate for this delivery.

Physical hardware and OS TERM/INIT remain unobserved test limitations, never
relabelled Passed. Existing raw receipts retain those observations unchanged.
This clarification changes verification scope only, not runtime behavior,
functional requirements, resource caps or accepted ADR history.

## V - Required oracles

| ID | Scenario and required observation | Acceptance scenarios |
|---|---|---|
| V01 | Create starter source/config pairs without overwrite; start persistent Common + RoomA, RoomB unloaded; one World, visible starter when resources ready. | US1-S1 |
| V02 | Select alternate included World through INI, normal regenerate/package, no authored C++/factory edits; editor preference does not change game startup. | US1-S2 |
| V03 | Missing/duplicate/unknown config keys, excluded root or missing persistent asset fail with setting/path/AssetId; no regeneration/fallback. | US1-S3 |
| V04 | Save/move/duplicate preserves or changes AssetIds/local IDs as specified; moves update referencers; interrupted pair is diagnosed; canonical save order/bytes deterministic. | US1-S4 |
| V05 | Add RoomB to Common/RoomA, preserve World ID/time continuity and existing native/object identities; no repeated World BeginPlay or old Start. | US2-S1 |
| V06 | Unload A including authored/dynamic/Pending/ending members; reverse selective Stop before Release; surviving Common/B IDs/state/views remain. | US2-S2 |
| V07 | Persistent unload rejects without mutation; whole travel closes all populations with every Stop before any Release and persistent last within each pass. | US2-S3 |
| V08 | Additive candidate cannot steal viewpoint/teleport; selected owner's unload clears selection before extraction; absent viewpoint produces defined no-World-draw result. | US2-S4 |
| V09 | Preload/read/cancel/discard performs zero constructors/hooks/draws; Active Preload returns unchanged, joining Load coalesces without downgrade, pending-unload Preload rejects. | US3-S1, US3-S4 |
| V10 | Real codecs validate before constructors; configuration complete at Prepare; entire candidate Pending/no borrow until commit; Ready notification failure rolls back; hook children remain later Pending cohort. | US3-S2, US4-S2 |
| V11 | Level visibility gates draws but preserves per-object settings/update count; hide/show adds no lifecycle; wrong-phase/thread setters reject. | US3-S3 |
| V12 | Corrupt/oversize/version/type/config/dependency/viewpoint content fails preflight with zero constructors; existing publication remains available. | US4-S1 |
| V13 | Inject constructor/setup/Prepare/Start/Ready failures at every position; exact entered/started pairing, no partial publication, original cause and LevelActivationFailed/StartupFailed peer reasons preserved, failed revision does not auto-retry. | US4-S2 |
| V14 | Independent slots retain work; same-target coalesces; load/unload/reload, lower-target cancellation and latest revision; round-robin avoids starvation; cancelled generations never publish. | US4-S3 |
| V15 | Old Level view Cancelled, World lookup Ending then Expired, retained borrow expired, incompatible/foreign ref rejected; B/World views survive; stale generation never resolves replacement. | US4-S4 |
| V16 | Author cleanup error with safe disposition releases/reports locally; native unsafe/throwing cleanup retains all owners and blocks unsafe traversal/apply/replacement; retry does not repeat hooks. | US4-S5 |
| V17 | Shared A/B technical resources plus held packet and incomplete real GPU fence; remove A without breaking B/submission; last-obligation physical free only; epoch/status stamps reject stale observations. | US5-S1 |
| V18 | >=100 cycles with >64 historical tuple combinations from <=64 catalog assets; bounded plans/scopes/metadata, tuple reuse; final trim after real drain retains exact fixture Common set only. | US5-S2 |
| V19 | Repeat cook bytes/keys/timestamps; dependency edits invalidate exact closure; initially unloaded/manual levels and custom asset dependencies included; invalid input publishes no successful partial manifest; multiple technical sets do not clobber outputs and both material shader recipes compile/stage; exact direct DEPS and recursive material/texture closure agree; inspect Windows/APK. | US5-S3 |
| V20 | Actual surface loss/recreation during pending IO/upload/play preserves logical Level/object identity and callbacks, invalidates display until requalified; old profiles retain eager behavior. | US5-S4 |
| V21 | Exact and over-limit cases: 16 slots, 4 required initial/retained plan owners, 64 ops/catalog/tuples, 2 shaders, aggregate object/native/CPU/GPU/IO/packet caps including native codec expansion/scratch/destructors; no reset on mere logical unload. | US5-S2 |
| V22 | Unissued, wrong-thread, expired, wrong-phase, cleanup-ceiling, nested-visitor and candidate-cross-Level access matrix; no reference escapes/ownership pins. | US4-S4, US4-S5 |
| V23 | Safe worldless Preparing/Failed permits session OnFrame status/diagnostics/OpenWorld recovery but no World operations; zero-time/headless advances progress correctly; no window scheduling promise. | US1-S3, US3-S1 |
| V24 | Initial required level fails after earlier Start; all startup populations rollback, every Stop precedes any Release, no World Ready/publication; <=4 initial plans enforced. | US1-S3, US4-S2 |
| V25 | Destination preflight failure preserves old active World; travel/shutdown cancels IO/worker attempts, closes scopes safely, rejects old-World requests, ignores late completions after full reset. | US2-S3, US4-S3 |
| V26 | Provider/source/factory null/throwing failures and resource reservations unwind; ordinary headers compile without native/render roots; no Engine -> Framework or private include edge. | US1-S3, US5-S4 |

## Functional requirement coverage

| Requirement | Oracles |
|---|---|
| FR-001 | V01, V05, V07 |
| FR-002 | V01, V04, V19 |
| FR-003 | V02, V03 |
| FR-004 | V01, V03, V04 |
| FR-005 | V05, V06, V07, V09 |
| FR-006 | V06, V10, V22 |
| FR-007 | V05, V06, V07 |
| FR-008 | V06, V10, V13, V24 |
| FR-009 | V15, V22, V25 |
| FR-010 | V09, V10, V12 |
| FR-011 | V09, V14, V21, V25 |
| FR-012 | V12, V13, V16, V24 |
| FR-013 | V17, V18, V20 |
| FR-014 | V01, V10, V20, V23, V24 |
| FR-015 | V03, V12, V19 |
| FR-016 | V08, V11 |
| FR-017 | V18, V21 |
| FR-018 | V02, V20, V26 |
| FR-019 | V01, V04 |
| FR-020 | V03, V13, V14, V16, V23 |
| FR-021 | V10, V13, V22, V24 |
| FR-022 | V09, V14, V25 |

## Measurable outcome coverage

| Outcome | Required evidence |
|---|---|
| SC-001 | V01, V02, V05, V06 in independent Sandbox and ContentValidation implementations. |
| SC-002 | V15, V17, V18, V21, including exact post-trim retained counts/bytes and >64 tuple history. |
| SC-003 | V01..V26 recipes/headless or native fixtures and explicit unsafe-close disposition. |
| SC-004 | V19 two platform packages with 100% declared closure, hashes and recipe/profile provenance. |
| SC-005 | V05, V07, V20, V26 plus unchanged Legacy/PlayObjects regression runs. |
| SC-006 | V13, V14, V16, V21, V23 timings/current/peak/retiring accounting, bounded event records. |

## Target and evidence integration

The implementation registers native World group/runtime/Framework/SceneFramework/
Asset/Renderer suites and ordinary-header guards in the shared authored module and
validation catalogs. Extend the existing scripts with explicit LevelStreaming
profile, per-project output/staging/APK IDs and receipts; no Legacy fallback.
Windows Debug/Release/Automation and Android arm64 Debug/Release compile/tests
are required. Engine storage, extraction and GPU changes stay separately reviewable.

Every receipt records same-source revision/dirty fingerprint, catalog/profile/
schema hashes, platform/configuration/project/composition and selected device.
Headless tests prove lifecycle; fake fences prove local ordering only. Actual
GPU completion and shared-resource correctness need native rendering evidence.
Emulator/MuMu results stay identified as such. Unobserved physical-device/OS-window
events are not Passed; they are outside this feature's accepted verification scope
and do not block closure. Required MuMu surface/reset/shutdown and real fence
observations still need actual evidence. No hardware/FPS/thermal guarantee is
inferred from install or native compilation.

## Historical documentation-only validation

For this planning workflow: resolve feature 012 through check-prerequisites,
validate local links and FR/SC/US/V identifiers, parse all source examples and
review the wire vectors/limits, audit no unresolved template markers, and confirm
Git changes are restricted to planning metadata/documents. No runtime or tool
implementation/test result is required or claimed by this documentation update.
