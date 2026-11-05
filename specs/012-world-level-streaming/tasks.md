# Tasks: Authored Worlds and Additive Levels

**Feature**: `012-world-level-streaming`  
**Date**: 2026-11-03 | **Branch**: `codex/010-architecture-remediation-p1` (existing checkout)  
**Input**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/validation-contract.md](contracts/validation-contract.md) and the other contracts.  
**Status**: T001–T113 complete, reconciled 2026-11-05 in the owner-approved Windows/MuMu scope.
[Foundation validation](foundation-validation.md) records the prerequisites;
[US1 validation](evidence/us1-startup.md) records saved startup;
[US2 validation](evidence/us2-additive.md) records additive/selective-close,
real project consumers and the same-source Windows/MuMu/profile/fixture results.
[US4 validation](evidence/us4-recovery.md) records failure isolation, bounded
requests, worldless recovery and the same-source Windows/MuMu/fixture audit.
[US3 validation](evidence/us3-preload-visibility.md) records the Phase 7 preload/visibility matrix.
[US5 validation](evidence/us5-resources-packaging.md) records shared resources,
atomic package closure, native/real GPU Windows/MuMu and the source/artifact audit.
[Phase 8 traceability](evidence/traceability.md) records 30 final native selections,
19,626/19,626 case executions, both platform fixtures, four real production cases
and eight preparation/reset/surface/shutdown captures. T113 is complete after the
owner confirmed MuMu is sufficient; physical/OS TERM/INIT observations remain
unobserved limitations outside this delivery's acceptance scope, not Passed.

Earlier phase execution records below describe their historical checkpoints;
their pending/Open wording does not override this final owner-approved scope.

**Tests**: Required by specification SC-003/SC-005, the 26 validation oracles and Constitution VI. Test tasks precede their behavior changes; verification/production evidence is never inferred from writing a test.

## Format and execution rules

- Every task starts with an unchecked checkbox, sequential ID, optional `[P]`, required story label only in story phases, and exact repository-relative file/directory paths; mark it `[X]` only after its own completion checks pass.
- `[P]` means disjoint-file work can run alongside the named peers after its explicit prerequisites complete; it does not waive the ADR or parent-phase gates.
- Dependencies listed on each task are mandatory; additionally every story phase requires all foundational tasks. Follow P1 source order US1, US2, US4, US5, then US3 (P2), preserving story IDs; US5 device-only evidence does not block P2 code after T087 readiness.
- Paths not yet present are intended authored files, not claims that modules/APIs already exist. Use only public module boundaries; do not place gameplay codecs in Engine/Core.
- Final Windows/Android matrices are serialized because their helper tool builds can share host outputs; no parallelism is claimed for those executions.
- New sources/tests must be registered only when present. Parallel tasks stage disjoint sources/fixtures; serialize shared build/validation catalog edits at integration tasks. Keep compatibility overloads until all callers migrate; every public/native increment must remain Windows-buildable and pass Android native compilation before its checkpoint.
- Test tasks establish failing behavior before passing implementation where practical. Keep incomplete target registration isolated rather than breaking shipping builds or calling compilation failure a runtime acceptance pass.
- Code, vendoring and native build tasks remain gated by T002: do not infer acceptance from this task list or the setup execution request. Never mark an implementation/evidence task complete merely because design docs or mock-only results exist.
- Generated cook/build/evidence output stays in ignored Intermediate/DerivedData/Saved roots; authored evidence summaries link actual receipts. No runtime-generated content becomes source.

## Constitution Check

ADR-0025 acceptance is recorded in the actual decision and index, with explicit
affected-owner evidence. Source execution still follows the baseline and
two-consumer gates below. No principle is weakened or changed.

| Binding rule | Task-set disposition and explicit gate |
|---|---|
| I - Downward dependencies | T003 records owners; T014/T017/T018/T031 keep native groups and gameplay/provider semantics in their proper layers; T106 rejects forbidden/private edges. |
| II - Forge containment / exact math | T003/T106 preserve only the existing private host/backend roles and exact Core math gateway; no Runtime parser/source-write/native graphics exception. |
| III - Foundational Core | T031/T032/T035 keep scene/config/codec policy in Framework; no new Core subsystem is planned. |
| IV - Accepted ADR before source | T001/T002/T003 complete: ADR-0025 accepted 2026-11-03 with actual owner evidence and authoritative boundary synchronization. Baseline/two-consumer dependencies remain mandatory. |
| V - Explicit lifetime | T019/T020/T058/T059/T070/T076 and contracts define scope, epochs, ending/rollback, cancellation, root borrow end and release safety. |
| VI - Proportional verification | Required tests/oracles precede behavior acceptance; T050/T064/T078/T095/T105/T108-T112 collect actual native/profile/device results, not paper passes. |
| VII - Generated output | T036/T044/T088/T089 keep reproducible outputs/evidence under ignored roots; authored inputs/contracts are authority. |
| Two real consumers / sequencing | Both T007 and T008 must pass T009 before shared extraction; entity storage, extraction and GPU changes stay separate tasks. |

## Contract map

| Contract | Primary stories |
|---|---|
| [Authoring/startup/CLI](contracts/authoring-format.md) | US1; US5 packaging closure |
| [Cooked content/catalog](contracts/cooked-content.md) | Shared foundations; US1; US5 |
| [Gameplay access](contracts/gameplay-api.md) | US1/US2/US4; US3 preload/visibility |
| [Runtime sequencing](contracts/runtime-integration.md) | US1 initial publication; US2 additive; US4 recovery; US3 Loaded target |
| [Resource lifetime](contracts/resource-lifetime.md) | Shared pin safety; US5 residency; US3 retained plans |
| [Validation oracles](contracts/validation-contract.md) | All five stories, boundaries and platform acceptance |

## Phase 1: Setup — authority and execution baseline

**Goal**: Review the existing design, obtain actual ADR authority before source changes, and prepare reproducible host/native inputs.

**Independent test / exit criterion**: ADR acceptance is real and recorded; old profiles have same-source baseline receipts; parser inputs are pinned without Runtime exposure.

**Gate**: Only documentation/review may precede T002; no approval is recorded by checking the requirements-quality checklist.

- [X] T001 Review spec/plan/contracts against this task graph, resolve findings and record a clean pre-implementation requirements/ownership review in `specs/012-world-level-streaming/spec.md`, `specs/012-world-level-streaming/plan.md`, `specs/012-world-level-streaming/tasks.md`.
- [X] T002 Obtain affected-owner review and record ADR-0025 acceptance/date/evidence and index status only after real approval; this is the hard source gate in `Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md`, `Docs/Architecture/Decisions/README.md`; depends: T001.
- [X] T003 After acceptance, synchronize proposed Level ownership, safe points, deferred readiness and content edges with the authoritative architecture and module boundaries in `Docs/Architecture/01-architecture-overview.md`, `Docs/Architecture/02-module-map.md`, `Docs/Architecture/03-dependency-rules.md`, `Docs/Architecture/04-runtime-lifecycle.md`, `Docs/Architecture/09-runtime-layers.md`, `Framework/Source/SceneFramework/README.md`; depends: T002.
- [X] T004 Capture same-source Legacy/PlayObjects native/header baselines for both projects before feature source changes, record profile hashes and production/device availability explicitly; missing device observations remain Open and do not masquerade as Passed or block code-only work in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/baseline.md`; depends: T002.
- [X] T005 Pin toml++ v3.4.0 with MIT notices and TOML 1.0 feature configuration in a host-only third-party capability; add resolver support and test-first checks accepting host use while rejecting Runtime/ordinary gameplay include exposure in `Framework/ThirdParty/tomlplusplus/v3.4.0/LICENSE`, `Framework/ThirdParty/tomlplusplus/v3.4.0/include/toml++/toml.hpp`, `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/ResolveJetEngineBuildGraph.ps1`, `Tests/Architecture/verify-module-dependencies.ps1`, `Tests/Architecture/fixtures/module-dependencies/run-fixtures.ps1`, `Tests/Architecture/fixtures/module-dependencies/host-toml.ps1`, `Framework/ThirdParty/tomlplusplus/v3.4.0/README.md`, `.gitattributes`; depends: T003, T004.
- [X] T006 Create minimal buildable project-owned prototype host/game harness inputs before registering their targets and validation seats; link existing public project/game paths, preserve existing targets and separate source/output roots on both graphs. Harness setup/smoke is not saved-population behavior or two-consumer proof, which remain T007–T009; no generic scene extraction in `Projects/Sandbox/Tools/WorldLevelPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelPrototype.cpp`, `Projects/ContentValidation/Tools/WorldLevelPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPrototypeHost.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPrototypeHost.cpp`, `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T005, T004.

### T001 execution record (2026-11-03)

- Prerequisites resolved this absolute feature directory and all required design inputs. The read-only requirements checklist passes 16/16; no checklist marker was changed.
- Reviewed all six contracts, the complete task graph, 22 FRs/six SCs/21 acceptance scenarios/26 oracles and current ownership/public/build/validation boundaries against Constitution 4.0.0 and the proposed ADR.
- Resolved two setup findings in T005/T006: declare resolver/boundary work alongside the host parser capability, and create buildable harness inputs before target registration. See the corresponding review records in `spec.md` and `plan.md`.
- Requirements/ownership review is clean for ADR submission. T002 remains pending actual affected-owner acceptance; T003–T006 and all later tasks are unchecked. No source, baseline build, vendor input, accepted ADR/index status or architecture synchronization was performed.
- Documentation checks passed: 113 unique sequential task IDs, backward-only dependencies and authority/baseline/two-consumer/P2-device gates; all 28 FR/SC keys and 21 scenarios map to the 26 oracles; 113 local links resolve, four TOML/INI examples parse, fences/placeholder checks pass, and only T001 is checked (112 unchecked, 37 parallel markers).
- The existing ignore rules cover the detected C++/PowerShell setup. Pre/post implement hook registration is absent. Documentation validation is not a native/header/device acceptance receipt.

### Phase 1 execution record (completed 2026-11-04)

T002 records the explicit 2026-11-03 all-owner acceptance; T003 synchronizes the six authoritative documents. T004 captured all 20 pre-source selections with unchanged native inputs/resource profile, preserving Android device execution as Open. T005 pins the unchanged parser/license bytes and verifies 14 host-boundary controls, including unused host capability independence. T006 registers/builds both projects' separate host/native harnesses, preserving existing shipping settings on all eight graph selections.

Final Windows Debug Legacy/PlayObjects native selections pass 563/563 each; Windows/Android fixtures pass 11/11 and 14/14. Android Debug builds all 16 native executables and passes public-header/compiler-include checks; execution remains Open at the explicit device gate. Source/report hashes, initial failure dispositions and actual compiler isolation are in [phase1-validation.md](phase1-validation.md). T007–T113 remain unchecked. Checklist markers are unchanged; pre/post hooks are absent.

**Checkpoint**: ADR acceptance is real and recorded; old profiles have same-source baseline receipts; parser inputs are pinned without Runtime exposure.

## Phase 2: Foundational — concrete consumers and shared lifetime contracts

**Goal**: Prove the two real consumers, then add default-compatible native/group/catalog/provider/resource primitives shared by every story.

**Independent test / exit criterion**: Both project prototypes run; existing eager profiles remain valid; common native/host contracts compile on Windows and Android without introducing Engine-to-Framework or Private-header edges.

**Critical order**: T007, T008 must both provide real project proof before T009 permits generic extraction. Foundations block every user-story phase.

- [X] T007 [P] Build a project-owned saved-population/load-unload prototype using host-cooked records and existing public gameplay calls; exercise the real Sandbox game rather than a test double in `Projects/Sandbox/Tools/WorldLevelPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelPrototype.cpp`; depends: T006.
- [X] T008 [P] Independently build ContentValidation's saved-population/load-unload prototype with distinct content/configuration and its own actual game path in `Projects/ContentValidation/Tools/WorldLevelPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelPrototype.cpp`; depends: T006.
- [X] T009 Run both project-owned prototypes and document the concrete shared needs/independence before extracting SceneFramework or shared WorldLevelTool behavior in `specs/012-world-level-streaming/prototypes.md`; depends: T007, T008.
- [X] T010 [P] Add native Level handle/group membership, persistent root, generation retirement and unchanged ObjectId/EntityId layout oracles before production group changes in `Engine/Source/Runtime/World/Tests/LevelLifetimeTests.cpp`; depends: T009; oracles: V05, V07, V15.
- [X] T011 [P] Add counted-catalog/v1 compatibility and JETCOOK2 header/chunk/DEPS/golden corruption tests before format migration in `Engine/Source/Runtime/Asset/Tests/WorldLevelEnvelopeTests.cpp`; depends: T009; oracles: V12, V19, V21.
- [X] T012 [P] Add explicit claim/pin ledger tests for generation, discard, held lease and fence-delayed release without shared ownership in `Engine/Source/Runtime/RenderCore/Tests/ContentPinTests.cpp`; depends: T009; oracles: V17, V21.
- [X] T013 Define World-qualified Level handles/descriptors with persistent/root compatibility and saturated-generation retirement while preserving existing runtime identity layouts in `Engine/Source/Runtime/World/Public/LevelId.h`, `Engine/Source/Runtime/World/Public/LevelDesc.h`; depends: T010.
- [X] T014 Implement native Level groups/entity membership, owner-controlled create/close, publication eligibility and cross-Level parenting rejection; preserve existing no-argument entity creation as root in `Engine/Source/Runtime/World/Public/World.h`, `Engine/Source/Runtime/World/Private/World.cpp`; depends: T013; oracles: V05, V07, V15.
- [X] T015 Introduce immutable counted file/shader catalog views with 64/2 caps and a legacy three-file adapter; remove unchecked fixed-index assumptions from Asset demand/loader initialization in `Engine/Source/Runtime/Asset/Public/ProjectContent.h`, `Engine/Source/Runtime/Asset/Private/ProjectContent.cpp`, `Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp`; depends: T011.
- [X] T016 Implement generic JETCOOK2 WorldDocument/LevelDocument envelope validation per C1-C3 while retaining exact JETCOOK1 kind 1..3 acceptance/bytes; keep gameplay body interpretation out of Asset in `Engine/Source/Runtime/Asset/Public/CookedPayload.h`, `Engine/Source/Runtime/Asset/Private/CookedPayload.cpp`; depends: T015; oracles: V12, V19.
- [X] T017 Add default-compatible native deferred-startup, Level operation/status and source-resource-requirements value seats with private owner authority and eager defaults in `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h`, `Engine/Source/Runtime/EngineRuntime/Public/IGameInstanceSource.h`, `Engine/Source/Runtime/EngineRuntime/Public/LevelTransitionTypes.h`; depends: T014, T016.
- [X] T018 Add the optional Host-owned content factory/session interfaces and checked application composition overload; uniquely own fresh providers and unwind failed/null provisional outputs in `Framework/Source/GameFramework/Public/Host/PlayLevelContent.h`, `Framework/Source/GameFramework/Public/Host/PlayApplication.h`, `Framework/Source/GameFramework/Private/PlayApplication.cpp`; depends: T017.
- [X] T019 Extend the existing access arena with parent-qualified Level slots, invocation/cleanup ceilings and terminal epoch reserves without per-view allocation, TLS or a global current Level in `Framework/Source/GameFramework/Private/PlayApplication.h`, `Framework/Source/GameFramework/Private/PlayApplication.cpp`; depends: T018; oracles: V15, V22.
- [X] T020 Add PlayLevel values/refs/statuses and GetLevel, record native Level membership on admission, and keep PlayWorld.Create explicitly targeting persistent/root in the new composition; define LevelUnloaded and LevelActivationFailed alongside preserved specific object ending causes in `Framework/Source/GameFramework/Public/PlayLevel.h`, `Framework/Source/GameFramework/Public/PlayTypes.h`, `Framework/Source/GameFramework/Public/PlayObject.h`, `Framework/Source/GameFramework/Private/PlayWorldState.h`, `Framework/Source/GameFramework/Private/PlayAdmission.cpp`; depends: T019.
- [X] T021 Introduce uniquely owned residency-service claim/pin tokens and bounded generation-safe obligations with a compatible root path; retain existing native fence safety during staged migration in `Engine/Source/Runtime/RenderCore/Public/ContentPin.h`, `Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h`, `Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp`; depends: T012, T015.
- [X] T022 Add Renderer entry points that consume lower-owned explicit pin/claim values and copied render data, retaining temporary compatible call paths until caller migration; never expose Level handles in `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h`, `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`; depends: T021.
- [X] T023 Migrate frame packets/runtime callers to explicit owned-service pin obligations and remove obsolete coarse shared_ptr store surfaces only after all call sites drain/compile in the same source rebuild in `Engine/Source/Runtime/EngineRuntime/Private/FramePacketPool.h`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h`, `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`; depends: T022; oracles: V17, V26.
- [X] T024 Add source-owned 4 MiB plan/config/boot reservation and lower-owned boot requirements; subtract it from the existing 160/60 MiB remainder to leave Asset 156/56 MiB minus metadata, with legacy zero reservation in `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.h`, `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`, `Framework/Source/GameFramework/Private/PlayApplication.cpp`; depends: T020, T023; oracles: V21, V26.
- [X] T025 Register common production/test sources and public-header guards in the authored shared/Windows/Android/validation catalogs; no shipping references to prototype/test targets in `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/Windows/JetEngineBuild.psd1`, `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T024.
- [X] T026 Run native contract/header suites and Legacy/PlayObjects regressions on both compiler graphs; record foundation results and preserve independent prototype proof in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/foundation-validation.md`; depends: T025; oracles: V21, V26.

### Phase 2 execution record (2026-11-04)

T007–T026 completed in dependency order under accepted ADR-0025. [Concrete prototypes](prototypes.md) precede shared foundations; [foundation-validation.md](foundation-validation.md) indexes actual source/catalog/profile/hash-bound results and failure/retry dispositions. Windows Debug/Release/Automation passes 583/561/583 cases for each Legacy/PlayObjects profile. All eight Android project/profile/Debug/Release selections pass 542/542 on the explicitly selected MuMu, with APK/header checks. Windows/Android architecture inventories pass 11/11 and 14/14. T027 onward remains unstarted; no physical/GPU/surface result is borrowed from emulator/headless evidence.

**Checkpoint**: Both project prototypes run; existing eager profiles remain valid; common native/host contracts compile on Windows and Android without introducing Engine-to-Framework or Private-header edges.

## Phase 3: User Story 1 — Author and start a prepared World (P1, MVP)

**Goal**: Author TOML World/Level content, select startup through INI and atomically start the required persistent/initial populations.

**Independent test / exit criterion**: Both projects start Common + RoomA with RoomB unloaded; a changed included default changes startup, invalid defaults fail without fallback, and supported source moves preserve identity.

**Tests first**: tasks marked as tests establish this story's contract before its production changes. Individual story checks are increments, not permission to skip later P1 safety/resource acceptance.

- [X] T027 [P] [US1] Add host-source schema/INI/meta/path/unknown-field/identity tests, including <=16 slots and <=4 required initial levels in `Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp`; depends: T026; oracles: V01, V02, V03, V04.
- [X] T028 [P] [US1] Add canonical-body and real-codec validation tests proving constructor-only configuration, dependency coverage and no construction during preflight; verify charged native config/scratch expansion, noexcept destruction and exception unwinding with zero gameplay constructors on failed admission in `Framework/Source/SceneFramework/Tests/DocumentCodecTests.cpp`; depends: T026; oracles: V10, V12, V19.
- [X] T029 [P] [US1] Add deferred initial startup/Ready/first-settlement and required-level rollback tests while keeping eager startup behavior as a regression oracle in `Engine/Source/Runtime/EngineRuntime/Tests/LevelStartupTests.cpp`; depends: T026; oracles: V01, V03, V24.
- [X] T030 [P] [US1] Add source create/save/duplicate/move/canonicalization/interrupted-pair tests with referencer updates, no overwrite and stable timestamps in `Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp`; depends: T026; oracles: V04.
- [X] T031 [US1] Extract bounded immutable World/Level/value/configuration descriptors from the two prototypes, with owned decoded data and stable source/runtime identity separation in `Framework/Source/SceneFramework/Public/WorldDocument.h`, `Framework/Source/SceneFramework/Public/LevelDocument.h`, `Framework/Source/SceneFramework/Public/WorldValue.h`; depends: T027, T028.
- [X] T032 [P] [US1] Implement strict TOML 1.0 World/Level/meta parsing with finite normalized transforms, explicit object order and declared dependency/source limits; keep parser types private in `Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp`; depends: T031; oracles: V01, V12.
- [X] T033 [P] [US1] Implement narrow INI default/editor selection and sidecar/path resolution, rejecting duplicates, traversal/case collisions and excluded/invalid defaults without fallback in `Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.cpp`; depends: T031; oracles: V02, V03.
- [X] T034 [US1] Implement checked canonical DVAL decoding and World/Level semantic validation, exact version/type/size/depth checks and unchanged-output-on-rejection; recompute exact direct World/Level DEPS sets without flattening technical transitive dependencies in `Framework/Source/SceneFramework/Private/CookedWorldDocument.cpp`, `Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp`; depends: T031, T016; oracles: V12, V19.
- [X] T035 [US1] Implement the bounded explicit type/version codec registry and typed construction path plus jet.scene.object; keep ClassInfo unchanged and reject unknown custom fields/dependencies before constructors; expose call-borrowed PlanDecodeContext for all config/scratch reservations and registered noexcept cleanup, forbidding arena-backed state escape in `Framework/Source/SceneFramework/Public/WorldTypeRegistry.h`, `Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp`, `Framework/Source/SceneFramework/Public/PlanDecodeContext.h`, `Framework/Source/SceneFramework/Private/PlanDecodeContext.cpp`; depends: T034; oracles: V10, V12.
- [X] T036 [US1] Implement host canonical DVAL/DEPS/envelope encoding, normalized values, exact ContentKey/digest recipes and unchanged-output timestamps against golden vectors; encode only direct payload DEPS and traverse technical manifest edges separately for package closure in `Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp`; depends: T032, T033, T034; oracles: V19.
- [X] T037 [US1] Implement starter/new-level/save/duplicate/move operations with deliberate identity handling, referencer/config updates and validated temporary publication; never fabricate missing runtime defaults in `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp`; depends: T030, T032, T033; oracles: V01, V04.
- [X] T038 [US1] Expose the contracted authoring/validate/canonicalize/move/cook CLI, checked project/output roots, nonzero failure provenance and no successful partial manifest in `Framework/Source/Programs/WorldLevelTool/Private/Main.cpp`; depends: T036, T037.
- [X] T039 [US1] Implement root composition/required-plan preparation, four retained-owner admission and typed decode into the shared plan pool without gameplay construction; uniquely own decoded blocks/destructors and unwind every partial reservation before publishing failure in `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`, `Framework/Source/SceneFramework/Private/PreparedLevel.cpp`; depends: T035, T018, T024; oracles: V10, V21.
- [X] T040 [US1] Implement the public SceneFramework host factory that transfers the content factory into GameFramework, creates fresh providers and copies codec descriptors without Private includes in `Framework/Source/SceneFramework/Public/Host/LevelStreamingApplication.h`, `Framework/Source/SceneFramework/Private/LevelStreamingApplication.cpp`; depends: T039.
- [X] T041 [US1] Implement persistent-first initial cohorts, OnLevelInstanceSetup/Ready timing, publication-gated lookup and later Pending children; rollback all required startup populations on any initial failure in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`, `Framework/Source/GameFramework/Public/PlayGame.h`; depends: T040, T029; oracles: V10, V24.
- [X] T042 [US1] Implement explicit deferred Initialize/startup status and owned candidate sequencing: validate required plans first, native BeginPlay once, settle/start/Ready, publish atomically; preserve eager profiles in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; depends: T041; oracles: V01, V03, V24.
- [X] T043 [US1] Pass resolved immutable startup/catalog options through checked Launcher source creation and report session initialized separately from World Ready in `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp`, `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.h`, `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`; depends: T042, T033; oracles: V02, V26.
- [X] T044 [US1] Implement schema-2 LevelStreamingCookSources and optional --asset-set namespaced technical cooking, INI/AdditionalWorldRoots closure and merged counted composition; preserve schema-1 CookSource bytes/paths and existing profiles in `Scripts/Build/CookProjectContent.ps1`, `Scripts/Build/GenerateProjectComposition.ps1`, `Engine/Source/Programs/AssetCooker/Private/Main.cpp`, `Engine/Source/Programs/AssetCooker/README.md`; depends: T038, T043; oracles: V02, V03, V19.
- [X] T045 [US1] Wire shared SceneFramework/host-tool/test sources and explicit LevelStreaming selections with isolated profile roots; register only existing files, deferring project factory source entries to their integration checkpoint, with no old-profile fallback and minimally stage every counted World/Level payload on Windows/APK so saved startup runs before later packaging-hardening tasks; compile/stage every deduplicated shader recipe instead of selecting only one material variant in `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/ResolveJetEngineBuildGraph.ps1`, `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1`, `Scripts/Build/Android/BuildJetEngineAndroid.ps1`, `Tests/Validation/run-validation.ps1`, `Scripts/Build/Windows/StageFoundationRuntime.ps1`, `Scripts/Build/Android/StageAndroidRuntime.ps1`, `Scripts/Build/Android/CompileAndroidShaders.ps1`; depends: T044.
- [X] T046 [P] [US1] Author Sandbox's own Default World/Common/RoomA/RoomB and sidecars, INI and schema-2 metadata with its assets; select SandboxLevelStreamingApplication.h and JetEngine::Sandbox::CreateSandboxLevelStreamingApplication in the new fields only, preserving PlayObjects fields in `Projects/Sandbox/Config/DefaultEngine.ini`, `Projects/Sandbox/Content/Worlds/Default.jetworld`, `Projects/Sandbox/Content/Levels/Common.jetlevel`, `Projects/Sandbox/Content/Levels/RoomA.jetlevel`, `Projects/Sandbox/Content/Levels/RoomB.jetlevel`, `Projects/Sandbox/Project.psd1`; depends: T045; oracles: V01, V02.
- [X] T047 [P] [US1] Independently author ContentValidation config/World/Common/RoomA/RoomB and sidecars with distinct IDs; select ContentValidationLevelStreamingApplication.h and JetEngine::ContentValidation::CreateContentValidationLevelStreamingApplication only for LevelStreaming in `Projects/ContentValidation/Config/DefaultEngine.ini`, `Projects/ContentValidation/Content/Worlds/Default.jetworld`, `Projects/ContentValidation/Content/Levels/Common.jetlevel`, `Projects/ContentValidation/Content/Levels/RoomA.jetlevel`, `Projects/ContentValidation/Content/Levels/RoomB.jetlevel`, `Projects/ContentValidation/Project.psd1`; depends: T045; oracles: V01, V02.
- [X] T048 [P] [US1] Adopt the public host factory and real codec registrations in Sandbox; remove procedural placement only from the new profile and add saved-startup assertions; declare the checked factory in a thin graphics-free header using Engine-owned boot/source types, keeping SceneFramework/GameFramework includes inside the project implementation in `Projects/Sandbox/Source/Sandbox/Public/SandboxLevelStreamingApplication.h`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelStartupTests.cpp`; depends: T046; oracles: V01, V02.
- [X] T049 [P] [US1] Independently adopt saved startup/registrations in ContentValidation through public headers, preserving its Legacy/PlayObjects classes; declare the checked factory in a thin graphics-free header using Engine-owned boot/source types, keeping SceneFramework/GameFramework includes inside the project implementation in `Projects/ContentValidation/Source/ContentValidation/Public/ContentValidationLevelStreamingApplication.h`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelStartupTests.cpp`; depends: T047; oracles: V01, V02.
- [X] T050 [US1] Run US1 source/cook/startup/native/header checks for both projects, including alternate/invalid defaults and source identity operations; record a safe startup MVP without claiming additive completion in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/us1-startup.md`; depends: T048, T049; oracles: V01, V02, V03, V04, V10, V12, V19, V24, V26.

### Phase 3 execution record (2026-11-04)

- T027–T030 establish schema/INI/identity/value/configuration/startup/rollback/source-operation coverage before behavior acceptance; the original deferred probes and the self-removal/later-Ready regression have actual red-to-green logs.
- T031–T035 implement immutable bounded descriptors, private strict source/config parsing, canonical checked cooked-body semantics and an explicit type/version registry with charged configuration/scratch and noexcept unwind.
- T036–T038 implement deterministic definition cooking and the contracted CLI/source operations, exact direct DEPS/recursive closure, identity-preserving moves/canonical save, no overwrite and atomic host-file publication. Independent scalar/header/key/closure and two-technical-set/two-shader probes pass.
- T039–T043 implement unique source plans/providers, public host composition, reservation of every initial Level scope before any constructor, persistent/declaration cohorts, candidate-only Ready and atomic deferred publication. Required failure preserves Stop-before-Release even after self-removal, keeps specific ending causes and does not auto-retry. Session initialization is separate from World Ready.
- T044–T049 wire schema-2 technical namespaces, counted boot/catalog generation, isolated profiles and both independently authored project compositions/codecs. Short Android intermediate aliases preserve Windows/Ninja path limits without changing binary profile names, IDs or resource caps. Actual bad project-codec configuration fails before any initial population.
- T050 completes on 2026-11-05: 13 same-build-input native selections pass 7,529/7,529 cases, with compiler includes/public headers and all eight Android APK selections passed. [US1 evidence](evidence/us1-startup.md) records hashes, both consumers, source/cook checks and failed/retried attempts. Additive/recovery/resource/preload and final production acceptance remain T051 onward. Requirements checklist markers are unchanged.

**Checkpoint**: Both projects start Common + RoomA with RoomB unloaded; a changed included default changes startup, invalid defaults fail without fallback, and supported source moves preserve identity.

## Phase 4: User Story 2 — Add and remove levels during play (P1)

**Goal**: Load RoomB alongside Common/RoomA and selectively unload RoomA without replacing the World or its persistent population.

**Independent test / exit criterion**: World/time/Common identities survive additive changes; RoomA's authored/dynamic members end exactly once; persistent unload rejects; whole-World travel replaces every old level.

**Tests first**: tasks marked as tests establish this story's contract before its production changes. Individual story checks are increments, not permission to skip later P1 safety/resource acceptance.

- [X] T051 [P] [US2] Add native additive state/membership/settlement tests that assert no World restart and no partial Level extraction in `Engine/Source/Runtime/EngineRuntime/Tests/AdditiveLevelTests.cpp`; depends: T050; oracles: V05, V07.
- [X] T052 [P] [US2] Add managed selective Stop/Release, dynamic/Pending-child ownership and survivor-view tests before additive dispatcher changes in `Framework/Source/GameFramework/Tests/PlayLevelLifecycleTests.cpp`; depends: T050; oracles: V06, V15.
- [X] T053 [P] [US2] Add declared-slot-to-asset loading tests for independent Level data plans and explicit instance ownership in `Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp`; depends: T050; oracles: V05, V06.
- [X] T054 [US2] Implement bounded per-slot desired state/attempt receipts, AlreadyAtTarget/coalescing and rotating round-robin advancement separately from whole-World travel in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.h`, `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`; depends: T051.
- [X] T055 [US2] Implement later declared-Level read/validate/prepare and scoped content lookup in the provider without touching active population during IO in `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`; depends: T053, T054.
- [X] T056 [US2] Connect LoadLevel/UnloadLevel/GetLevel/LevelStatus and explicit native request translation through the public gameplay facade/private adapter in `Framework/Source/GameFramework/Public/PlayWorld.h`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; depends: T055.
- [X] T057 [US2] Implement additive candidate cohorts/Ready notification, placement settlement and whole-Level publication gating while the native World remains Playing; rollback only the candidate on activation failure in `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; depends: T056, T052; oracles: V05, V10.
- [X] T058 [US2] Implement logical Level close only at WorldTransition, expire only that Level's views/bindings, and run same-Level restricted reverse Stop then Release with LevelUnloaded/first-cause semantics in `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; depends: T057; oracles: V06, V07, V15.
- [X] T059 [US2] Complete ordinary Level release at DeferredRelease after ObjectTable/entity flush, transforms and CPU-scope acknowledgement; keep Unloading charged/reject persistent removal until certified and propagate uncertified cleanup to the existing session fail-closed gate in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Engine/Source/Runtime/World/Private/World.cpp`; depends: T058; oracles: V06, V07.
- [X] T060 [US2] Finish explicit Level-targeted spawn and GetLevel child ownership, reject cross-Level parenting/cleanup mutation, and invalidate authored maps without tombstones on reload in `Framework/Source/GameFramework/Private/PlayAdmission.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`, `Framework/Source/GameFramework/Public/PlayLevel.h`; depends: T059; oracles: V06, V15.
- [X] T061 [US2] Keep viewpoint selection/player placement explicit on additive load and clear a selected viewpoint when its owner logically closes before extraction in `Framework/Source/GameFramework/Private/PlayVisuals.cpp`, `Engine/Source/Runtime/World/Private/World.cpp`; depends: T060; oracles: V08.
- [X] T062 [P] [US2] Exercise Common Player identity/state and authored/dynamic RoomA-to-RoomB transitions in the actual Sandbox new profile in `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxAdditiveLevelTests.cpp`; depends: T061; oracles: V05, V06, V08.
- [X] T063 [P] [US2] Exercise independently configured persistent/additive content in the actual ContentValidation profile without shared dispatcher special cases in `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationAdditiveLevelTests.cpp`; depends: T061; oracles: V05, V06, V08.
- [X] T064 [US2] Run additive/selective-close and old-profile regression oracles on both native graphs; distinguish persistent survival during additive changes from replacement during World travel in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/us2-additive.md`; depends: T062, T063; oracles: V05, V06, V07, V08, V10, V15.

**Checkpoint**: World/time/Common identities survive additive changes; RoomA's authored/dynamic members end exactly once; persistent unload rejects; whole-World travel replaces every old level.

### Phase 4 execution record (completed 2026-11-05)

T051–T053 established native additive, managed selective lifecycle and declared
content-provider probes. T054–T061 implement bounded intent/status, scoped plans,
candidate-only publication and rollback, selective logical close/native release,
explicit member ownership and viewpoint removal. T062–T063 exercise the actual
independent Sandbox and ContentValidation factories/content with persistent
Player identity/state, RoomB load and authored/pending-dynamic RoomA unload/reload.

T064 records 13 passing native selections (7,620/7,620 cases): Windows
Debug/Release/Automation, both Android Debug/Release LevelStreaming projects and
Legacy/PlayObjects regressions on both native graphs. Android execution is on
MuMu instance 12 (127.0.0.1:16768, API35). Public headers, actual compiler includes,
APK inspection, generated-output/source/cook fixtures and 1,285 artifact hashes
pass against the unchanged resource profile. See [US2 evidence](evidence/us2-additive.md)
for receipts, source identity, earlier failure disposition and remaining limits.
Checklist markers are unchanged; no pre/post implement hooks are registered.

## Phase 5: User Story 4 — Failures, requests and stale references (P1)

**Goal**: Make safe failures local, unsafe cleanup retained, concurrent intent bounded and stale generations unresolvable, including safe worldless recovery.

**Independent test / exit criterion**: Inject every setup/start/Ready/close/factory error and cancellation point; survivors remain only when safety is certified; no automatic failed-revision retry, stale publication or mid-callback unload occurs.

**Tests first**: tasks marked as tests establish this story's contract before its production changes. Individual story checks are increments, not permission to skip later P1 safety/resource acceptance.

- [X] T065 [P] [US4] Add constructor/setup/Prepare/Start/Ready/Stop/Release fault cases at every cohort position, including initial all-population rollback and latched attempts; assert additive peer LevelActivationFailed versus initial peer StartupFailed without overwriting earlier causes in `Framework/Source/GameFramework/Tests/LevelFailureTests.cpp`; depends: T064; oracles: V13, V16, V24.
- [X] T066 [P] [US4] Add wrong-thread/phase, expired view/borrow, nested visitor, candidate-cross-Level and generation/terminal-epoch saturation matrix tests in `Framework/Source/GameFramework/Tests/PlayLevelAccessTests.cpp`; depends: T064; oracles: V15, V22.
- [X] T067 [P] [US4] Add supersession/independent-slot/cancel-ack/fairness/exhaustion tests and prove failed revisions do not auto-retry or reuse tokens in `Engine/Source/Runtime/EngineRuntime/Tests/LevelRequestTests.cpp`; depends: T064; oracles: V14, V21, V25.
- [X] T068 [P] [US4] Add source/provider null/throw/provisional-output/resource-failure tests and safe worldless Preparing/Failed status/recovery assertions in `Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp`; depends: T064; oracles: V23, V26.
- [X] T069 [US4] Separate recoverable Level errors/status from global FailStep, preserve original failure/first ending reason and latch all setup/Ready/closing attempts without replay; use LevelActivationFailed for later candidate peers and StartupFailed for required initial peers in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`; depends: T065.
- [X] T070 [US4] Enforce full parent/Level/epoch/permission/identity/readiness validation and terminal reserves before provider reads; copied views remain non-owning across close/reset in `Framework/Source/GameFramework/Private/PlayApplication.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; depends: T066, T069.
- [X] T071 [US4] Buffer candidate-origin World/Level commands until later post-commit transition, discard on rollback, and deny unsupported cross-Level mutation/global viewpoint effects during activation/cleanup in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayAdmission.cpp`, `Framework/Source/GameFramework/Private/PlayVisuals.cpp`; depends: T070; oracles: V10, V13, V22.
- [X] T072 [US4] Complete latest-revision arbitration, cancellation acknowledgement and terminal-history eviction; latch terminal failure, preserve independent slots and start explicit retries with fresh generation in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`; depends: T067, T071; oracles: V14, V21.
- [X] T073 [US4] Expose session StartupStatus/RequestStatus and restricted OnFrame/OpenWorld recovery without a World; reject World/object access and suppress ordinary frames during unsafe retained close in `Framework/Source/GameFramework/Public/PlayGame.h`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`; depends: T068, T072; oracles: V23, V26.
- [X] T074 [US4] Preflight a destination while old active content survives, reject new old-World Level work during travel and preserve all-Stop-before-any-Release/persistent-last passes after irreversible World close in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`; depends: T073; oracles: V07, V24, V25.
- [X] T075 [US4] Implement uncertified selective cleanup retention and explicit retry/drain without repeating author hooks; block traversal/publication/native apply/replacement while safety is unknown in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`; depends: T074; oracles: V16.
- [X] T076 [US4] Cancel/drain all generation-qualified IO/preparation/providers before World/session/source destruction, clear pointers before slot reuse and end supported borrowed-view use at root destruction in `Framework/Source/GameFramework/Private/PlayApplication.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp`; depends: T075; oracles: V15, V25, V26.
- [X] T077 [US4] Add bounded correlated operation/failure/timing records under existing diagnostic retention; distinguish cancellation, safe failure and unsafe close without per-frame property dumps in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; depends: T076; oracles: V13, V14, V16, V23.
- [X] T078 [US4] Run deterministic fault/access/request/source/saturation suites on both compilers and record no false release-ready, stale completion, root pin or automatic failure retry in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/us4-recovery.md`; depends: T077; oracles: V12, V13, V14, V15, V16, V21, V22, V23, V24, V25, V26.

**Checkpoint**: Inject every setup/start/Ready/close/factory error and cancellation point; survivors remain only when safety is certified; no automatic failed-revision retry, stale publication or mid-callback unload occurs.

### Phase 5 execution record (completed 2026-11-05)

T065–T078 are checked after 102 fault trials, access/epoch/generation, shared
request-history/cancellation/fairness, deferred-source, worldless recovery and
retained-cleanup probes. Candidate commands wait for commit or cancel on rollback;
failed revisions do not auto-retry. Both real project factories travel using
cooked Alternate content and subsequently load additive content in the new World.

Windows LevelStreaming Debug/Release/Automation and Android/MuMu Debug/Release for
both projects pass; selected Legacy/PlayObjects Debug regressions pass on both
compilers. The 11 native rows pass 6,801/6,801 cases, public headers, compiler
includes and Android APK inspection. Windows/Android fixtures pass 12/12 and 14/14.
The audit verifies 3,069 hash bindings without mismatches or a resource-profile
change. [US4 evidence](evidence/us4-recovery.md) records receipts, provenance,
initial failure dispositions and limits. T079 onward remains unimplemented;
headless/MuMu results do not close later real GPU/physical/surface acceptance.

## Phase 6: User Story 5 — Shared content and reproducible shipping (P1)

**Goal**: Bound shared CPU/GPU lifetime and distinct-content travel, cook/package the full declared closure and preserve old profiles/surface identities.

**Independent test / exit criterion**: Both packaged projects include initial/manual levels; A removal preserves B and held packets/fences; >=100 cycles and >64 historical tuples reuse bounded slots and final trim retains only the exact Common fixture set.

**Tests first**: tasks marked as tests establish this story's contract before its production changes. Individual story checks are increments, not permission to skip later P1 safety/resource acceptance.

- [X] T079 [P] [US5] Add cross-scope coalescing/closed-demand/capture/IO-ack tests showing A release cannot cancel B and cancelling work remains budget-charged in `Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp`; depends: T064; oracles: V17, V21.
- [X] T080 [P] [US5] Add shared mesh/texture versus tuple de-duplication, claim-generation, bounded eviction/trim and stale-observation tests in `Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp`; depends: T064; oracles: V17, V18.
- [X] T081 [P] [US5] Add multi-Level packet discard/lease/submission tests with scope/device/surface stamps and no native Level handles in render packets in `Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp`; depends: T064; oracles: V17, V20.
- [X] T082 [P] [US5] Add deterministic cook/closure/dependency-edit/atomic-failure/package fixtures, including initially unloaded and additional travel Worlds; cover multi-input namespaces, duplicate set keys/AssetIds, shader recipe deduplication and no output/key clobbering in `Tests/Integration/world-level-cooker.ps1`; depends: T064; oracles: V19.
- [X] T083 [P] [US5] Add exact/over-limit and >=100-cycle headless accounting tests for 16 slots, 4 retained owners/initial slots, 64 ops/tuples/catalog entries and aggregate memory/native caps; use native provider doubles for reservation reporting, leaving actual codec-allocation tests in SceneFramework so Engine tests do not link Framework in `Engine/Source/Runtime/EngineRuntime/Tests/LevelBudgetTests.cpp`; depends: T064; oracles: V18, V21.
- [X] T084 [US5] Complete per-Level definition/config demand closure and upload-work ownership without per-object fan-out or a hidden World-lifetime scope; preserve cancellation acknowledgements and reduced Asset sub-pool charges in `Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp`, `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`; depends: T079, T078.
- [X] T085 [US5] Complete typed-key resource de-duplication, Level claims, retiring entry reuse and explicit final trim so historical tuple visitation never becomes a lifetime quota in `Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp`, `Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h`; depends: T080, T084; oracles: V17, V18.
- [X] T086 [US5] Qualify visual observations by live Level claim/content/device/surface and retire feedback entries within 64 records plus one witness/32 KiB, replacing World-only validation in `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`, `Framework/Source/GameFramework/Private/PlayVisuals.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`; depends: T085, T081; oracles: V17, V20.
- [X] T087 [US5] Enforce every aggregate plan/native/CPU/GPU/retiring/IO/packet counter before allocation, charge activation-held/cancelling work through acknowledgement and report requested versus actual reserved bytes in `Framework/Source/SceneFramework/Private/PreparedLevel.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`; depends: T083, T086; oracles: V18, V21.
- [X] T088 [US5] Finish counted merged catalog/default/additional-root staging on Windows with full declared closure and profile-isolated receipts; reject partial/stale or case-colliding packages in `Scripts/Build/CookProjectContent.ps1`, `Scripts/Build/GenerateProjectComposition.ps1`, `Scripts/Build/Windows/StageFoundationRuntime.ps1`; depends: T082, T087; oracles: V19.
- [X] T089 [US5] Finish identical LevelStreaming closure/asset staging/APK IDs and inspection on Android while leaving Windows independent of Android prerequisites in `Scripts/Build/Android/StageAndroidRuntime.ps1`, `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, `Tests/Integration/android-package-validation.ps1`, `Scripts/Build/Android/CompileAndroidShaders.ps1`; depends: T088; oracles: V19, V20.
- [X] T090 [P] [US5] Add a Sandbox-linked content-check entry using actual codec registrations/dependency results and zero gameplay construction before package acceptance in `Projects/Sandbox/Tools/LevelStreamingContentCheck.cpp`; depends: T089; oracles: V10, V12, V19.
- [X] T091 [P] [US5] Add ContentValidation's independent real-registry content checker and register distinct asset/type coverage without importing project code into shared tools in `Projects/ContentValidation/Tools/LevelStreamingContentCheck.cpp`; depends: T089; oracles: V10, V12, V19.
- [X] T092 [US5] Implement bounded profile/source/request/callback/memory/package/fence evidence assessment helpers and register project checkers/native cases in the validation inventory in `Tests/Integration/LevelStreamingEvidence.ps1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T090, T091; oracles: V17, V18, V19, V20, V21.
- [X] T093 [P] [US5] Add production Windows probes for both projects covering shared resources, held/incomplete fences, >64 historical tuples and package closure; distinguish actual native completion from mock ordering in `Tests/Integration/level-streaming-production-windows.ps1`; depends: T092; oracles: V17, V18, V19.
- [X] T094 [P] [US5] Add production Android probes and surface-loss/recreation correlation for both projects; identify physical versus MuMu evidence and leave unobserved required events Open/Inconclusive in `Tests/Integration/level-streaming-production-android.ps1`; depends: T092; oracles: V17, V18, V19, V20.
- [X] T095 [US5] Run resource/cook/content-check/package oracles and production probes with actual caps, final trim and real fence evidence; record per-project/platform outcomes without inflating budgets or declaring unavailable device legs passed in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/us5-resources-packaging.md`; depends: T093, T094; oracles: V17, V18, V19, V20, V21, V26.

**Checkpoint**: Both packaged projects include initial/manual levels; A removal preserves B and held packets/fences; >=100 cycles and >64 historical tuples reuse bounded slots and final trim retains only the exact Common fixture set.

### Phase 6 execution record (completed 2026-11-05)

T079–T095 are checked after scoped IO/capture/cancellation, typed mesh/material/
texture sharing, exact packet pins, bounds/final-trim, 120-cycle/81-combination,
atomic deterministic cook and both real-codec content checkers. Initial/additive
Level scopes hold their own definition/config demand sets; source reservations
and actual service budgets stay unchanged. L4 configures lower scope mapping;
World does not gain an Asset dependency or leak native Level handles into packets.

All 11 same-source native selections pass 6,976/6,976 cases, public headers,
compiler include evidence and Android APK inspection. Windows/Android fixtures
pass 15/15 and 16/16. Both actual Windows applications and both MuMu APKs pass
120 production cycles/81 combinations, native fence/upload probes and the exact
Common trim set. Android records actual Foundation render-target recreation and
requalified surfaces 2 -> 3 while Common survives. Physical hardware and OS native
window loss remain Open, not Passed. The audit verifies 5,574 hash bindings without
mismatches. [US5 evidence](evidence/us5-resources-packaging.md) records receipts,
source/profile identity, initial failure dispositions and precise limits.
At the Phase 6 checkpoint, T096 onward remained unchecked; P2 preload/visibility
was delivered subsequently in Phase 7, while full final acceptance remains separate. Checklist markers are unchanged; hooks are absent.

## Phase 7: User Story 3 — Prepare content and control presentation (P2)

**Goal**: Expose data-only preload and independent Level visibility using the already safe request/resource lifecycle.

**Independent test / exit criterion**: Preload performs zero constructors/hooks/draws; Active/pending Active is never downgraded; cancelling releases its charged plan; hide/show leaves update/lifecycle/member visibility unchanged.

**Tests first**: tasks marked as tests establish this story's contract before its production changes. Individual story checks are increments, not permission to skip later P1 safety/resource acceptance.

- [X] T096 [P] [US3] Add preload/Loaded/cancel/discard/no-constructor/minimum-target tests, including joining pending Active and rejecting pending/committed unload in `Engine/Source/Runtime/EngineRuntime/Tests/LevelPreloadTests.cpp`; depends: T078, T087; oracles: V09.
- [X] T097 [P] [US3] Add hidden-but-updating/member-visibility-preservation/no-extra-hooks and selected-viewpoint/presentation checks in `Framework/Source/GameFramework/Tests/PlayLevelVisibilityTests.cpp`; depends: T078, T087; oracles: V08, V11.
- [X] T098 [US3] Implement minimum Loaded target reconciliation with no Active-to-Loaded transition, coalesced pending Active, explicit failed-attempt retry and four-owner admission through actual release in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`; depends: T096.
- [X] T099 [US3] Retain/discard validated plans without native population and release all bytes/demands on acknowledgement; activate the retained configuration without reinterpreting source data in `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`, `Framework/Source/SceneFramework/Private/PreparedLevel.cpp`; depends: T098; oracles: V09, V10, V21.
- [X] T100 [US3] Finish public PreloadLevel/status routing and correct Accepted/Coalesced/AlreadyAtTarget receipts, keeping Level view issuance restricted to permitted live candidate/Active scopes in `Framework/Source/GameFramework/Public/PlayWorld.h`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; depends: T099; oracles: V09.
- [X] T101 [US3] Implement queued Level visibility as a native extraction gate combined with publication and member drawable flags, leaving transforms/update permission unchanged in `Engine/Source/Runtime/World/Public/World.h`, `Engine/Source/Runtime/World/Private/World.cpp`; depends: T097, T100; oracles: V11.
- [X] T102 [US3] Finish checked SetLevelVisible authoring and effective visibility updates without overwriting per-object flags or triggering lifecycle; qualify hidden resources without promising visible capture in `Framework/Source/GameFramework/Public/PlayLevel.h`, `Framework/Source/GameFramework/Private/PlayVisuals.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; depends: T101; oracles: V11.
- [X] T103 [P] [US3] Exercise prepare-then-activate/cancel and hide/show in the actual Sandbox new-profile manager with independent update/draw observations in `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPreloadTests.cpp`; depends: T102; oracles: V09, V10, V11.
- [X] T104 [P] [US3] Independently exercise data-only preload and presentation gating with ContentValidation's distinct objects/registrations in `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPreloadTests.cpp`; depends: T102; oracles: V09, V10, V11.
- [X] T105 [US3] Run P2 preload/visibility checks plus P1 regressions on both compilers/projects and record zero lifecycle construction during preload and unchanged hidden-object update counts in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/us3-preload-visibility.md`; depends: T103, T104; oracles: V08, V09, V10, V11, V21.

**Checkpoint**: Preload performs zero constructors/hooks/draws; Active/pending Active is never downgraded; cancelling releases its charged plan; hide/show leaves update/lifecycle/member visibility unchanged.

### Phase 7 execution record (completed 2026-11-05)

T096-T105 are checked. Data-only Loaded retains validated configuration and
scoped demands without groups, construction or gameplay hooks. Active/pending
Active minimum preload receipts preserve intent; cancellation remains latched
through actual acknowledgement before a newer Active target can prepare afresh.
Retained preparation identity survives terminal-history eviction. Four owners,
the 4 MiB source pool and all existing aggregate resource caps remain unchanged.

Queued native Level visibility combines with publication/member flags only at
extraction. Both actual project managers exercise W/S preload/discard, Space
activation and A/D hide/show. Their independent suites verify exact population,
lifecycle and update census. The existing checked state resolver implements the
public routes; existing PreparedLevel config ownership is reused unchanged.

The final matrix passes 10,402/10,402 cases across 16 native selections,
with public headers/compiler includes, both project/profile APKs, all selected
Legacy/PlayObjects regressions and both platform fixtures. Android runs on MuMu;
physical/OS native-window loss and final acceptance remain Open. [US3 evidence](evidence/us3-preload-visibility.md)
records exact receipts, source/profile identity, the corrected cancellation probe
and 3,139 verified hash bindings. Checklist markers are unchanged; hooks are absent.
T106-T113 remain unchecked.

## Phase 8: Polish and cross-cutting acceptance

**Goal**: Complete boundary/profile regressions, execute the full quickstart/evidence matrix and close only genuinely proved requirements.

**Independent test / exit criterion**: All 22 requirements, six outcomes and 26 oracles have same-source evidence or explicit still-open external limitations; no source work is counted from documentation generation.

- [X] T106 Extend ordinary-header and ownership fixtures to reject parser/native/Private/Level-handle leakage into forbidden layers; register new production/suite ownership in both authored catalogs in `Framework/Source/GameFramework/Tests/GameFrameworkPublicContractCompile.cpp`, `Tests/Architecture/verify-foundation-boundary.ps1`, `Tests/Architecture/verify-module-dependencies.ps1`, `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T105, T093, T094; oracles: V22, V26.
- [X] T107 Synchronize implemented module contracts, project usage and runtime/content/layer docs with actual behavior while preserving accepted ADR history; replace conditional quickstart commands only when they really exist in `Docs/Architecture/04-runtime-lifecycle.md`, `Docs/Architecture/09-runtime-layers.md`, `Framework/Source/SceneFramework/README.md`, `Framework/Source/GameFramework/README.md`, `Projects/Sandbox/README.md`, `Projects/ContentValidation/README.md`, `specs/012-world-level-streaming/quickstart.md`; depends: T106.
- [X] T108 Run Windows Debug/Release/Automation native/header/fixture suites and Legacy/PlayObjects/LevelStreaming regressions for both projects with isolated receipts in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/native-windows.md`; depends: T107.
- [X] T109 Run Android arm64 Debug/Release native/header/fixture/profile regressions and inspect both project APKs; report emulator/physical provenance without borrowing Windows acceptance in `Tests/Validation/run-validation.ps1`, `specs/012-world-level-streaming/evidence/native-android.md`; depends: T108.
- [X] T110 Execute every applicable quickstart/production scenario after native matrices, including surface events during preparation, delayed upload, reset/shutdown and actual shared-fence retirement in `specs/012-world-level-streaming/quickstart.md`, `Tests/Integration/level-streaming-production-windows.ps1`, `Tests/Integration/level-streaming-production-android.ps1`, `specs/012-world-level-streaming/evidence/quickstart.md`; depends: T108, T109; oracles: V01, V05, V09, V16, V17, V18, V19, V20, V23, V25.
- [X] T111 Record actual startup/preflight/activation/unload timings and current/peak native/plan/CPU/GPU/retiring/IO/packet memory for 100+ distinct-combination cycles against unchanged profile hashes in `specs/012-world-level-streaming/evidence/performance-memory.md`; depends: T110; oracles: V18, V21.
- [X] T112 Reconcile every requirement/scenario/oracle with real task receipts and source/profile identity; leave any unobserved required native/device/fence leg open instead of converting it to Passed in `specs/012-world-level-streaming/contracts/validation-contract.md`, `specs/012-world-level-streaming/tasks.md`, `specs/012-world-level-streaming/evidence/traceability.md`; depends: T111, T095.
- [X] T113 Write feature closure with delivered/deferred scope, actual resource/compatibility results and remaining external limitations; mark completion only when all required gates are achieved in `specs/012-world-level-streaming/closure.md`; depends: T112.

**Checkpoint**: All 22 requirements, six outcomes and 26 oracles have same-source evidence or explicit still-open external limitations; no source work is counted from documentation generation.

### Phase 8 execution record (2026-11-05)

T106-T107 strengthen ordinary-header/parser/native/Private/Level-handle and suite
ownership gates, synchronize implemented usage and preserve accepted ADR history.
T108-T109 pass the complete two-project/three-profile Windows Debug/Release/
Automation and Android arm64 Debug/Release matrices: 19,626/19,626 case executions,
public headers/actual compiler includes, all 12 APK inspections and fixtures
15/15 Windows, 16/16 Android. Android uses explicit MuMu 127.0.0.1:16768, ADB5061.

T110 runs four real production cases at 120 cycles/81 combinations each with
actual held packets/fences/uploads, exact trim and stable Common. Eight additional
captures verify reset/surface during preparation and clean final shutdown. T111
records monotonic timings, actual current samples/service high-water counters and
explicitly sampled native/packet maxima without claiming total process heap peaks.
T112 maps all 22 FRs, six SCs, 21 scenarios and 26 oracles to same-source evidence
or named Open legs. [Traceability](evidence/traceability.md) and [closure](closure.md)
bind final BuildFingerprint E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B,
the unchanged resource profile and 5,490 archived hash bindings. The earlier
process-exit harness, controller timing and ignored audit-driver failures are
preserved and explicitly superseded, never counted as passing observations.

The initial closure disposition left T113 open for physical/OS-window observations.
The requester then explicitly clarified on 2026-11-05: `không cần trên thiết bị vật lý,
tôi nói trên mumu emulator là được`. T113 is now complete in the approved
Windows/MuMu scope, using actual MuMu surface reload/reset/shutdown evidence.
Foundation RenderTargetChange is still not claimed as TERM/INIT; those unobserved
mechanisms and physical hardware are non-blocking limitations, not Passed tests.
Raw receipts and accepted ADR history are preserved. The read-only requirement-
quality checklist remains 16/16. Hooks are absent.

## Dependencies and completion order

```text
T001, T002, T003 -> setup/baseline/parser/prototype wiring
    -> T007, T008 (both concrete consumers)
    -> T009 -> remaining foundations -> T026
    -> US1 T027-T050 (saved startup MVP)
    -> US2 T051-T064 (first additive slice)
    -> US4 T065-T078 (recovery/isolation)
    -> US5 source/tests through T094; T087 resource-code readiness
        -> US3 T096-T105 (P2 code can proceed without device evidence)
    T093 + T094 -> T095 (required production/device acceptance)
    T105 + T093 + T094 -> T106-T111 (full native/production matrix)
    T111 + T095 -> T112 -> T113 (final traceability/closure)
```

US5's disjoint test-writing tasks may start once US2 completes while US4 progresses; its resource implementation explicitly waits for US4 safety completion. Do not overlap integration edits to EngineRuntime, adapters, Renderer or shared catalogs merely because phases share P1 priority.

| Story | Required completed increment | Independent fixture/result |
|---|---|---|
| US1 (P1) | Setup + foundations through T026 | Saved configured World starts, alternate default selects correctly, bad default has no fallback. |
| US2 (P1) | US1 through T050 | Common survives additive A/B changes; whole-World travel replaces its identity. |
| US4 (P1) | US2 through T064 | Injected local errors, cancellation/stale refs and safe worldless recovery behave correctly; unsafe close remains retained. |
| US5 (P1) | US2 for tests; US4 through T078 for integration | Shared resources and full package closure; bounded distinct-content cycles, real packet/fence/surface evidence. |
| US3 (P2) | US4 safety T078 + US5 resource-code readiness T087; no T095 device gate | No-constructor preload/cancel; minimum target behavior; hide/show independent of update/lifecycle. |

Story independence means its stated public result can be checked with a prepared fixture after prerequisites; the engine's lifetime foundations and shared source files make unconditional parallel implementation of every story inappropriate.

## Parallel execution examples

These are later scheduling examples, not running agents or executing source work now. All listed prerequisite IDs must be complete, and parallel tasks must not also edit common catalogs.

**Foundations**, after T006:

- T007: `Projects/Sandbox/Tools/WorldLevelPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelPrototype.cpp`.
- T008: `Projects/ContentValidation/Tools/WorldLevelPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelPrototype.cpp`.

**US1 tests**, after T026:

- T027: `Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp`.
- T028: `Framework/Source/SceneFramework/Tests/DocumentCodecTests.cpp`.
- T029: `Engine/Source/Runtime/EngineRuntime/Tests/LevelStartupTests.cpp`.
- T030: `Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp`.

**US1 host parsing**, after T031:

- T032: `Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp`.
- T033: `Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.cpp`.

**US2 tests**, after T050:

- T051: `Engine/Source/Runtime/EngineRuntime/Tests/AdditiveLevelTests.cpp`.
- T052: `Framework/Source/GameFramework/Tests/PlayLevelLifecycleTests.cpp`.
- T053: `Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp`.

**US4 tests**, after T064:

- T065: `Framework/Source/GameFramework/Tests/LevelFailureTests.cpp`.
- T066: `Framework/Source/GameFramework/Tests/PlayLevelAccessTests.cpp`.
- T067: `Engine/Source/Runtime/EngineRuntime/Tests/LevelRequestTests.cpp`.
- T068: `Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp`.

**US5 tests**, after T064:

- T079: `Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp`.
- T080: `Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp`.
- T081: `Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp`.
- T082: `Tests/Integration/world-level-cooker.ps1`.
- T083: `Engine/Source/Runtime/EngineRuntime/Tests/LevelBudgetTests.cpp`.

**US5 production probes**, after T092:

- T093: `Tests/Integration/level-streaming-production-windows.ps1`.
- T094: `Tests/Integration/level-streaming-production-android.ps1`.

**US3 tests**, after T078, T087:

- T096: `Engine/Source/Runtime/EngineRuntime/Tests/LevelPreloadTests.cpp`.
- T097: `Framework/Source/GameFramework/Tests/PlayLevelVisibilityTests.cpp`.

**US3 real consumers**, after T102:

- T103: `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPreloadTests.cpp`.
- T104: `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPreloadTests.cpp`.

## Requirement and oracle completeness

Every FR below has concrete tasks; per-task oracle tags link to V01-V26 in the validation contract. All SC-001-SC-006 outcomes require the final traceability task, not a claim from test generation.

| Requirement | Primary tasks |
|---|---|
| FR-001 | T014, T042, T057, T064 |
| FR-002 | T031, T032, T034, T048, T049 |
| FR-003 | T033, T043, T044, T050 |
| FR-004 | T037, T046, T047, T050 |
| FR-005 | T054, T056, T059, T100, T074 |
| FR-006 | T020, T060, T052 |
| FR-007 | T014, T058, T074, T064 |
| FR-008 | T041, T058, T065, T078 |
| FR-009 | T019, T070, T076, T066 |
| FR-010 | T035, T039, T099, T028 |
| FR-011 | T054, T072, T084, T076, T067 |
| FR-012 | T069, T075, T065, T078 |
| FR-013 | T021, T023, T085, T086, T095 |
| FR-014 | T042, T043, T073, T086, T050 |
| FR-015 | T036, T044, T088, T089, T082 |
| FR-016 | T061, T101, T102, T105 |
| FR-017 | T024, T087, T083, T111 |
| FR-018 | T004, T015, T042, T108, T109 |
| FR-019 | T030, T037, T038 |
| FR-020 | T077, T073, T092, T112 |
| FR-021 | T041, T057, T071, T065 |
| FR-022 | T054, T072, T067, T098 |

## Outcome coverage

| Outcome | Primary tasks and independent observation |
|---|---|
| SC-001 | T050, T064: both real project compositions and persistent/additive behavior. |
| SC-002 | T095, T111: 100+ cycles, stale-reference rejection and exact bounded retained set. |
| SC-003 | T078, T105, T112: every V01-V26 recipe has actual evidence or an explicit still-open obligation. |
| SC-004 | T088, T089, T095: complete reproducible PC/APK dependency closure. |
| SC-005 | T095, T108, T109: old profiles and surface/lifecycle regressions. |
| SC-006 | T077, T092, T111: correlated bounded status, transition timings and real peak accounting. |

## Implementation strategy

1. Execute the authority gate T001, T002, T003 first; do not proceed on a Proposed ADR.
2. Capture baselines, prove both concrete consumers, and complete compatible foundations through T026.
3. MVP: finish US1 through T050 and independently verify saved startup/invalid-config/identity behavior. This is not yet the user's additive workflow.
4. First additive delivery: finish US2 through T064 and demonstrate persistent Common + RoomA/RoomB in both real consumers.
5. Finish all P1 recovery/resource/packaging acceptance through T078, T095 before production release; safe startup alone cannot establish streaming safety.
6. Deliver US3's P2 controls through T105 after resource-code readiness T087, even if T095 device evidence is still pending; complete both T095 and final measurements before T112/T113 closure.
7. Check off a task only on concrete evidence for its own output/invariant. Unavailable hardware or unobserved real-fence/surface legs remain uncompleted/open, even when a report exists.

## Generation summary and workflow record

| Phase/story | Count | IDs |
|---|---:|---|
| Setup | 6 | T001-T006 |
| Foundational | 20 | T007-T026 |
| US1 | 24 | T027-T050 |
| US2 | 14 | T051-T064 |
| US4 | 14 | T065-T078 |
| US5 | 17 | T079-T095 |
| US3 | 10 | T096-T105 |
| Polish and cross-cutting acceptance | 8 | T106-T113 |
| Total | 113 | T001-T113 |

37 tasks are marked [P], all conditional on explicit completed prerequisites and disjoint primary files. At generation all 113 task boxes were unchecked; current execution has checked T001–T113 (113 complete, none remaining) in the approved Windows/MuMu scope.

setup-tasks.ps1 -Json resolved the explicit feature 012, composed the active tasks template and found research/data-model/contracts/quickstart. Before/after task hooks were absent. That historical task-generation workflow did not create/switch a branch, run tests/builds/cookers, vendor dependencies or implement any task; ADR-0025 was Proposed then. The subsequent accepted authority and actual implementation/evidence are recorded above.
