# Tasks: Level-centric Management

**Feature**: `013-level-centric-management` | **Date**: 2026-11-05

**Branch**: `codex/010-architecture-remediation-p1` (existing checkout)

**Input**: [spec](spec.md), [plan](plan.md), [research](research.md),
[data model](data-model.md), [contracts](contracts/validation.md), [quickstart](quickstart.md).

**Status**: All nine phases (T001-T110) are complete and verified, 2026-11-06.
Phase 9 closes the same-source 30-selection native matrix, both fixture inventories,
four real production/four lifecycle captures, measurements and executed quickstart.
[Traceability](evidence/traceability.md) reconciles every requirement/scenario/oracle;
[closure](closure.md) records delivered/deferred scope and actual platform limits.
Earlier phase execution records below remain historical checkpoints.
[ADR-0026](../../Docs/Architecture/Decisions/0026-level-centric-management.md)
is Accepted (2026-11-05). Baseline and two-consumer
gates remain mandatory; acceptance alone does not imply source/platform completion.
Feature 012 remains the implemented baseline.

**Tests**: Required by SC-002..SC-006, the 18 verification oracles and Constitution
VI. Tests precede behavior changes. New test sources may be staged before the API
exists, but enter authored catalogs only once their interface is buildable; record
behavior-red results before implementation where practical. Compile rejection
proves only a compile contract, never runtime correctness. Writing tests or
creating a receipt file is not an acceptance observation.

## Format and execution rules

- Every task has a progress checkbox, sequential ID, optional `[P]`, story label
  only in story phases, exact repository-relative paths and explicit dependencies.
  Mark a task complete only after its own output and required verification exist.
- All source/build/content changes require T002/T003 and the baseline gates.
  Only default-compatible technical seats/project-owned proofs precede T016;
  no new shared gameplay facade/provider/schema/tool extraction before both proofs.
- `[P]` permits only disjoint-file work after the listed prerequisites. It does
  not authorize concurrent edits to shared catalogs, runtime/adapter/provider or
  host build/staging outputs. Parallel examples below are conditional, not running agents.
- New files in tasks are intended additions, not claims they already exist. Do not
  register absent files, expose Private headers or link test/prototype code into shipping targets.
- Every public/native increment leaves Windows buildable and passes Android native
  compilation at its checkpoint. Keep compatibility declarations/defaults until
  all callers migrate. No World-storage/extraction/backend mega-task.
- Native project/profile matrices and production captures are serialized when
  tools/staging are shared. Android runs on the explicitly selected MuMu; physical
  hardware and an extra OS TERM/INIT mechanism are not acceptance prerequisites.
- Generated outputs/evidence remain under ignored Saved/Intermediate/DerivedData/
  Binaries roots; authored summaries bind actual source/profile/catalog hashes.
  Never reuse 012 evidence as a new-feature pass or raise caps to pass tests.
- P1 source order is US1 -> US2 -> US3 -> US4 -> US6, then US5 (P2). Shared access
  and routing can be tested independently with provider contracts, but full US2
  six-operation acceptance also requires actual US3/US4/US5 behavior and T108/T109.

## Constitution Check

| Binding constraint | Gate / disposition |
|---|---|
| I / module direction | L6 facade/semantics, L4 sequencing, L5 groups, L3 resources; T003/T051/T101 preserve public downward edges. |
| II / Forge and math | No new Foundation role or exposed Forge/OS/Android-native types; engine-owned facade/value types are allowed and ordinary-header/boundary fixtures remain mandatory. |
| III / Core | No manager, parser, World service or global resolver in Core. |
| IV / accepted authority | T002 obtains actual ADR acceptance before dependent source; T003 synchronizes authority without rewriting accepted decision history. |
| V / explicit lifetime | T045-T049/T059-T062/T069-T074 specify exact epoch/origin, candidate ceilings, acknowledged drain and no rebind. |
| VI / verification | Tests/oracles precede behavior acceptance; final native/package/production evidence is T103-T109, not this document. |
| VII / generated output | T004/T005/T030/T080/T081 and all evidence tasks isolate disposable artifacts from authored sources. |
| Two consumers / sequencing | T013 and T014 actual proofs -> T015/T016 -> shared extraction; native/public changes compile on both graphs. |

## Contract map

| Contract | Stories / responsibilities |
|---|---|
| [Manager](contracts/level-manager.md) | US2 discovery/access/history; US3 opening, US4 streaming, US5 preload/presentation. |
| [Runtime](contracts/runtime-lifecycle.md) | US1 startup; US3 preflight/replacement; US4 dynamic membership/close; US5 retained plans. |
| [Authoring/migration](contracts/authoring-and-migration.md) | US1 Level-root formats/tooling; US6 explicit source migration and package closure. |
| [Validation](contracts/validation.md) | V01-V18, all 24 FRs, six SCs and 23 scenarios. |

## Phase 1: Setup - authority and baseline

**Goal**: Confirm design/ownership, obtain actual approval and capture unchanged
behavior before source changes.

**Independent test / exit criterion**: Approval is recorded in the actual ADR;
same-source Windows/MuMu baselines and immutable resource/profile identities exist.

- [X] T001 Review the complete spec/plan/contracts/task graph for ownership, root-kind/version compatibility, manager invocation lifetime and acceptance coverage; record resolved findings without changing requirement-quality checklist markers in `specs/013-level-centric-management/spec.md`, `specs/013-level-centric-management/plan.md`, `specs/013-level-centric-management/tasks.md`; depends: none.
- [X] T002 Obtain explicit affected-owner acceptance of the actual proposed decision and only then record approver/date/evidence/status and predecessor-index lineage in `Docs/Architecture/Decisions/0026-level-centric-management.md`, `Docs/Architecture/Decisions/README.md`; do not infer approval from task generation or rewrite ADR-0025's accepted decision body; depends: T001.
- [X] T003 After acceptance synchronize proposed-versus-implemented ownership, one-manager access, direct-Level roots and dynamic admission with `Docs/Architecture/01-architecture-overview.md`, `Docs/Architecture/02-module-map.md`, `Docs/Architecture/03-dependency-rules.md`, `Docs/Architecture/04-runtime-lifecycle.md`, `Docs/Architecture/09-runtime-layers.md`, `Framework/Source/GameFramework/README.md`, `Framework/Source/SceneFramework/README.md`; depends: T002.
- [X] T004 Capture both projects' Windows Debug/Release/Automation Legacy/PlayObjects/LevelStreaming baseline selections with native/header/include/package/source/resource-profile identities before feature source changes, using `Tests/Validation/run-validation.ps1`; record real outcomes and unavailable observations in `specs/013-level-centric-management/baseline.md`; depends: T003.
- [X] T005 Capture both projects' Android arm64 Debug/Release baseline selections and APK inspection on the explicitly selected MuMu through `Tests/Validation/run-validation.ps1`; record serial/ADB port/API/native-bridge provenance and source/profile bindings in `specs/013-level-centric-management/baseline.md`; serialize after Windows; depends: T004.
- [X] T006 Inventory V01-V18 test owners, existing source registrations, planned proof targets, profile-isolated outputs and read-only ignore coverage in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`, `.gitignore`, `specs/013-level-centric-management/verification-inventory.md`; record the inventory without registering absent sources or broadening ignores unnecessarily; depends: T005.

**Checkpoint**: Authority and baselines exist; no implementation/evidence task is
complete solely because an owner or requirements checklist was reviewed.

## Phase 2: Foundational - technical seats and two concrete consumers

**Goal**: Add default-compatible lower-owned values, prove the new need in both
projects, then establish shared bounded history/observations before story work.

**Independent test / exit criterion**: Both actual project prototypes open a Level
without a World wrapper, stream/selectively close and replace the World; old profiles
still work and common value/history/header contracts compile on both graphs.

- [X] T007 [P] Stage root-kind/Level-versus-World identity/default/eager compatibility and unchanged runtime identity-layout tests before new native seats in `Engine/Source/Runtime/EngineRuntime/Tests/LevelRootContractTests.cpp`; depends: T006; oracles: V01, V18.
- [X] T008 [P] Stage shared 64-record pending/terminal/eviction, World-table-reset history and preparation-owner-independent accounting tests in `Engine/Source/Runtime/EngineRuntime/Tests/ContentOperationHistoryTests.cpp`; retain behavioral failure probes for the existing reset behavior; depends: T006; oracles: V12, V16.
- [X] T009 Add explicit root-kind/Level fields, qualified opening/preparation values and operation-kind/target metadata with legacy World/eager defaults and no Framework/native graphics exposure in `Engine/Source/Runtime/EngineRuntime/Public/LevelTransitionTypes.h`, `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h`, `Engine/Source/Runtime/EngineRuntime/Public/IGameInstanceSource.h`; depends: T007, T008.
- [X] T010 Implement an opted-in generic Level-root callback driver for prepare/commit/cancel/fresh-World opening, not only declarations/Unsupported defaults, in `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.h`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; preserve old World/default callers, perform no Framework schema decoding, register staged native tests in `Scripts/Build/JetEngineModules.psd1` and verify the driver against project-independent callback fixtures; history failures remain isolated until T017; depends: T009.
- [X] T011 Extend the host provider seam and tagged private routing, forwarding every changed/new root/prepare/finish/cancel/memory callback through ContentSessionLease without losing arguments or releaseReady, in `Framework/Source/GameFramework/Public/Host/PlayLevelContent.h`, `Framework/Source/GameFramework/Private/PlayApplication.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.h`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; stage factory-through-lease-to-provider tests in `Framework/Source/GameFramework/Tests/LevelRootProviderContractTests.cpp`; no shared semantic provider/manager or native apply authority is introduced; depends: T010.
- [X] T012 Create minimal buildable project-owned host/native proof harnesses before registration in `Projects/Sandbox/Tools/LevelEntryPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelEntryPrototype.cpp`, `Projects/ContentValidation/Tools/LevelEntryPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelEntryPrototype.cpp`; register separate non-shipping targets and the present leased-provider contract suite in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`; run the T011 forwarding test before proof execution; setup smoke is not behavior proof; depends: T011.
- [X] T013 [P] Implement Sandbox's own IPlayLevelContentSession v1 provider bridge using baseline kind-5/technical records, real game/type registrations and a fixed bounded in-memory proof slot list in `Projects/Sandbox/Tools/LevelEntryPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelEntryPrototype.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp`; use T010/T011 callbacks to open/stream/noninitial-unload/replace without World wrappers or later shared implementations; fixed proof slots do not satisfy full V07 dynamic admission; depends: T012; oracles: V01, V05, V07.
- [X] T014 [P] Implement ContentValidation's independent leased v1 provider bridge with its own baseline records, fixed in-memory proof slots, actual game/configuration/type registrations and T010/T011 callbacks in `Projects/ContentValidation/Tools/LevelEntryPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelEntryPrototype.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp`; no later shared provider, dispatcher-only doubles, World wrapper or Sandbox dependency; fixed proof slots are not full V07 acceptance; depends: T012; oracles: V01, V05, V07.
- [X] T015 Build/run both proof consumers and their prepared fixtures, record fresh-versus-surviving identities, actual codec data and absence of required World wrappers in `Tests/Integration/prepare-level-entry-prototypes.ps1`, `specs/013-level-centric-management/prototypes.md`; preserve separate host/native receipts and failure dispositions; depends: T013, T014.
- [X] T016 Record demonstrated common facade/provider/tool needs and finalize the extraction/compatibility boundaries against actual proof results in `specs/013-level-centric-management/prototypes.md`, `specs/013-level-centric-management/plan.md`, `specs/013-level-centric-management/contracts/level-manager.md`, `specs/013-level-centric-management/contracts/runtime-lifecycle.md`; stop for ADR review if evidence requires a boundary change; depends: T015.
- [X] T017 Separate the existing bounded session request ledger from resettable World membership, preserve terminal results through travel, qualify kind/target and keep pending records/preparation ownership independent without a second 64-record pool in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.h`, `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`; depends: T008, T016; oracles: V12.
- [X] T018 Add copied startup `.level`, instance `.mainLevelAsset` and operation kind/asset observations, leaving legacy `.world`/`.worldAsset` meanings/defaults intact, in `Framework/Source/GameFramework/Public/PlayTypes.h`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; no Level ID masquerades as an authored World identity; depends: T017.
- [X] T019 Complete source/suite/header ownership and prototype preparation registration for files now present in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`, `Tests/Validation/run-validation.ps1`; keep prototype/test sources outside shipping modules and retain both compiler graphs; depends: T018.
- [X] T020 Run foundation/proof/native/history/public-header/include and eager/World-root regressions on Windows and Android/MuMu, recording actual source/catalog/profile receipts in `specs/013-level-centric-management/foundation-validation.md` through `Tests/Validation/run-validation.ps1`; no Level-v2/manager completion is claimed; depends: T019; oracles: V01, V12, V18.

**Checkpoint**: Both changed-behavior consumer proofs precede shared extraction;
all user-story source work requires T020. Existing native group machinery is reused.

## Phase 3: User Story 1 - Start from a Level, not a World document (P1, MVP)

**Goal**: Select/cook/start a standalone Level, apply optional main-only settings
and support valid empty content without a mandatory World or Common asset.

**Independent test / exit criterion**: Both real project factories start from
isolated Level-root fixtures; only startup selection changes the screen; bad or
excluded defaults fail without fallback. Whole-screen replacement is US3, not this MVP.

### Tests first

- [X] T021 [P] [US1] Add strict v1/v2 source, `[Levels]`/old-mode conflict, schema-3 roots, paths/sidecars, duplicate/cycle/self-reference and zero-to-three initial stream cases in `Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp`; depends: T020; oracles: V01, V02, V13.
- [X] T022 [P] [US1] Add exact Level-v2 body/local-viewpoint/technical-versus-opening DEPS, unknown-field/version, charged decode/scratch/destructor and zero-constructor rejection tests in `Framework/Source/SceneFramework/Tests/DocumentCodecTests.cpp`; retain exact v1 acceptance/bytes; depends: T020; oracles: V09, V13.
- [X] T023 [P] [US1] Add generic Level-to-Level catalog-edge integrity/missing-key/wrong-kind tests without gameplay parsing in `Engine/Source/Runtime/Asset/Tests/WorldLevelEnvelopeTests.cpp`, `Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp`; depends: T020; oracles: V13, V15.
- [X] T024 [P] [US1] Add direct main-Level startup/empty population/no camera/required-set atomicity and missing/excluded default safe-worldless cases in `Engine/Source/Runtime/EngineRuntime/Tests/LevelStartupTests.cpp`, `Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp`; depends: T020; oracles: V01, V02, V06, V09.
- [X] T025 [P] [US1] Stage deterministic Level-root manifest/key/closure/failed-publication fixtures and independent semantic-version vectors in `Tests/Integration/level-centric-cooker.ps1`, `Tests/Integration/WorldLevelWireOracle.py`; include zero kind-4 roots, unloaded additional targets and unchanged technical bytes; depends: T020; oracles: V13, V15.

### Implementation

- [X] T026 [US1] Extend immutable Level descriptors and exact v1/v2 semantic decode for main-only local viewpoint/initial streams, recomputing direct DEPS while preserving technical codec-subset checks and charged ownership in `Framework/Source/SceneFramework/Public/LevelDocument.h`, `Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp`, `Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp`; depends: T022.
- [X] T027 [US1] Resolve v2 initial Level paths through sidecars and normalize explicit finite viewpoint/transform data, keeping TOML private and v1 exact, in `Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp`, `Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.h`; depends: T021, T026.
- [X] T028 [US1] Implement strict tagged World-root versus Level-root startup/project-root parsing with GameDefaultLevel/EditorStartupLevel/AdditionalLevelRoots, rejecting mixed schema/keys and independently validating editor selection in `Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.cpp`, `Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.h`; depends: T021, T027.
- [X] T029 [US1] Permit generic kind5 -> kinds1..3/5 dependency edges with exact catalog ID/key validation and no main-screen semantic interpretation in `Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp`; keep v1 technical-only semantic enforcement in SceneFramework; depends: T023, T026.
- [X] T030 [US1] Implement Level-root closure, manifest schema 2 StartupLevel/LevelRoots, semantic-version ContentKey component and transactional deterministic publication in `Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp`, `Scripts/Build/CookLevelStreamingContent.ps1`; distinguish package references from resident demands and preserve legacy manifest/v1/JETCOOK1 outputs; depends: T025, T028, T029.
- [X] T031 [US1] Update new-level/starter/canonicalize/move handling for standalone Main Level/schema-2 metadata and v2 reference/INI/root updates without required World/Common files, preserving sidecar/no-overwrite/timestamp behavior in `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp`, `Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp`; depends: T030.
- [X] T032 [US1] Accept project schema 3 on both shared generator graphs while retaining eager profile factory/CookSource independence, and register the present Level-centric cooker fixture in `Scripts/Build/ResolveJetEngineBuildGraph.ps1`, `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T031.
- [X] T033 [US1] Generate and inject explicit root-kind/Level boot assignments from tagged manifests without positional or World-ID reinterpretation in `Scripts/Build/GenerateLevelStreamingComposition.ps1`, `Scripts/Build/GenerateProjectComposition.ps1`, `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.h`, `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp`; depends: T032.
- [X] T034 [US1] Prepare direct main-Level and required initial plans in a bounded in-memory opening descriptor, reserve every required owner before constructors and keep population technical demands separate from opening references in `Framework/Source/SceneFramework/Private/LevelContentSession.h`, `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`, `Framework/Source/SceneFramework/Private/PreparedLevel.cpp`; depends: T026, T029, T033.
- [X] T035 [US1] Connect deferred Level-root startup to persistent slot zero, required initial groups, explicit viewpoint, one BeginPlay/atomic publication and safe worldless failure in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; preserve old eager/World-root paths; depends: T024, T034.
- [X] T036 [US1] Remove the mandatory WorldDocument assumption from real-registry content checking and validate main-Level settings with zero gameplay construction in `Framework/Source/SceneFramework/Public/Host/ContentCheck.h`, `Projects/Sandbox/Tools/LevelStreamingContentCheck.cpp`, `Projects/ContentValidation/Tools/LevelStreamingContentCheck.cpp`; depends: T035.
- [X] T037 [US1] Stage/inspect complete counted Level-root closure and both shader recipes through explicit old/new manifest dispatch in `Scripts/Build/VerifyCookedClosure.ps1`, `Scripts/Build/StageCookedFixtures.ps1`, `Scripts/Build/Windows/StageFoundationRuntime.ps1`, `Scripts/Build/Android/StageAndroidRuntime.ps1`, `Tests/Integration/android-package-validation.ps1`; keep per-project 64-file/two-shader caps; depends: T036.
- [X] T038 [US1] Extend isolated startup fixture generation/boot/catalog reading for both root modes and v1/v2 documents in `Tests/Integration/prepare-level-startup.ps1`, `Tests/Integration/world-level-startup.ps1`, `Engine/Tests/LevelStartupFixture.h`; put temporary configs/cooked outputs in ignored roots and do not migrate production project files yet; depends: T037.
- [X] T039 [US1] Exercise saved Level-root/default-edit/empty/bad-default startup through both actual project factory/codec paths in `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelStartupTests.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelStartupTests.cpp`; verify invalid World-identity fields remain invalid rather than fabricated; depends: T038.
- [X] T040 [US1] Run source/cooker/startup/native/header/include and old-mode regression checks for both compiler/project graphs through `Tests/Validation/run-validation.ps1`; record real receipts and a startup-only MVP in `specs/013-level-centric-management/evidence/us1-startup.md`; depends: T039; oracles: V01, V02, V06, V09, V13, V15, V18.

## Phase 4: User Story 2 - Find Level management in one place (P1)

**Goal**: Expose one getter/type and consistent checked command/status routing
from both gameplay contexts without a global current World or widened authority.

**Independent test / exit criterion**: Ordinary-header and isolated contract tests
exercise every facade member, exact access errors and worldless session routing.
These do not substitute for the later real replacement/stream/preload observations.

### Tests first

- [X] T041 [P] [US2] Stage ordinary-authoring one-header/getter/member compile contracts and forbidden native-integration exposure cases in `Framework/Source/GameFramework/Tests/Contracts/level-manager-authoring.cpp`, `Framework/Source/GameFramework/Tests/Contracts/invalid-level-manager-native.cpp`; depends: T040; oracles: V03, V18.
- [X] T042 [P] [US2] Stage exact epoch/thread/origin tests, game-getter calls after invoking-object self-removal, retained-game/nested-visitor ceilings, Configure/cleanup denial and the full per-operation candidate matrix (peer lookup/visibility and global trim reject) in `Framework/Source/GameFramework/Tests/PlayLevelManagerAccessTests.cpp`; depends: T040; oracles: V04, V06.
- [X] T043 [P] [US2] Stage all facade-member receipt/output/error-order, status-history and game/object/worldless routing tests against explicit lower-seat fixtures in `Framework/Source/GameFramework/Tests/PlayLevelManagerContractTests.cpp`; distinguish routing proof from actual content completion; depends: T040; oracles: V03, V12.

### Implementation

- [X] T044 [US2] Introduce a buildable non-owning manager/interface skeleton and matching getters, then register positive suites and expected-failure compile fixtures separately and capture behavior-red results before routing implementation in `Framework/Source/GameFramework/Public/PlayLevelManager.h`, `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Public/PlayGame.h`, `Framework/Source/GameFramework/Public/PlayObject.h`, `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`; negative fixtures never become ordinary shipping/test sources and no stub is a runtime acceptance pass; depends: T041, T042, T043.
- [X] T045 [US2] Record/restore the active outer callback issuer and inherited visitor ceiling through owner-thread scoped guards in `Framework/Source/GameFramework/Private/PlayApplication.h`, `Framework/Source/GameFramework/Private/PlayApplication.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`; enforce manager exact epoch/origin/generation/operation-phase checks before provider reads, including game-getter use from object callbacks, with no TLS/per-value arena allocation or changed terminal reserves; depends: T044.
- [X] T046 [US2] Implement identical getter issuance from PlayGame/PlayObject, inheriting the enclosing invocation rather than elevating a retained game reference, in `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.h`, `Framework/Source/GameFramework/Private/PlayWorldState.h`; revalidate object membership/Ending state on every use; depends: T045.
- [X] T047 [US2] Route OpenLevel/load/preload/unload and copied startup/request observations through existing lower-owned seats and the single history, with explicit AssetId kind/catalog validation and no legacy World-ID reinterpretation, in `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; depends: T046.
- [X] T048 [US2] Add manager lookup/persistent/LevelStatus, visibility, statistics and trim routing with unchanged outputs on rejection and no Loaded population view in `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; candidate lookup/visibility targets only its own qualified group, rollback drops that pending gate, and never-admitted included status consumes no slot; depends: T047.
- [X] T049 [US2] Apply the complete manager operation matrix: safe worldless open/status/statistics, no worldless stream/lookup/visibility/trim, no candidate global trim/peer access, no Configure/cleanup authority, and staged candidate content intents in `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`; preserve copied observations and separate cleanup diagnostics; depends: T048.
- [X] T050 [US2] Exercise identical getter usage and every public manager member from both gameplay bases in `Framework/Source/GameFramework/Tests/GameFrameworkPublicContractCompile.cpp`, `Framework/Source/GameFramework/Tests/Contracts/positive-authoring.cpp`; document invocation-bound reacquisition versus retained tokens in `Framework/Source/GameFramework/README.md`; depends: T049.
- [X] T051 [US2] Add paired rejection/positive fixtures under `Tests/Architecture/fixtures/foundation-boundary/invalid-global-level-manager/`, `Tests/Architecture/fixtures/foundation-boundary/invalid-manager-native-include/`, `Tests/Architecture/fixtures/foundation-boundary/invalid-manager-parser-include/`, `Tests/Architecture/fixtures/foundation-boundary/valid-checked-level-manager/`; wire ambient-authority/parser/native/Private-root controls into `Tests/Architecture/verify-foundation-boundary.ps1`, `Tests/Architecture/verify-module-dependencies.ps1` and preserve ordinary-header compiler guards without rejecting harmless static constants; depends: T050; oracles: V04, V18.
- [X] T052 [US2] Run both-compiler facade/access/header/routing suites and direct-root startup regressions through `Tests/Validation/run-validation.ps1`; record the interface-contract checkpoint, explicit unfinished cross-story operation acceptance and real receipts in `specs/013-level-centric-management/evidence/us2-manager.md`; depends: T051; oracles: V03, V04, V06, V12, V18.

## Phase 5: User Story 3 - Open another Level as a new screen (P1)

**Goal**: Replace the whole World/all old Levels, preserve the session PlayGame,
restart same-main targets and isolate preflight versus post-close failure.

**Independent test / exit criterion**: A+B+C -> D, reopen D and open previously
streamed B all create fresh Worlds; safe preflight failure preserves the old one;
post-close failure exposes no partial replacement and supports only safe recovery.

### Tests first

- [X] T053 [P] [US3] Stage fresh-main/same-main/additive-as-main, PlayGame/session preservation, all-old-Level cancellation and terminal-history-after-travel tests in `Engine/Source/Runtime/EngineRuntime/Tests/LevelOpenTests.cpp`; depends: T052; oracles: V05, V12.
- [X] T054 [P] [US3] Stage constructor/setup/Prepare/Start/Ready/Stop/Release faults, once-only hooks, all-Stop-before-Release and safe-worldless versus unsafe-retained-manager cases in `Framework/Source/GameFramework/Tests/PlayLevelOpenFailureTests.cpp`; depends: T052; oracles: V04, V05, V06.
- [X] T055 [P] [US3] Add provisional-versus-committed direct-root plans, <=4 total retained owners, cancellation acknowledgement and main-only metadata preflight tests in `Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp`; depends: T052; oracles: V06, V09, V16.

### Implementation

- [X] T056 [US3] Register present open/failure test sources and capture behavior-red replacement/reopen/fault cases while preserving current production compilation in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`, `Tests/Validation/run-validation.ps1`; depends: T053, T054, T055.
- [X] T057 [US3] Implement latest-open arbitration and fresh-Level-root travel semantics, coalescing identical pending opens but bypassing the current-asset AlreadyAtTarget fast path only for OpenLevel, in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.h`; retain explicit legacy OpenWorld behavior; depends: T056.
- [X] T058 [US3] Preserve committed root/populations while independently preparing the direct destination descriptor and required plans, with no source/viewpoint mutation or fifth owner, in `Framework/Source/SceneFramework/Private/LevelContentSession.h`, `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`; depends: T057.
- [X] T059 [US3] Cancel/acknowledge old pending preparation within the shared four-owner cap, gate new old-World streaming during travel and reopen that seat after safe preflight failure in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; depends: T058.
- [X] T060 [US3] Close every old population using reverse additive admission order and persistent-last passes, all Stop before any Release, retaining session PlayGame/ObjectTable and certifying member/CPU-scope drain before native World release in `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; depends: T059.
- [X] T061 [US3] Complete fresh destination activation/atomic initial publication, post-close failure latching, safe worldless recovery and native-owner-only unsafe cleanup retry without restoration/replayed hooks in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; depends: T060.
- [X] T062 [US3] Reserve real candidate-origin open/stream tokens without superseding committed intent until publication; commit for a later boundary or cancel on rollback, preserving history through World reset in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`; depends: T061.
- [X] T063 [US3] Exercise direct-root travel/reopen/session state and preflight/post-close failures through both real project factories with isolated Level-root fixtures in `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelStartupTests.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelStartupTests.cpp`; assert old object/World views expire and stored manager authority does not follow replacements; depends: T062.
- [X] T064 [US3] Run native/managed/provider/project open/fault/access suites on Windows and Android/MuMu with header/include/old-profile regressions through `Tests/Validation/run-validation.ps1`; record full replacement behavior and real provenance in `specs/013-level-centric-management/evidence/us3-open-level.md`; depends: T063; oracles: V04, V05, V06, V09, V12, V18.

## Phase 6: User Story 4 - Stream/remove a Level without changing screens (P1)

**Goal**: Admit any included Level by AssetId into bounded reusable slots and
selectively remove it without static World declarations or survivor replacement.

**Independent test / exit criterion**: Load an included target absent from the
main initial set, close authored/dynamic members once, preserve peers, reject root
unload and reuse slots across >16 historical assets with no stale completion.

### Tests first

- [X] T065 [P] [US4] Stage admission/reuse and 16th/17th boundaries, >16 historical successful/failed/cancelled assets, terminal-slot reclamation versus retained token outcomes, no automatic retry, native-index mismatch, generation/rank saturation and fairness tests in `Engine/Source/Runtime/EngineRuntime/Tests/DynamicLevelAdmissionTests.cpp`; depends: T064; oracles: V07, V12.
- [X] T066 [P] [US4] Add AssetId-based selective authored/dynamic/Pending lifecycle, survivor view/time, old binding expiry and reused-index reverse-ending-order tests in `Framework/Source/GameFramework/Tests/PlayLevelLifecycleTests.cpp`; depends: T064; oracles: V04, V08.
- [X] T067 [P] [US4] Add undeclared included-asset preparation/resident demand, stale slot/asset attempt, technical-versus-opening dependency census and nonrecursive main-settings cases in `Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp`; depends: T064; oracles: V07, V09, V15.

### Implementation

- [X] T068 [US4] Register the present dynamic-admission suite and capture runtime-red boundary/mapping cases in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`, `Tests/Validation/run-validation.ps1`; no compile failure is counted as the admission oracle; depends: T065, T066, T067.
- [X] T069 [US4] Implement the fixed 16-record AssetId map, generation/admission ranks and fair independent intents in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.h`, `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`; reclaim terminal associations only after all obligations drain and no newer intent remains, report unadmitted status Unloaded and preserve terminal history without tombstones/retry; persistent slot zero remains protected; depends: T068.
- [X] T070 [US4] Prepare/hold/release the explicitly requested included Level independently of a World declaration, retain only its population definition/technical demands and validate stored slot/attempt qualification in `Framework/Source/SceneFramework/Private/LevelContentSession.h`, `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`; streaming ignores opening settings after semantic validation; depends: T069.
- [X] T071 [US4] Route native Level handles, managed membership, Asset scopes, extraction-scope mapping, AssetId lookups and instance observations through explicit mappings rather than equating logical/native indices in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; no Level handle enters L3 packets; depends: T070.
- [X] T072 [US4] Complete selective logical close at WorldTransition and ordinary release at DeferredRelease, waiting for member/native/CPU/cancellation acknowledgement before slot reuse and retaining unsafe cleanup in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, `Framework/Source/GameFramework/Private/PlayDispatcher.cpp`, `Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp`; reuse existing L5 groups without combining extraction/backend rewrites; depends: T071.
- [X] T073 [US4] Finish never-admitted Unloaded observations/no-slot unload, persistent-target AlreadyAtTarget/no duplicate, persistent unload rejection and explicitly legacy-only string-slot adapters in `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Private/PlayWorldState.cpp`; do not guess Level-centric intent from an old slot string; depends: T072.
- [X] T074 [US4] Verify exact/over admission, four-owner/history/metadata bounds, stale completions and generation/rank exhaustion without increased profiles in `Engine/Source/Runtime/EngineRuntime/Tests/LevelBudgetTests.cpp`, `Engine/Source/Runtime/EngineRuntime/Tests/DynamicLevelAdmissionTests.cpp`; no status eviction may release owned plans; depends: T073; oracles: V07, V12, V16.
- [X] T075 [US4] Exercise undeclared packaged AssetId streaming, dynamic child unload, main-settings isolation and additive-as-main replacement through both real consumers in `Projects/Sandbox/Source/Sandbox/Tests/SandboxAdditiveLevelTests.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationAdditiveLevelTests.cpp`; use isolated fixtures before production project migration; depends: T074.
- [X] T076 [US4] Run both native graphs/project suites and selective-close/bound/header/profile regressions through `Tests/Validation/run-validation.ps1`; record reusable-slot/survivor/cancellation evidence and unchanged caps in `specs/013-level-centric-management/evidence/us4-stream-level.md`; depends: T075; oracles: V04, V07, V08, V09, V12, V15, V16, V18.

## Phase 7: User Story 6 - Migrate and ship both projects safely (P1)

**Goal**: Deliberately migrate real project startup/callers and package all
selectable Levels while preserving source authority, compatibility and resources.

**Independent test / exit criterion**: Default/Alternate remain distinct despite
shared Common; ambiguous migrations write nothing; both packages contain manual
targets and both real project/platform workloads satisfy unchanged release bounds.

### Tests first

- [X] T077 [P] [US6] Add migration structural-plan versus validated-apply, missing/stale receipt, changed preimage, no-overwrite, shared-Common/leaf-ID preservation, unsupported viewpoint, interrupted resume/rollback and concurrent-edit conflict tests in `Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp`; rejected prepublication inputs write no authored source and recovery never overwrites user changes; depends: T076; oracles: V14, V18.
- [X] T078 [P] [US6] Stage isolated migration-orchestration/real-checker receipt tests in `Tests/Integration/level-migration.ps1`, and extend closure/evidence-assessor fixtures in `Tests/Integration/level-centric-cooker.ps1`, `Tests/Integration/level-centric-production-fixtures.ps1`; cover mixed schema, unloaded roots, two recipes and zero kind-4 roots; dry-run/archive-assessor self-tests are not shipping APK or real GPU evidence; depends: T076; oracles: V14, V15, V16.
- [X] T079 [P] [US6] Add mixed root-replacement/streaming held-packet, preparation cancellation, stale session/reset and unchanged resource-profile accounting regressions using only lower-owned test providers in `Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp`, `Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp`; Engine tests must not link Framework; depends: T076; oracles: V16, V17.

### Implementation and real consumers

- [X] T080 [US6] Implement migrate-world dry-run/apply with complete prospective validation, new entry AssetIds/copied local records and representable main settings, preserving source Worlds/Common/leaf sidecars and rejecting existing destinations in `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.h`, `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp`; depends: T077.
- [X] T081 [US6] Implement hashed structural plans, explicit schema-1 mappings, mutually exclusive dry-run/validated-apply/resume/rollback and per-file journal/preimage guards in `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp`, `Framework/Source/Programs/WorldLevelTool/Private/Main.cpp`; add `Scripts/Build/PrepareLevelMigration.ps1` to stage/cook/check through the selected real-project checker without a tool-to-project compile dependency; require matching plan/validation receipts before source writes and preserve concurrent edits; depends: T080.
- [X] T082 [US6] Complete migrated reference updates and source-operation regressions for both old/new source modes, including former unloaded declarations becoming AdditionalLevelRoots and unchanged source bytes on rejected plans, in `Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp`, `Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp`; depends: T081.
- [X] T083 [US6] Register present migration fixtures in `Tests/Validation/JetEngineValidation.psd1`, then use `Scripts/Build/PrepareLevelMigration.ps1`, `Tests/Integration/level-migration.ps1`, `Tests/Integration/level-centric-cooker.ps1` to validate both isolated candidate packages with real codecs and plan/input/checker-bound receipts before source apply; archive-assessor fixtures are not shipping APK observations, which follow T089-T091; record mappings/validation in `specs/013-level-centric-management/evidence/migration.md`; depends: T078, T082.
- [X] T084 [P] [US6] Review then apply Sandbox's explicit World-to-entry mappings, creating distinct DefaultEntry/AlternateEntry and mapped additional entry assets/sidecars under `Projects/Sandbox/Content/Levels/`, updating `Projects/Sandbox/Config/DefaultEngine.ini`, `Projects/Sandbox/Project.psd1`; preserve source Worlds/Common/leaf identities, technical sets, legacy factory fields and separate migration receipts; no shared builds in this parallel task; depends: T083.
- [X] T085 [P] [US6] Independently review/apply ContentValidation's own mappings, distinct entries/configuration/sidecars under `Projects/ContentValidation/Content/Levels/`, updating `Projects/ContentValidation/Config/DefaultEngine.ini`, `Projects/ContentValidation/Project.psd1`; do not copy Sandbox IDs or delete prior authored sources; no shared builds in this parallel task; depends: T083.
- [X] T086 [P] [US6] Migrate Sandbox's production game/factory/content-check usage to the unified manager, Level AssetIds, main-level observations and explicit session-versus-World state rebinding in `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp`, `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp`, `Projects/Sandbox/Tools/LevelStreamingContentCheck.cpp`; retain independent real codec behavior; depends: T084.
- [X] T087 [P] [US6] Independently migrate ContentValidation's game/factory/checker and session-state handling in `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp`, `Projects/ContentValidation/Tools/LevelStreamingContentCheck.cpp`; new callable examples use only the manager; depends: T085.
- [X] T088 [US6] Extend bounded production evidence capture/assessment for explicit main-open/stream targets, fresh-versus-surviving identities, terminal history and an exact final main-Level retained set in `Tests/Integration/LevelStreamingEvidence.ps1`, `Tests/Integration/level-streaming-production-windows.ps1`, `Tests/Integration/level-streaming-production-android.ps1`; preserve real held packets/fences and do not assume a Common-named fixture; depends: T079, T086, T087.
- [X] T089 [US6] Register present migration/evidence fixtures and complete source/profile/root schema inventory, compatibility adapters and both project build selections in `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`, `Tests/Validation/run-validation.ps1`; keep old split declarations until migrated callers/native headers compile and never create a second request queue; depends: T088.
- [X] T090 [US6] Build/inspect both post-migration Windows applications/packages through `Tests/Validation/run-validation.ps1`, then run >=100 mixed cycles each with >=2 main/2 additive assets, >64 tuples, held real packets/incomplete fences/uploads and exact trim using `Tests/Integration/level-streaming-production-windows.ps1`; bind provisional P1 results to actual built inputs in `specs/013-level-centric-management/evidence/us6-resources-packaging.md`; depends: T089; oracles: V05, V15, V16.
- [X] T091 [US6] Build both actual post-migration Android APK families with `Scripts/Build/Android/BuildJetEngineAndroid.ps1`, inspect root/dependency/shader membership with `Tests/Integration/android-package-validation.ps1`, then run both actual projects on selected MuMu using `Tests/Integration/level-streaming-production-android.ps1`; record device/source/APK/fence provenance in `specs/013-level-centric-management/evidence/us6-resources-packaging.md`, never using pre-apply fixtures as shipping evidence; depends: T090; oracles: V15, V16, V17.
- [X] T092 [US6] Run migration/source/package/real-codec/resource/native/header and Legacy/PlayObjects regressions on both graphs through `Tests/Validation/run-validation.ps1`; reconcile source-preserving mappings, unchanged profiles and failed/retried attempts in `specs/013-level-centric-management/evidence/migration.md`, `specs/013-level-centric-management/evidence/us6-resources-packaging.md`; P2/final same-source evidence remains mandatory; depends: T091; oracles: V14, V15, V16, V17, V18.

## Phase 8: User Story 5 - Prepare and present streamed content (P2)

**Goal**: Complete manager-based data-only preload/cancel/activation and independent
presentation under the already safe direct-root/dynamic-slot lifecycle.

**Independent test / exit criterion**: Zero construction/hooks during preload;
minimum Loaded never demotes Active, discard drains safely, and hide/show preserves
member flags, updates and lifecycle in both actual project consumers.

### Tests first

- [X] T093 [P] [US5] Extend dynamic AssetId preload/Loaded/cancel/unload/minimum-target and history-eviction/four-owner tests before P2 changes in `Engine/Source/Runtime/EngineRuntime/Tests/LevelPreloadTests.cpp`; depends: T092; oracles: V10, V12, V16.
- [X] T094 [P] [US5] Add unified-manager preload/status/visibility and hidden-but-updating/member-flag/no-extra-hooks cases, including invalid invocation/cleanup access, in `Framework/Source/GameFramework/Tests/PlayLevelManagerContractTests.cpp`, `Framework/Source/GameFramework/Tests/PlayLevelVisibilityTests.cpp`; depends: T092; oracles: V03, V04, V10, V11.
- [X] T095 [P] [US5] Verify retained config activation without re-decode, discard/destructor/technical-demand release, ignored opening references and cancellation-held bytes with zero gameplay constructors in `Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp`; depends: T092; oracles: V09, V10, V13, V16.

### Implementation and verification

- [X] T096 [US5] Complete dynamic-slot minimum Loaded reconciliation, coalesced pending Active, explicit retry and unload/cancel acknowledgement without premature plan/history reuse in `Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp`, `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`; depends: T093, T094, T095.
- [X] T097 [US5] Finish retained/discarded prepared-plan ownership, constructor-only config reuse and actual charged release through cancellation in `Framework/Source/SceneFramework/Private/LevelContentSession.cpp`, `Framework/Source/SceneFramework/Private/PreparedLevel.cpp`; keep the existing source pool/four-owner bound; depends: T096.
- [X] T098 [US5] Complete manager preload/unload/presentation observations and queued native visibility mapping with unchanged member flags/update/viewpoint semantics in `Framework/Source/GameFramework/Private/PlayLevelManager.cpp`, `Framework/Source/GameFramework/Private/PlayVisuals.cpp`, `Engine/Source/Runtime/World/Private/World.cpp`; only change the existing L5 gate if needed, never combine GPU backend work; depends: T097.
- [X] T099 [US5] Exercise preload/discard/activate/hide/show through the same manager in both production games and exact lifecycle/update/render census suites in `Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp`, `Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPreloadTests.cpp`, `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp`, `Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPreloadTests.cpp`; no constructor work during Loaded preparation; depends: T098.
- [X] T100 [US5] Run both project/compiler preload/presentation suites and P1 regressions through `Tests/Validation/run-validation.ps1`; record zero-construction/minimum-target/hide-update observations and current source/profile identities in `specs/013-level-centric-management/evidence/us5-preload-presentation.md`; depends: T099; oracles: V03, V04, V09, V10, V11, V12, V13, V16.

## Phase 9: Polish and cross-cutting acceptance

**Goal**: Synchronize actual public usage, run the complete final same-source
matrix and close only requirements backed by real observations.

**Independent test / exit criterion**: All 24 FRs, six SCs, 23 scenarios and 18
oracles have actual final source/profile-bound evidence in the Windows/MuMu scope;
no required leg is completed from design documents or earlier P1-only receipts.

- [X] T101 Extend final ownership/ordinary-header/parser/native/Private/global-manager and L3 Level-handle rejection fixtures for all newly present production/test sources in `Tests/Architecture/verify-foundation-boundary.ps1`, `Tests/Architecture/verify-module-dependencies.ps1`, `Framework/Source/GameFramework/Tests/GameFrameworkPublicContractCompile.cpp`, `Scripts/Build/JetEngineModules.psd1`, `Tests/Validation/JetEngineValidation.psd1`; depends: T100; oracles: V04, V18.
- [X] T102 Synchronize implemented lifetime/API/schema/migration/module/project usage and replace proposed quickstart commands only when executable in `Docs/Architecture/04-runtime-lifecycle.md`, `Docs/Architecture/09-runtime-layers.md`, `Framework/Source/GameFramework/README.md`, `Framework/Source/SceneFramework/README.md`, `Projects/Sandbox/README.md`, `Projects/ContentValidation/README.md`, `specs/013-level-centric-management/quickstart.md`; preserve accepted ADR history and both profile modes; depends: T101.
- [X] T103 Run all 18 Windows native project/profile/configuration selections plus public headers, actual compiler includes, old World-root/Level-v1 compatibility and platform fixtures with `Tests/Validation/run-validation.ps1`; record final source/catalog/resource bindings and results in `specs/013-level-centric-management/evidence/native-windows.md`; depends: T102; oracles: V01, V02, V03, V04, V05, V06, V07, V08, V09, V10, V11, V12, V13, V14, V15, V16, V18.
- [X] T104 Run all 12 Android arm64 project/profile/configuration selections on explicitly selected MuMu, public-header/include checks, platform fixtures and both project APK families through `Tests/Validation/run-validation.ps1`; record final device/API/native-bridge/source/package provenance in `specs/013-level-centric-management/evidence/native-android.md`; serialize after Windows; depends: T103; oracles: V01, V03, V04, V05, V06, V07, V08, V09, V10, V11, V12, V13, V15, V16, V18.
- [X] T105 Re-execute the four final real project/platform production workloads after all P2/source changes, with >=100 mixed cycles each, >=2 main/2 additive assets, >64 historical visual tuples, two held packets, actual incomplete fences/uploads and exact final-main trim using `Tests/Integration/level-streaming-production-windows.ps1`, `Tests/Integration/level-streaming-production-android.ps1`; record non-borrowed final receipts in `specs/013-level-centric-management/evidence/production.md`; depends: T104; oracles: V05, V07, V08, V10, V11, V15, V16.
- [X] T106 Capture actual surface reload during preparation/play, session reset invalidating managers/tokens and checked shutdown for both projects/platforms using `Tests/Integration/level-streaming-production-windows.ps1`, `Tests/Integration/level-streaming-production-android.ps1`; distinguish surface preservation from a fresh PlayGame/session and record limitations in `specs/013-level-centric-management/evidence/lifecycle.md`; no physical/OS TERM/INIT claim is inferred; depends: T105; oracles: V04, V06, V17.
- [X] T107 Record final startup/preflight/close/activation/unload timings and requested/reserved/current/high-water native/plan/metadata/CPU/GPU/retiring/IO/packet memory with exact-counter versus sampled semantics against unchanged profile hashes in `specs/013-level-centric-management/evidence/performance-memory.md`; do not claim total-process heap peaks or hitch/FPS guarantees; depends: T106; oracles: V16, V17.
- [X] T108 Execute final quickstart/registered examples against actual packages, including zero World wrappers/extra Common, validated migration commands and same-getter use, in `specs/013-level-centric-management/quickstart.md`, `specs/013-level-centric-management/evidence/quickstart.md`; use isolated ignored scenario workspaces/output roots and archived receipts, never cached managers/per-frame open loops; build-affecting fixes require rerunning affected T103-T107 before final reconciliation; depends: T107; oracles: V01, V02, V03, V04, V05, V06, V07, V08, V09, V10, V11, V14, V15, V17, V18.
- [X] T109 Only after quickstart execution reconcile every requirement/scenario/oracle/outcome with final source/profile/package/native/production/lifecycle/quickstart receipts in `specs/013-level-centric-management/evidence/traceability.md`, `specs/013-level-centric-management/contracts/validation.md`; include all six manager activities, both issuers and terminal history after travel, audit archived hash bindings and leave any unobserved required leg open instead of Passed; depends: T108; oracles: V01, V02, V03, V04, V05, V06, V07, V08, V09, V10, V11, V12, V13, V14, V15, V16, V17, V18.
- [X] T110 Write closure only after all mandatory gates pass, documenting delivered/deferred scope, PlayGame/session-versus-World lifetime, explicit migration/compatibility, unchanged caps and actual Windows/MuMu limitations in `specs/013-level-centric-management/closure.md`, `specs/013-level-centric-management/tasks.md`; never check off unavailable required observations, delete old user content implicitly or treat approval as implementation evidence; depends: T109.

## Dependencies and execution order

```text
T001 review -> T002 actual ADR acceptance -> T003 authority synchronization
  -> T004 Windows baseline -> T005 MuMu baseline -> T006 inventory
  -> T007/T008 -> T009-T012
  -> T013 + T014 (both real consumers) -> T015 -> T016 extraction gate
  -> T017-T020 foundations
  -> US1 T021-T040 (standalone Level startup MVP)
  -> US2 T041-T052 (unified checked facade/routing)
  -> US3 T053-T064 (full replacement and safe recovery)
  -> US4 T065-T076 (dynamic AssetId streaming/selective close)
  -> US6 T077-T092 (explicit migration/shipping/resource P1 proof)
  -> US5 T093-T100 (P2 preload/presentation)
  -> T101-T110 final same-source acceptance/closure
```

Every user-story phase also depends on all foundations through T020. `[P]` tasks
may run after their common predecessor, but phase verification waits for all peers.
Do not run Windows and Android production matrices concurrently. Test-source
registration and shared-source integration tasks serialize staged file work.

### Plan work-package crosswalk

The plan's D0-D8 rows describe responsibility packages, not an alternate task DAG.
D0 maps to Phase 1; D1/D2 plus shared history/values map to Phase 2. D3 formats and
the startup-only part of D5 map to US1. D4 maps to US2; replacement/recovery part
of D5 maps to US3; D6 maps to US4/US5; D7 maps to US6; D8 maps to final acceptance.
Thus US1 can demonstrate startup via existing native/host seats before facade
delivery, without pretending full travel/streaming/manager acceptance is complete.
Migration implementation is US6; its schemas/closure and early rejection fixtures
already exist from US1. Existing v1/native machinery is reused, not duplicated.

### Independent story verification

| Story | Required prior increment | Independent observation |
|---|---|---|
| US1 P1 | Foundations | Main Level starts directly; empty content works; config edit changes selection; bad default has no fallback. |
| US2 P1 | US1 | Same getter/type/header from both contexts, exact lifetime/permission/error routing; full operation integration closes with US3/US4/US5 and T108/T109. |
| US3 P1 | US2 | A+B+C -> D/reopen D/additive-as-main creates fresh Worlds, preserves session state and safely distinguishes failure before/after close. |
| US4 P1 | US3 | Included undeclared targets load, peers survive selective close, root unload rejects, slots/history do not become historical quotas. |
| US6 P1 | US4 | Two real source-preserving migrations/packages and 100+ mixed-cycle resource workloads, no changed caps or legacy regressions. |
| US5 P2 | US6 | Data-only preload/discard, minimum Loaded, retained-config activation and hide/show preserve exact lifecycle/update census. |

## Parallel execution examples

All examples require the common predecessor and disjoint files. None implies
parallel native matrices, shared build outputs, catalog edits or implementation agents.

| Scope | Parallel tasks after gate | Files / coordination |
|---|---|---|
| Foundations | T007 + T008 after T006; T013 + T014 after T012 | Separate native test files and separate project proof sources; target registration stays T010/T012/T019. |
| US1 | T021 + T022 + T023 + T024 + T025 after T020 | Host schema, semantic codec, Asset edge, native startup and independent integration files; source integration starts only after corresponding tests exist. |
| US2 | T041 + T042 + T043 after T040 | Separate staged compile/access/contract files; T044 introduces the buildable interface and serial registration. |
| US3 | T053 + T054 + T055 after T052 | Native, managed-fault and provider tests; T056 serializes registration/red-run collection. |
| US4 | T065 + T066 + T067 after T064 | Separate native admission, managed lifecycle and provider tests; T068 owns shared registration. |
| US6 | T077 + T078 + T079 after T076; T084 + T085 after T083; T086/T087 after their own migration | Different test owners and project sources; build/production evidence remains T088-T092 serialized. |
| US5 | T093 + T094 + T095 after T092 | Native preload, Framework facade/visibility and SceneFramework ownership tests; implementation edits remain sequential. |

## Requirement coverage

Primary tasks below implement/test the behavior; final acceptance for every row
also requires T103-T109 and the corresponding V01-V18 receipts. Generation is not
an acceptance pass and shared infrastructure tasks need no artificial story label.

| Requirement | Primary tasks |
|---|---|
| FR-001 | T026-T040, T080-T087 |
| FR-002 | T034, T035, T057-T063 |
| FR-003 | T021, T028, T033, T038-T040, T061 |
| FR-004 | T041-T052 |
| FR-005 | T043-T050, T073, T093-T100 |
| FR-006 | T053-T064, T069-T072 |
| FR-007 | T053, T057, T063 |
| FR-008 | T054, T055, T058-T061 |
| FR-009 | T008, T017, T043, T047, T052, T062 |
| FR-010 | T065-T076, T083-T089 |
| FR-011 | T065, T069, T073, T074 |
| FR-012 | T066, T071-T076 |
| FR-013 | T022, T026, T034, T055, T058, T067, T070, T075 |
| FR-014 | T093-T100 |
| FR-015 | T048, T094, T098-T100 |
| FR-016 | T042, T045, T046, T049-T052, T101 |
| FR-017 | T024, T035, T049, T054, T061, T064 |
| FR-018 | T017, T049, T054-T062, T069-T074, T096, T097 |
| FR-019 | T034, T059-T062, T072, T079, T088-T092, T095-T097 |
| FR-020 | T023, T025, T029, T030, T036-T040, T078, T083-T092 |
| FR-021 | T004, T005, T031-T033, T077-T087, T089, T092, T102 |
| FR-022 | T008, T017, T022, T034, T055, T059, T065-T074, T079, T090-T100 |
| FR-023 | T013-T016, T039, T063, T075, T084-T092, T099 |
| FR-024 | T017, T018, T047, T062, T079, T088, T091, T105-T107 |

## Outcome and oracle coverage

| Outcome | Required tasks / measurements |
|---|---|
| SC-001 | T039/T040 plus T084-T087/T109: both actual roots, zero required World wrappers/extra Common, startup-only config change. |
| SC-002 | T041-T052 plus T063/T075/T099/T108/T109: all six activities, both issuer contexts and exact rejection matrix. |
| SC-003 | T074/T075/T090/T091/T105-T107: >=100 cycles, >=2 main/2 additive targets, exact survivors and unchanged profile. |
| SC-004 | T101-T109: all 23 scenarios and 18 oracles mapped to actual same-source Windows/MuMu/host-appropriate observations. |
| SC-005 | T025/T030/T037/T078/T083/T103-T105: exact reproducible membership/payloads and previous-package preservation on failure. |
| SC-006 | T077-T087/T092/T103/T104/T108/T109: both explicit migrations, zero ambiguous-input writes, complete compatibility/profile matrix and final reconciliation. |

V01-V18 tags on tasks map directly to [validation.md](contracts/validation.md),
which retains the complete 23-scenario and requirement/outcome mapping. T109 must
resolve every tag to actual receipts, not simply count that a tagged task exists.

## Implementation strategy

1. Execute only review/approval work until T002 records real affected-owner acceptance.
2. Capture unchanged baselines, add minimum default-compatible technical seats and
   prove both project-owned new workflows before shared extraction.
3. MVP is Setup + Foundations + US1 through T040: standalone Level startup. It is
   not a claim that the user's full manager/screen-switching workflow is delivered.
4. Add the facade contract, then full replacement, then direct AssetId streaming.
   Do not collapse the different preflight/cleanup/candidate permissions into a
   static global loader merely to simplify the public call site.
5. Migrate both projects explicitly and prove P1 resource/package behavior before
   completing P2 preload/presentation. Re-run final evidence after P2 source changes.
6. Complete final Windows/MuMu/profile/production/quickstart reconciliation before
   closure. Source changes after a receipt require source-bound reruns as applicable.

## Generation summary and workflow record

| Phase / story | Count | IDs |
|---|---:|---|
| Setup | 6 | T001-T006 |
| Foundational | 14 | T007-T020 |
| US1 P1 - Level-root startup | 20 | T021-T040 |
| US2 P1 - Unified manager | 12 | T041-T052 |
| US3 P1 - Full Level open | 12 | T053-T064 |
| US4 P1 - Dynamic streaming | 12 | T065-T076 |
| US6 P1 - Migration/shipping | 16 | T077-T092 |
| US5 P2 - Preload/presentation | 8 | T093-T100 |
| Polish / final acceptance | 10 | T101-T110 |
| Total | 110 | T001-T110 |

At generation all 110 boxes were unchecked. The 28 `[P]` markers indicate conditional disjoint-file
opportunities, not unconditional parallel execution. The requirements-quality
checklist remains read-only and is not converted into implementation progress.

setup-tasks.ps1 -Json resolved this absolute feature directory, the active task
template and research/data-model/contracts/quickstart. Before/after task hook
registration is absent. This run creates the task breakdown and synchronizes
design navigation/status only; it does not accept ADR-0026, switch branches,
create implementation sources, migrate content, build/run/cook, commit or push.

Generation validation passed: 110 unique sequential unchecked tasks, correct story
labels/paths, backward-only dependencies, explicit ADR/foundation/two-consumer
ancestry and no same-file conflicts among eligible parallel peers. All 24 FRs,
six SCs, 23 scenarios and 18 oracles have task/contract coverage; 60 local links
resolve across 12 feature/ADR documents, fences/template checks pass and both
source-format examples parse. The prerequisite script resolves tasks with
RequireTasks/IncludeTasks. These are document checks only, not native acceptance.

## Phase 1-2 execution record (2026-11-05)

- Scope: the requester selected task Phases 1-2, T001-T020. No user-story work is
  authorized by that phase selection.
- Prerequisites: the PowerShell prerequisite script resolved this absolute feature
  directory and all five optional-document entries with RequireTasks/IncludeTasks.
  Script execution used per-process ExecutionPolicy Bypass; machine policy was
  not changed. No `.specify/extensions.yml` was present.
- Read-only checklist gate: `checklists/requirements.md` has 16 total, 16 checked,
  zero unchecked items (PASS). Its bytes/markers were not edited.
- T001 complete: reviewed spec, plan, data model, research, quickstart, all four
  contracts, T001-T110 and Constitution 4.0.0/runtime-layer/ADR authority. Resolved
  review dispositions are recorded below; no requirement redesign was needed.

| Review concern | Resolved disposition / implementation boundary |
|---|---|
| Ownership and module direction | L6 facade/codecs/managed hooks, L4 sequencing/history, L5 native groups and L3 resource obligations remain distinct; no Engine-to-Framework, Private-header, Core-manager or new Forge capability. |
| Root-kind and version compatibility | T009-T011 must opt in explicitly and forward tagged root/attempt values through ContentSessionLease. Existing `.world`/`.worldAsset`, eager defaults, World roots, Level-v1 and technical bytes keep their meanings; T018 adds separate Level observations. |
| Operational proof before extraction | T010 supplies a real generic callback driver; T011/T012 verify the actual factory/lease route. T013/T014 independently use each project's real registrations and v1 records with bounded proof slots, not World wrappers or the later shared provider. T015/T016 require both observed proofs before extraction. |
| Manager invocation lifetime | The manager contract requires exact epoch, explicit outer issuer and inherited ceilings, including game-getter calls from object/candidate code. Existing arena RequestLevel checks are not sufficient; manager source/negative tests remain T041-T052, outside this request. |
| History versus ownership | Current LevelTransitionQueue::Reset clears World-qualified history; T008 stages that regression before T017 separates session records from membership. The existing 64 records and independent preparation owner must not be duplicated or released by status eviction. |
| Acceptance coverage | All 24 FRs, six SCs and 23 scenarios map to V01-V18 and task coverage. T020 is only a foundation checkpoint, not Level-v2, full dynamic admission, manager or final production acceptance. |

- Static verification passed: 110 unique sequential task IDs, backward-only
  declared dependencies, all requirement/outcome/scenario/oracle mappings, 60 local
  links across 11 reviewed feature/ADR documents and balanced code fences.
- Setup inspection: this is a Git repository; existing `.gitignore` covers the
  generated root/project outputs and compiler/editor/log/environment patterns.
  No Docker/ESLint/Prettier/npm/Terraform/Helm setup was detected. No ignore change
  is needed for this documentation-only increment; T006's full inventory is pending.
- Initial blocker (resolved below): T002 had no explicit affected-owner acceptance of the actual proposed
  ADR-0026. The request to execute phases is not substituted for that acceptance.
  ADR-0026/index remain Proposed; ADR-0025's accepted body is untouched.
- Initial progress: 1/20 requested tasks complete (1/110 overall). T002-T020 were pending;
  no native/header/include/cook/package/device baseline or behavior was run, no
  source/build/content file was changed and no Feature 012 receipt was reused.

### T002 acceptance

The requester replied `duyệt` to the explicit all-affected-scope ADR-0026 approval
question. The actual ADR records approver/date/question/evidence and scope; the
index records Accepted status and partial predecessor lineage. ADR-0025's accepted
decision body is unchanged. T002 is complete; this is authority, not source or
baseline evidence. Current progress: 2/20 requested tasks (2/110 overall).

### T003 authority synchronization

All seven task-owned architecture/module documents distinguish accepted Feature013
targets from implemented Feature012 behavior. They record the one invocation-bound
manager, direct tagged Level roots, L4 reusable admission/session history, exact
factory/lease forwarding and two independent project proofs before extraction.
L6 semantics, L5 groups and L3 resource retirement retain their owners; no new
dependency/Forge/Core role, identity change or cap increase is introduced. Feature
status headers now reference accepted authority without claiming source delivery.
T003 is complete; T004/T005 baselines and T006 inventory remain pending. Current
progress: 3/20 requested tasks (3/110 overall).

### T004 baseline attempt and successful retry

The initial native Windows capture passed eight selections: Sandbox Legacy and
PlayObjects Debug/Release/Automation, and LevelStreaming Debug/Release. LevelStreaming
Automation failed during fixture generation with an AssetCooker output write error;
its temporary manifest path reaches 260 characters. No Automation native tests ran
and no ContentValidation-selected or Android baseline followed that failure.
Raw Failed receipts are preserved in [baseline.md](baseline.md). The fresh
short-path retry `Saved/V013/b-4b91ec55/` passed all 18 required Windows selections,
with immutable per-report/artifact/catalog/resource-profile identities and unchanged
revision/BuildFingerprint before/after capture. T004 is complete; T005-T020 remain
unstarted. The requester explicitly selected MuMu
`127.0.0.1:16768`, ADB port 5061, for T005/Phase 1-2 verification after Windows passes.
Current progress: 4/20 requested tasks (4/110 overall). The failed long-path attempt
was not rewritten or counted as a passing observation.

### T005/T006 completion

All 12 Android selections passed native execution (628/628 aggregate cases each),
public compile contracts, actual include extraction and APK inspection on selected
MuMu serial 127.0.0.1:16768/ADB 5061, API35/libnb.so. Baseline revision/build identity
matches Windows and remains unchanged before/after capture; immutable report/APK
hashes are indexed in [baseline.md](baseline.md). T005 is complete, not Feature013
behavior acceptance. T006 records V01-V18 owners, 39/33 targets and 22/17 native
suites, existing registrations, planned separate proof targets and read-only ignore/
profile isolation in [verification-inventory.md](verification-inventory.md).
No absent sources were registered or ignores broadened. Phase 1 is complete;
progress: 6/20 requested tasks (6/110 overall).

### T007/T008 staged tests

Both test sources were authored before native seats changed, with no premature
catalog registration. Root tests cover explicit/default identity, unchanged native
layouts, operational callbacks, fresh same-main reopen, fixed-slot streaming and
safe failure/supersession. History tests cover one 64-record pool, pending saturation,
terminal eviction and independent preparation ownership; the reset regression is
an explicit isolated child probe until T017. Staging is complete, not a compile or
behavior pass; T010 registers/runs the buildable tests and records red observations.
Progress: 8/20 requested tasks.

### T009 native values

Tagged World/Level boot, qualified copied opening/preparation values and kind/asset
status metadata are present with unchanged aggregate initializer prefixes and
World/eager defaults. IGameInstance's default World opening/finish seats delegate
the existing callbacks; Level roots require explicit opt-in. Source lifetime and
release acknowledgement remain explicit; no Framework/graphics capability enters
these values. Public-header/positive/negative/ordinary-authoring compile contracts
passed MSVC and Android NDK Clang via verify-object-access-contracts.ps1, logs under
`Saved/V013/t009-headers/`. T009 is complete; runtime behavior is not yet accepted.
Progress: 9/20 requested tasks. T010 first introduces a buildable native seat and
registers the staged tests to capture behavior-red results before the real driver.

### T010 operational driver

Recorded real behavior-red results (122/124 native cases and the isolated reset
probe exit 1), then implemented the generic tagged root callback driver. Windows
native-only execution passed 124/124; Android arm64 native driver/tests compiled.
See [incremental foundation verification](foundation-validation.md). The minimal
queue WorldRequest kind/asset qualifier supports root receipts in the same pool;
ledger/reset separation remains T017 and its failure stays isolated. No shared
Framework schema/provider/manager or concrete proof is claimed. T010 is complete;
progress: 10/20 requested tasks.

### T011/T012 provider forwarding and harness setup

The actual public application factory, ContentSessionLease and private adapter
forward tagged opening requests, stream root/target values, finish/cancel results
and retained memory observations. Existing World defaults delegate unchanged.
The staged leased-provider suite was registered only after the file existed;
GameFrameworkTests passed 100/100 before the four project harness setup smokes ran.
Both native harnesses and the provider suite compile on Android arm64 as well as
Windows; logs are in `Saved/V013/t011-t012/`. The Android platform overlay adds only
the two required stable non-shipping output mappings. T011/T012 are complete;
minimal smoke is not a real-codec/direct-entry behavior proof. Progress: 12/20.

### T013-T016 actual consumer proof and extraction gate

Both independently implemented v1 providers, real game/type/configuration factories
and zero-kind-4 fixture packages passed host and native behavior proof. Separate
immutable receipts, actual fresh/surviving World/object IDs, speed/code values,
constructor/configuration counts and failed compile/retry dispositions are recorded
in [prototypes.md](prototypes.md). Both proof sources also compile on Android arm64.
Existing project application codec registration seats are reused without changing
production factories/content. T016 records the demonstrated common need and leaves
owners/dependencies/compatibility unchanged; no additional ADR review is needed.
The finite proof slots are explicitly not full V07 or manager/production acceptance.
T013-T016 are complete; progress: 16/20 requested tasks.

### T017/T018 shared history and copied observations (2026-11-06)

The one existing 64-record session ledger is now reset only by session/domain
change, separately from World membership. Acknowledged old-World pending records
cancel to terminal outcomes, terminal metadata survives travel, pending records
are not evicted, and stale results cannot resurrect terminal records or read a new
World's slot. Preparation ownership remains independent of history eviction.
Windows native regression passed 126/126 and the original isolated reset probe
now passes; Android arm64 compilation passed (`Saved/V013/t017/`).

Copied startup/root/instance/operation observations preserve legacy World fields
and add explicit Level/main-Level/kind/asset values. The existing private
PlayWorldState CopyStatus helper was also updated so both legacy status routes
copy the same metadata rather than duplicating conversion in the adapter. Factory/
lease tests exercise these values from actual game callbacks. Windows framework
suite passed 101/101; Android arm64 compilation passed (`Saved/V013/t018/`).
T017/T018 are complete; progress: 18/20 requested tasks. No manager or Level-v2
production provider/schema/dynamic-admission completion is implied.

### T019 registration/integration checkpoint (2026-11-06)

Both resolved graphs have present sources and matching suite/owner inventories:
43 Windows targets/26 native suites, 35 Android targets/19 native suites. Boundary
checking initially rejected TestSupport includes in the project Private proof files.
The providers stayed Private while test hosts moved to owning Tests files, with
project-private witness headers and a TestSupport-owned counted-catalog fixture
helper (after T016). No checker/production dependency was widened. Static module
boundaries pass on both graphs; Foundation positive/negative fixtures pass.

The ordinary runner now prepares both independent real-codec entry packages before
native builds and binds their generated files in receipts. A complete Windows
Debug LevelStreaming runner selection passed 708/708 cases, public contracts and
actual compiler includes (`Saved/V013/c019/`); the registered native/provider/proof
sources compile on Android (`Saved/V013/t019-android-compile/`). A new native case
also verifies that a safely released plan's error remains copied on the request/
startup observation rather than being fabricated as success (127 native cases).
T019 is complete, not T020's full matrix; progress: 19/20 requested tasks.

### T020 scoped completion (2026-11-06)

The final frozen-source matrix passed all 18 Windows selections (708/686/708
aggregate cases per Debug/Release/Automation selection), all 12 Android/MuMu
selections (649/649 each), Windows 15/15 registered fixture checks and Android
16/16 fixture checks. Both projects and all three profiles are selected explicitly;
new proof/provider/history suites, public headers, actual compiler includes and
Android APK inspection pass. Both actual v1 project proofs also execute on MuMu.

BuildFingerprint `88223A5696A9CE63D529D65A6ADCC8142B91D9A89961261BA64A477842BAB83E`
is unchanged before/after the complete run. Final report/source/catalog/resource/
device bindings and immutable per-report hashes are recorded in
[foundation-validation.md](foundation-validation.md), with raw outputs under
`Saved/V013/f-beb1fe1f/`. Baselines and failed/earlier attempts remain separate.
No resource profile/cap increase, source content migration or scope expansion was
used to obtain a pass. T020 is complete: 20/20 requested tasks, 20/110 overall.

No `.specify/extensions.yml` exists, so before/after implementation hooks are
skipped. Requirement-quality checklist markers remain read-only (16/16). No
commit/push, branch switch, accepted ADR-0025 rewrite or later user-story task was
performed. The manager, Level-v2 production authoring/provider, full dynamic
admission, migration and production acceptance remain T021 onward.

## Phase 3-4 execution record (2026-11-06)

The current request selected T021-T052. All 32 selected tasks are checked after
their output/verification; no requirements-quality checklist marker was changed.
Source authoring/semantic/generic-edge and cooker failures were recorded before
implementation; the buildable manager skeleton recorded 102/110 before routing.
Both public compiler contracts and paired boundary fixtures are registered apart
from shipping sources. The final source-bound seven-native/two-fixture checkpoint
passes with immutable report/artifact/include/catalog/profile bindings in
[US2 evidence](evidence/us2-manager.md); US1's earlier exit gate is separate.

The audit also fixed deferred failed-init final shutdown calling a released game
owner, with an isolated crash record and ordinary owning-module regressions. The
new starter refuses old root metadata before source writes. Existing ownership,
identity layouts, eager/World-root meanings and resource profiles remain intact.
New Level-v2 startup and invocation-bound facade/access are implemented; full US2
six-operation acceptance still depends on US3/US4/US5 and T108/T109. Included
unadmitted dynamic load/preload, production project conversion and the complete
shipping/profile/GPU/lifecycle matrix are subsequent scope, not checked tasks here.
No implementation extension hooks are registered.

## Phase 8 execution record (2026-11-06)

The request selects T093-T100. The requirements checklist is read-only and passes
16/16; ADR-0026 acceptance and T001-T092 prerequisites are already recorded.
No nested agent instructions or implementation extension hooks are present.
Existing generated-output ignores cover this C++/PowerShell/Python setup.

T093 adds dynamic AssetId preload, minimum-target, cancellation/four-owner and
history-eviction probes. T094 adds manager game/object routing, expired/cleanup
denial and a visible/hidden member pair that keeps updating. T095 exercises real
constructor-only retained configuration and actual held byte-source cancellation.
The buildable behavior probes pass against the existing production owners before
any P2 runtime edit: T096-T098 therefore preserve and verify the already complete
queue/provider/manager/native gate implementation rather than rewriting it.

T099 extends both independent real-game suites to direct-Level manager input
actions, with exact lifecycle/update/extraction census and retained World-root
compatibility. Focused Windows Debug passes runtime 147/147, GameFramework 117/117,
SceneFramework 15/15 and combined consumers 198/198. Failed local build/test-double
attempts are recorded distinctly in [US5 evidence](evidence/us5-preload-presentation.md).
T100 passes 13 current-source native selections, both compiler/header/include
graphs, all actual Android APK inspections and Windows/Android fixture inventories
(18/18 checks each). The reconciled report/artifact/input/catalog/profile hashes
are in [US5 evidence](evidence/us5-preload-presentation.md). All eight selected
tasks are checked; T101-T110 and final whole-feature acceptance remain pending.
No implementation extension hooks are registered, and no native input changed
after this checkpoint.

## Phase 9 execution record (2026-11-06)

T101-T110 close final acceptance after all earlier increments. The read-only
requirements checklist remains 16/16, accepted ADR-0026 authority persists, and no
implementation extension hooks are registered. Existing ignored output roots cover
the generated C++/PowerShell/Python/build/package evidence.

T101 extends ordinary public/all-member compile coverage for both gameplay bases
and paired ownership/parser/native/Private/global-manager/L3-Level-handle rejection
fixtures. T102 synchronizes current ownership, schemas, migrated project usage and
the executable guide. The final probe uses only existing opt-in private host
diagnostics and source-owned metadata; its expired borrow/token checks and
probe-only updating project member do not broaden normal gameplay authority.

T103/T104 pass all 18 Windows and 12 selected MuMu native selections, actual
compiler/include/public contracts, APK inspections, compatibility and both 18-check
fixture inventories. T105 records four final real applications with 120 mixed
cycles, 12 Worlds and 81 historical tuples each, real held packets/incomplete
fences/multiframe uploads, preload/presentation and exact final-main trim. T106
separately captures preparation/play reloads, native same-process reset, expired
old manager/token and checked shutdown for both sessions in all four applications.

T107 records 20 timing and 108 counter rows with exact-versus-sampled semantics.
T108 executes both isolated starter/empty/cook/check/migration workflows and the
three registered native examples; all 83 original project source/config/metadata
files remain unchanged. T109 reconciles current source/profile/catalog/report/
artifact/archive/include/input/toolchain/APK/log/checker/codec/guide bindings and
maps all 24 FRs, six SCs, 23 scenarios and 18 oracles, including six activities from
both issuers and terminal history after travel. Its named-case audit matches 134
distinct cases against actual current logs.

The [closure](closure.md) and [traceability](evidence/traceability.md) supersede
earlier phase-scoped pending statements. Partial/failed attempts and original
receipts remain preserved with their dispositions; no old receipt is relabelled.
Native inputs remain frozen at BuildFingerprint
`CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
Caps and accepted ADR history are unchanged. No physical-device/OS TERM/INIT or
total-process-heap/FPS/hitch claim is inferred from the Windows/MuMu evidence.
