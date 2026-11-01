# Tasks: Architecture remediation for PC and Android

**Input**: [spec](spec.md), [plan](plan.md), [research](research.md), [data model](data-model.md), [contracts](contracts/remediation-contracts.md), [matrix](validation-matrix.md), [quickstart](quickstart.md).

**Status**: P1 and selected-profile P2 complete, T001-T102 checked with matching contribution/final evidence. ADR0021-0023 Accepted. MuMu accommodation approved. Physical thermal/battery and successful TSan remain unmeasured, not Passed. See closure.md and p2-acceptance.md.

**Tests**: Mandatory under FR-004 and Constitution VI. Every regression is demonstrated failing first. Each common/public/foundation sequence ends with native Android compilation and Windows build/test; device closure uses the requester-authorized MuMu exception recorded in validation-matrix.md for this run; emulator results are never labeled physical native evidence. Proposed paths below are files to create during implementation, not tools claimed to exist now.

**Format**: `[TaskID] [P?] [USn?] description with path`. `[P]` means disjoint files after stated prerequisites, not permission to bypass an approval gate or to run concurrent changes in shared generators. Never combine World storage, extraction and backend changes in one task.

**Buildable test-first slices**: tests against existing APIs can fail at runtime before the fix. Tests naming future API types begin as data/dormant fixture inputs outside compiled targets; register their positive/negative consumers atomically when the API is introduced, then demonstrate the intended behavior failure before its implementation. Missing types never count as a successful negative compile check. Every interface-introduction task wires its fixtures into both native inventories; no dormant fixture can satisfy story acceptance.

**Merge policy**: every source/API/lifecycle slice co-lands its owning tests and contract docs under [contribution-policy.md](contribution-policy.md). T017/T029/T041/T056/T081/T100 audit already co-landed documentation; they never defer the first update to a later PR.

**Path conventions**: an abbreviated owning-module path such as `Asset/Private/`, `RenderCore/README.md` or `World/Tests/` expands under `Engine/Source/Runtime/`. `Launcher/Private/` expands under `Engine/Source/Programs/`; project and repository-tool paths are written from root. Brace notation enumerates actual files/directories to change, not a new filesystem layout.

## Phase 1 Setup

- [X] T001 Capture revision/dirty fingerprint, toolchains, pin, current target/suite inventory and known pre-fix failures in `Saved/Validation/010-baseline/`; use the existing commands from `specs/010-architecture-remediation/quickstart.md` and retain 268 historical cases only as baseline, not a future fixed count.
- [X] T002 Record authorized Android ABI/API/GPU (MuMu per requester override), reference PC and selected profile/hash/headroom in `specs/010-architecture-remediation/validation-matrix.md` using `p1-resource-budgets.md`; these P1 queue/CPU/GPU/retirement/upload caps precede T062/T067/T069. Hardware absence leaves device acceptance pending; full FPS/thermal tuning remains T085.

## Phase 2 Foundational planning checks

- [X] T003 Reproduce R01/R02/R03/R12 and both checker negative controls from `Docs/Architecture/Reviews/2026-10-31-aaa-architecture-review.md` using durable owning test locations; record expected failures without changing existing correct expectations.
- [X] T004 Reconcile source evidence in `specs/009-input-path/closure.md`, its `research.md` and the review: current AndroidInput uses touchscreen-or-mouse, while event/contact/baseline limitations remain; preserve unperformed device legs as deferred.

## Phase 3 US1 Trustworthy verification P1

Goal: real source/package/graph coverage; independent acceptance is valid and invalid fixtures plus complete native test inventory. Tasks T005–T008 are compatible repairs; T009 approval is recorded. Catalog/protocol source migration still requires its resolver/consumer tests.

- [X] T005 [US1] Add stale-source/shader-case regression fixtures in `Tests/Integration/android-package-validation.ps1` that exercise current renderer ownership rather than the deleted TriangleRenderer path.
- [X] T006 [US1] Repair actual source composition inspection in `Tests/Integration/android-package-validation.ps1`; retain exact shader-case, package entry, diagnostic and native-type checks and run self-tests/Debug/Release APK inspection.
- [X] T007 [US1] Add negated-trailing-comment and genuine-ban fixtures under `Tests/Architecture/fixtures/world-vocabulary/`; prove code declaration fails while documentation ban statements pass.
- [X] T008 [US1] Fix comment/code handling in `Tests/Architecture/verify-world-vocabulary.ps1` without weakening accepted vocabulary rules; run all fixture/production roots.
- [x] T009 [US1] Verify and record the existing2026-10-31 acceptance/evidence of `Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md` and index/lineage; completed by this documentation sync, without claiming T010–T018 implemented.
- [X] T010 [US1] Implement the catalog, one `Scripts/Build/ResolveJetEngineBuildGraph.ps1` resolver and schema/compatibility fixtures per `specs/010-architecture-remediation/manifest-consumers.md`; route graph-consuming checkers through it before either manifest loses Projects and fail on empty/missing expected modules/suites.
- [X] T011 [US1] Atomically migrate Windows generator and every Windows/shared checker consumer listed in `specs/010-architecture-remediation/manifest-consumers.md`; update owning docs, preserve Android-toolchain isolation and compare normalized source/edge/test inventories before dropping old lists.
- [X] T012 [US1] Atomically migrate Android generator, `Scripts/Build/Android/BuildJetEngineAndroid.ps1`, prerequisite/shader tools, `Tests/Integration/android-core-math.ps1`, `android-world-tests.ps1` and raw-manifest fixture producers to the shared resolver; exercise indirect stage/package/output consumers and preserve all NativeExecutable targets.
- [X] T013 [US1] Add repo-shaped include/cycle/new-module/empty-graph/missing-native-target and extraction-capability fixtures under `Tests/Architecture/fixtures/module-dependencies/`; implement `verify-module-dependencies.ps1` and prove actual foundation/shipping/test checks visit their expected resolved inventories.
- [X] T014 [US1] Add `Tests/Validation/JetEngineValidation.psd1`, schema1 evidence contract and `Tests/Validation/run-validation.ps1`; test missing suite, wrong artifact/revision, Deferred/Inconclusive and declared NotApplicable handling.
- [X] T015 [US1] Declare missing Android pure host/input/runtime/headless test targets in `Scripts/Build/JetEngineModules.psd1` with platform overlays; exclude shipping linkage and preserve common test cases/configuration applicability.
- [X] T016 [US1] Add `Tests/Integration/android-runtime-contracts.ps1` using existing native math/World execution patterns; stage/run target binaries on explicitly selected native ARM64 and record per-suite/artifact evidence.
- [X] T017 [US1] Audit the already synchronized accepted ownership/docs against implemented catalog behavior in `README.md`, `Docs/Architecture/01-architecture-overview.md`, `02-module-map.md`, `03-dependency-rules.md`, `09-runtime-layers.md` and owning READMEs; each earlier source cutover co-lands its own contract update, with World:Object stage3 still deferred.
- [X] T018 [US1] Run host fixtures, all applicable native suites, package inspection and new ARM64 harness via `Tests/Validation/run-validation.ps1`; validate commands/inventory in `Tests/README.md` and record US1 outcome in `Saved/Validation/`.

## Phase 4 US2 Session safety P1

Goal: GPU order and finite state; independent tests use fakes/numeric cases, then real graphics on both platforms. T019–T023 may start after baseline independently of catalog implementation; T024 design approval is recorded, and tests/cutover still gate public numeric changes.

- [X] T019 [US2] Add an in-flight submit→resize and wait-failure regression to `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp`; assert no pipeline destruction before confirmed completion.
- [X] T020 [US2] Repair wait-before-renderer-unload in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` with the relevant owning lifecycle docs in the same contribution; failed wait must not mark resources safe to release and zero-extent/shutdown order remains valid.
- [X] T021 [US2] Run Windows lifecycle/backlog and Android surface tests in `Tests/Integration/render-surface-reload.ps1` and `android-surface-resume.ps1`; record native validation availability and real recreation evidence.
- [X] T022 [US2] Add cross-table duplicate-registration/unchanged-identity regressions in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp`.
- [X] T023 [US2] Reject an already-owned/registered instance without identity mutation in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`; validate both native compilers and owning suites before the separate domain migration.
- [x] T024 [US2] Verify and record existing2026-10-31 acceptance of `Docs/Architecture/Decisions/0018-reject-invalid-runtime-time-and-view-values.md` and the follow-up NV1 clarification; no public API implementation is checked off here.
- [X] T025 [P] [US2] Add NaN/Infinity/scaled-overflow/state-unchanged tests in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` after T024.
- [X] T026 [US2] Implement result-returning dilation/scaled-time prevalidation in `Engine/Source/Runtime/EngineRuntime/{Public/EngineRuntime.h,Private/EngineRuntime.cpp}` and migrate setter callers, preserving finite-negative clamp behavior.
- [X] T027 [US2] Implement `contracts/numerical-validation.md` NV1 oracles/tests and result API in `Engine/Source/Runtime/RenderCore/{Public/ViewMatrices.h,Private/ViewMatrices.cpp,Tests/ViewMatrixConventionTests.cpp}`; atomically migrate EngineRuntime consumers, docs and both compiler inventories, with no identity-on-error fallback.
- [X] T028 [US2] Verify public headers/consumers and valid SSE/NEON reverse-Z/scale cases through `Tests/Validation/run-validation.ps1`; execute new native cases on ARM64 in Debug/Release.
- [X] T029 [US2] Audit the numeric/GPU documentation already co-landed by T020/T026/T027 in `Engine/Source/Runtime/EngineRuntime/README.md` and `RenderCore/README.md`; verify no-partial-frame rejection, finite-negative clamp and NV1 skip semantics.
- [X] T030 [US2] Close US2 only after real PC/Android finite-view and GPU lifecycle checks match the ledger in `specs/010-architecture-remediation/validation-matrix.md`; leave unavailable/inconclusive legs unchecked.

## Phase 5 US3 Object authority and identity P1

Goal: no game apply authority or foreign alias; independent acceptance is targeted compile/runtime tests and close/reset on both platforms.

- [x] T031 [US3] Verify and record existing2026-10-31 acceptance of `Docs/Architecture/Decisions/0012-restrict-object-mutation-authority.md` and `0013-scope-object-identities-to-registry-domains.md` with metadata/lineage synchronized; dependent source and native/device tests remain pending.
- [X] T032 [US3] Author dormant positive/negative API fixture inputs under `Engine/Source/Runtime/ObjectRuntime/Tests/Contracts/` for restricted clients, forbidden control and valid close access; keep future-type fixtures outside compiled targets until T034, and never count missing-type errors as successful negative tests.
- [X] T033 [US3] Add store owner-control primitives and restricted-access types in `Engine/Source/Runtime/ObjectRuntime/{Public,Private}/` according to0012, preserving existing caller compilation until the atomic T034 cutover; no EngineRuntime includes/friends or new unrestricted compatibility accessor.
- [X] T034 [US3] Atomically migrate `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h`, `EngineRuntime.h`, runtime sequencing, owning/headless fixtures and Sandbox callbacks to restricted/expiring close access; remove unrestricted session exposure and register/execute T032 positive and intended-negative consumers on both compilers in this buildable cutover.
- [X] T035 [US3] Add expired-copy, foreign-store and wrong-thread capability scenarios to `Engine/Source/Runtime/EngineRuntime/Tests/ObjectShutdownTests.cpp`, covering normal transition, failed startup and shutdown.
- [X] T036 [US3] Reject create/register before factory invocation during apply/close/shutdown in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`; migrate destructor-spawn expectations to rejection tests and retain same-flush existing-object chains.
- [X] T037 [US3] Add pre-fix cross-table/recreation regressions using existing APIs in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectIdTests.cpp` and `ObjectLifetimeTests.cpp`; stage new domain-layout/exhaustion fixture inputs outside compiled targets until T038 and do not reset production issuance state.
- [X] T038 [US3] Migrate `ObjectId.h`, bindings and table resolution in `Engine/Source/Runtime/ObjectRuntime/{Public,Private}/` to0013 domain/index/generation; update equality/hash/diagnostic consumers and register/execute T037 future-layout/exhaustion fixtures in the same buildable slice.
- [X] T039 [US3] Add external-registration teardown diagnostics/tests in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp` and owner shutdown paths; reject duplicates before side effects and verify zero live/registration counts.
- [X] T040 [US3] Prove `Engine/Source/Runtime/World/Public/EntityId.h` and World storage remain unchanged; update compile guards for16-byte ObjectId only and explicitly defer World:Object stage3.
- [X] T041 [US3] Audit co-landed access/identity/close docs in `ObjectRuntime/README.md`, `EngineRuntime/README.md`, `Docs/Architecture/04-runtime-lifecycle.md`, `08-core-lifecycle-design.md` and `09-runtime-layers.md`; T034/T036/T038 must include their relevant docs before merge.
- [X] T042 [US3] Run common object/runtime/compile contracts with Windows Debug/Release/Automation and Android Debug/Release using `Tests/Validation/run-validation.ps1`; use T016 for real native ARM64 execution.
- [X] T043 [US3] Run production session reset/World transition/surface-interruption paths on PC/Android and record no stale identity/illegal apply in `Saved/Validation/`; close US3 only with all required evidence.

## Phase 6 US4 Production input parity P1

Goal: actual native event source, commitment and consumer; acceptance combines common cases with requester-selected Windows/MuMu production evidence.

- [X] T044 [US4] Record no-fork native acquisition feasibility/provenance in research.md and accepted ADR0019: original upstream public IApp entry, public native-app-glue callbacks and Windows subclass API; retain historical rejected fork results separately.
- [X] T045 [US4] Record the existing 2026-10-31 acceptance of ADR0014 and the subsequent explicit NativeInputAdapter acceptance in ADR0019/0020; no repeated design approval is pending.
- [X] T046 [US4] Restore unmodified upstream7443530 pin and remove fork/bundle metadata under accepted ADR0019; revalidate gateway/native/callback teardown/reset and host lifecycle regressions with the new native adapter.
- [X] T047 [US4] Add common ordered-event/contact/overflow/baseline cases in `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp` with source-independent fixtures that both native targets execute.
- [X] T048 [US4] Add engine-owned event/batch/contact snapshot values in `Engine/Source/Runtime/Application/Public/` and migrate their compile consumers under0014; no native identifiers/types leak.
- [X] T049 [US4] Implement normalization/epoch/overflow rules in `Launcher/Private/FoundationHost/InputSampleAssembler.h`; retain no-allocation bounded collection after initialization and distinguish contact from mouse.
- [X] T050 [US4] Implement and validate NativeInputAdapter private Windows subclass/Android callback chaining, bounded drain/rebaseline and teardown in FoundationHost; retain no unload-driven gameplay tick and reject stale epochs.
- [X] T051 [US4] Migrate immutable event/snapshot commitment and readers in `EngineRuntime/Private/EngineRuntime.cpp`, `EngineRuntime/Public/IGameInstance.h` and `EngineRuntime/Tests/InputCommitTests.cpp`; keep input tick separate from presentation.
- [X] T052 [US4] Migrate actual touch/mouse viewpoint rules in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp` and its steering tests; no platform/game mapping enters Application or host.
- [X] T053 [US4] Revalidate no-fork production-source trace/negative-control scenarios in `Tests/Integration/` correlating actual source, translated batch, commitment and consumer effect; a synthetic producer cannot satisfy this leg.
- [X] T054 [US4] Rerun the common ten-contact native input scenarios via `Tests/Integration/android-runtime-contracts.ps1` and Windows inventory, including collapsed edges, two contacts, stale epochs, capacity overflow and paused ticks.
- [X] T055 [US4] Execute real PC focus/key-up/short-click and Android touch Cancel/lift/recontact/two-contact/Home/surface scenarios, then record exact artifact-bound observations in `Saved/Validation/`.
- [X] T056 [US4] Audit the input contract/docs already co-landed with producer/API cutovers in `Application/README.md`, `EngineRuntime/README.md`, quickstarts and `specs/009-input-path/closure.md`; close US4 only when actual producer and requester-selected Windows/MuMu rows pass.

## Phase 7 US5 Real content P1

Goal: two game consumers, cooked content, safe residency and no128-item population cap. Typed decoder helpers precede generic service extraction; no job system/render-thread rollout is smuggled into this phase.

- [x] T057 [US5] Record the accepted `.specify/memory/proposals/0001-cooked-content-byte-source.md` in authoritative Constitution4.0.0 with approval/evidence/version/history; completed by this governance sync, without new adapter/fixture implementation.
- [x] T058 [US5] Record existing2026-10-31 acceptance of `Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md` and `0016-versioned-cooked-assets-and-async-residency.md`, after the authoritative T057 amendment record; source/native/device obligations remain unchecked.
- [X] T059 [US5] Verify synchronized authority/module docs and implement the exact new byte-adapter negative/positive boundary fixtures in `Tests/Architecture/verify-foundation-boundary.ps1` and fixtures; pass this executable checkpoint before T061/T062 capability code. Documentation acceptance does not satisfy fixture execution.
- [X] T060 [US5] Add schema/valid/corrupt/version/kind/hash/bounds fixtures under `Engine/Source/Runtime/Asset/Tests/` and authored `Tests/Content/GenerateCookedFixtures.ps1`; generate deterministic v1 bytes into ignored outputs from distinct project source fixtures so T063/T064 have executable input before AssetCooker exists.
- [X] T061 [US5] Implement concrete AssetId/ContentKey/v1 validation and byte-source interface under `Engine/Source/Runtime/Asset/{Public,Private}/`; wire Asset/format-test targets in `Scripts/Build/JetEngineModules.psd1` for both platforms, without a general registry/cache yet.
- [X] T062 [US5] After T002 caps and T059 fixtures, implement approved read-only bytes in `Launcher/Private/FoundationHost/` and stored-fixture staging under `Scripts/Build/{Windows,Android}/`; enforce queue/chunk/reservation caps, typed saturation behavior and worker acknowledgement on cancel, proving stream/thread safety before worker enablement.
- [X] T063 [US5] Add project descriptor/content selection and typed-load consumer to `Projects/Sandbox/`; implement minimal project-selected generated composition and catalog/generator wiring in `Scripts/Build/` now, before T064, while retaining the legacy default path only until final T076 cleanup.
- [X] T064 [US5] Add real independently buildable `Projects/ContentValidation/` and both-platform catalog targets, consuming distinct T060 generated typed content through T062/T063 plumbing and scene open/close behavior; no test double substitutes for this consumer.
- [X] T065 [US5] Add invalid binding/layout and delayed completion/recording/submission/discard regression cases under `ForgeBackend/Tests/` and `Renderer/Tests/`, including native acquire obligations and ambiguous submit failure.
- [X] T066 [US5] Atomically implement EO1 generic result-code additions in `Engine/Source/Runtime/Core/Public/RuntimeResult.h`, RHI contracts, backend declarations, compiler consumers/tests and Core/RHI docs; preserve existing values/order, return typed Unsupported for new unimplemented capabilities and never fake support.
- [X] T067 [US5] After T002 caps, implement CPU invalidation/recording-use refs/actual-fence retirement in `ForgeBackend/Private/ForgeResourceRegistry.*` and `ForgeGraphicsDevice.cpp`, co-landing contracts/tests; reserve/account uploading/resident/retiring bytes and apply backpressure instead of steady-state WaitIdle.
- [X] T068 [US5] Implement declared binding translation/indexed texture/sampler use in `ForgeBackend/Private/ForgeCommandList.*` and pipeline creation; retain the isolated legacy path until both real layout consumers pass, then remove SceneSrt/semantic guessing during final T076 cleanup.
- [X] T069 [US5] After T063/T064 and EO1, extract common Asset request/demand/CPU payload service and integrate `contracts/asset-session-lifecycle.md` in `EngineRuntime/{Public,Private}`, `WorldContext`, `IGameInstance` and project bootstrap: inject bytes, initialize before OnInit, create/close World scopes, pump validated completions before Tick, cancel/drain rollback/shutdown and retain no World pointer on workers; co-land docs/tests and T002 caps.
- [X] T070 [US5] Implement deterministic cooker CLI/dependency keys in `Engine/Source/Programs/AssetCooker/` with catalog host-tool wiring, replacing fixture generation for production content; host filesystem only, explicit scalar encoding, no runtime importer/compiler or Forge dependency.
- [X] T071 [US5] Integrate generated cooked files/platform shader variants and stored APK entries in `Scripts/Build/{Windows,Android}/` and package validator; inspect both projects/configurations and reject wrong schemas/variants or accidental authored caches.
- [X] T072 [US5] Add RenderCore-owned material/mesh residency and usage records in `Engine/Source/Runtime/RenderCore/{Public,Private,Tests}/`; distinguish CPU Ready from GPU Resident and retain correct-epoch submitted resources.
- [X] T073 [US5] Add opt-in declared content/bindings and upload batching to `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`, validating invalid commands; keep the legacy route buildable/drawing until T075 producers are wired and T076 removes it.
- [X] T074 [US5] Remove the population limit in `RenderCore/Public/RenderScene.h` and `RenderSceneBuilder` with >128-item tests; bound upload batches in Renderer instead of truncating scene contents.
- [X] T075 [US5] Update only render extraction resource records in `World/Private/World.cpp` and runtime snapshot assembly, preserving World storage/parenting in this task; keep render data free of World pointers and game semantics.
- [X] T076 [US5] After T075 and both consumer/layout tests pass, remove legacy selection in `Launcher/Private/LauncherProjectBootstrap.cpp`, built-in geometry/project shaders in `Renderer/Private/SceneRenderer.cpp`, and fixed SceneSrt/semantic translation in `ForgeBackend/Private/`; retain generated composition and prove either game builds against the same engine sources.
- [X] T077 [US5] Test the real EngineRuntime-integrated service at failed OnInit/open, World replacement/close, shutdown and session/device reset in `Asset/Tests/`, `RenderCore/Tests/` and runtime integration; cover EO1 codes, cancellation acknowledgement, scope generations, late IO/upload, each P1 cap and recovery without gameplay delivery into closed scopes.
- [X] T078 [US5] Add profile-hashed queue/current/peak/allocated/resident/retiring/upload counters and tests in `ForgeBackend/Private/` and Asset evidence consumers under `p1-resource-budgets.md`; retiring is a GPU subset, overflow is checked and trace retention is unchanged.
- [X] T079 [US5] Build/test/cook/package both projects in all applicable PC/Android configurations through `Tests/Validation/run-validation.ps1`; verify unchanged asset/dependency recook behavior.
- [X] T080 [US5] Run both real projects on PC/native ARM64 with129-plus visible items, cold/warm load, cancellation, repeated World close, GPU backlog and surface recreation; record visual/lifecycle/resource evidence in `Saved/Validation/`.
- [X] T081 [US5] Audit schema/EO1/NV1/budget/lifecycle docs already co-landed with their source contributions in `Asset/README.md`, `AssetCooker/README.md`, `Renderer/README.md`, project and test READMEs; validate commands/compatibility and close US5 only with matching capped-profile evidence.

## P1 checkpoint before broad P2 implementation

- [X] T082 Reconcile every P1/prerequisite row in `specs/010-architecture-remediation/validation-matrix.md` against source/configuration/artifact/device-matched reports; Deferred/Inconclusive/missing remains open.
- [X] T083 Validate the already-recorded seven ADR acceptances, actual amendment evidence and predecessor lineage against `Docs/Architecture/Decisions/README.md` and `.specify/memory/constitution.md` at P1 closure; this is a verification task, not another approval request.
- [X] T084 Record P1 completion or remaining non-passing legs in `specs/010-architecture-remediation/closure.md`; broad P2 source work T085–T098 starts only after all required P1 rows pass.

## Phase 8 US6 Measured scale and maintenance P2

Goal: measurable data/latency/maintenance improvements; independent acceptance is workload curves, native correctness and sustained device runs. No universal device throughput is assumed.

- [X] T085 [US6] Extend the P1 hardware/admission profile already established in T002 into full PC/Android frame targets, resolutions, sustained thermal intervals and CPU/GPU/whole-process memory budgets in `specs/010-architecture-remediation/validation-matrix.md`; do not postpone or retroactively waive P1 caps.
- [X] T086 [US6] Add reproducible clean/1%-dirty/all-dirty/sparse-high-water/deep/mass-release benchmarks and correctness oracles under `Engine/Source/Runtime/World/Tests/`; collect allocation, memory and p95/p99 baselines.
- [X] T087 [US6] Reuse scratch storage and replace recursive transform walks with bounded iterative traversal in `World/Private/World.cpp`/owning private data; preserve valid hierarchy, dirty propagation and public contracts.
- [X] T088 [US6] Optimize child detach/batch release and active/drawable iteration in `World/{Private,Tests}/` so bulk unload no longer scans all slots per deletion; do not combine this storage task with backend/extraction API changes.
- [X] T089 [US6] Audit World/GPU generation saturation, SIMD initialization and borrow invalidation against `World/Public/EntityId.h`, owning registries and compiler guards; implement invariant-preserving retirement or draft/accept a new ADR first if representation changes.
- [X] T090 [US6] Establish bounded content decode/preparation in `Asset/Private/` and transform/visibility work in `World/Private/` as two actual sequential/private consumers with owner-thread apply; record workload evidence without changing public threading contracts before T091 acceptance.
- [X] T091 [US6] Draft and obtain acceptance of a focused task/access/fixed-step-policy ADR under `Docs/Architecture/Decisions/`, based on T090 consumers; specify read/write sets, cancellation, fences, input tick edges and deterministic guarantees explicitly.
- [X] T092 [US6] Implement only T091's accepted scheduling/access scope in `Engine/Source/Runtime/EngineRuntime/` and the consumer modules named by that ADR, plus `Scripts/Build/JetEngineModules.psd1`; verify single/multi-worker correctness and no late scope completion.
- [X] T093 [US6] Draft and obtain acceptance of a focused frame-publication ADR under `Docs/Architecture/Decisions/`, with packet lease/backpressure, memory bound, views and resource pins before render-thread or multi-frame lifetime changes.
- [X] T094 [US6] Implement the accepted frame packet publication/consumption scope in `EngineRuntime/`, `RenderCore/` and `Renderer/`; stress a slow consumer without overwriting leased data or early retiring resources.
- [X] T095 [US6] Draft and obtain acceptance of a bounded-observability ADR under `Docs/Architecture/Decisions/`, defining retained critical lifecycle evidence, dropped-event counters, shipping sampling and trace backpressure before altering recorder semantics.
- [X] T096 [US6] Implement accepted bounded trace/counter sinks in `Core/Private/RuntimeDiagnostic.cpp` and host evidence consumers; test long sessions preserve memory budgets and required lifecycle acceptance evidence.
- [X] T097 [US6] Generate dependency/status views from `Scripts/Build/JetEngineModules.psd1` and add owner/contract/error/compatibility lint checks in `Tests/Validation/`; draft a separate decision before persistent gameplay type/property schema or plugin ABI changes.
- [X] T098 [US6] Execute approved workload/race/lifecycle/thermal soak matrices on both platforms through `Tests/Validation/run-validation.ps1`; publish curves and remaining limits in `specs/010-architecture-remediation/closure.md`, not an unmeasured AAA label.

## Phase 9 Polish and cross-cutting closure

- [X] T099 Check every R01–R15 and small-contract item against source/tests/accepted decisions in `specs/010-architecture-remediation/closure.md`; an ADR/task/document alone never closes a behavior issue.
- [X] T100 Reconcile `specs/010-architecture-remediation/{spec,plan,tasks,quickstart,validation-matrix}.md` and already co-landed owning docs under `contribution-policy.md`; preserve historical test results and audit prior deferred obligations without deferring any earlier contribution documentation.
- [X] T101 Run the proportional final native/architecture/package/device/performance matrix and generated-output tracking via `Tests/Validation/run-validation.ps1`; inspect `git status --short` for generated/authored separation.
- [X] T102 Publish exact revision/configuration/artifact evidence, unresolved product limits and migration/removal notes in `specs/010-architecture-remediation/closure.md`; leave every unperformed required task unchecked.

## Dependencies and execution order

Setup T001/T002 precedes foundations T003/T004. Story-local source tasks are sequential unless an explicit branch below applies. Six approval-recording tasks are already complete; capability/fixture/device tasks still block their dependent work. No repeated approval is required for the accepted scope. US2 has independent branches: T019→T020→device acceptance T021; duplicate repair T022→T023; and T024→T025–T029. Missing hardware at T021 never blocks the duplicate/numeric branches; T030 awaits all required evidence.

```text
T001–T004 -> US1 repairs T005–T008 -> T009 recorded acceptance -> US1 catalog/inventory T010–T018
T001/T003 -> US2 GPU T019–T021 and independent duplicate guard T022–T023
T024 recorded acceptance -> US2 T025–T030
T031 recorded acceptances -> US3 T032–T043 (uses US1 runner for final matrix)
T044 native acquisition proof + T045/ADR0019 recorded acceptance -> US4 T046–T056
T057 recorded amendment + T058 recorded acceptances -> US5 T059–T081 (requires US1 and US3/US4 scope guards)
US1..US5 all accepted/verified -> T082–T084 -> US6 T085–T098 -> T099–T102
```

P1 caps from T002 precede T062/T067/T069. Asset/session integration is explicitly T069, independent of T075 extraction. The atomic source/tests/docs units are in contribution-policy.md.

US1 can close on baseline APIs and later run new inventories; it does not depend on the later behavior stories. US2 fakes/numeric tests, US3 object tests and US4 pure event tests are independently testable. US5 integration requires scope/cancellation authority from US3 and producer parity from US4; schema/RHI research can begin earlier. T065–T068 can run after0015 acceptance without waiting for byte-source approval, but content acceptance still requires all gates.

## Parallel opportunities

Parallelism is optional and does not imply spawning agents during implementation. After prerequisite acceptance, disjoint test authoring can proceed: US1 package fixtures T005 and vocabulary fixtures T007; US2 numeric T025 and US3 identity tests T037; US4 event fixtures T047 and source feasibility T044; US5 schema fixtures T060 and GPU contract tests T065; US6 World benchmark design T086 and observability proposal T095 after P1. Serialize shared catalog/generator and public API migrations. Never run GPU/device mutating scenarios concurrently on one device.

## Implementation strategy

The smallest useful corrective delivery is T019–T023 plus compatible US1 repairs: GPU teardown ordering, one-registration safety and honest validation. It is not the complete P1 milestone. Deliver each accepted story in buildable slices with failing-before evidence and both native compiler graphs. Obtain Android physical evidence before closing its sequence; continue independent work if unavailable. P1 completion requires US1–US5, including real content. Broad P2 features cannot substitute for unfinished P1 device or governance acceptance.

## P2 independent contribution evidence (2026-11-01)

T086-T090: see [p2-world-measurements.md](p2-world-measurements.md), raw paired
curves and native/compile reports under Saved/Validation/010-p2-world. T085 records engineering timing/memory budgets and selected device/intervals
in validation-matrix.md; achievement of whole-frame/GPU/soak budgets is T098,
not claimed by that profile-definition task. Thermal/battery accommodation is
explicitly proposed and remains a T098 acceptance question. ADR0021/0022/0023 are concrete Proposed drafts;
T091/T093/T095 remain unchecked until explicit acceptance, and their dependent
implementation is not authorized. T098-T102 are not claimed by these CPU tests.

## P2 decision acceptance (2026-11-01)

Requester reply: "Duyệt cả ADR0021–0023". T091/T093/T095 approval gates are
complete. T092/T094/T096 source and native/race/lifecycle acceptance remain open;
no implementation task is completed by approval alone. Earlier pending-approval
notes are historical and superseded by this explicit acceptance.

## Accepted-policy implementation contribution (2026-11-01)

T092/T094/T096 are implemented with native0/1/2-worker, lease/pin, bounded-loss/
rotation/export and30-minute Core-process evidence. T097 catalog views/doc lint
also pass. See [p2-policy-implementation.md](p2-policy-implementation.md) and
Saved/Validation/010-p2-policies. TSan execution remains Inconclusive (MuMu VMA47);
no full-frame/GPU/thermal acceptance is inferred. T098-T102 remain unchecked.
