---
description: "Dependency-ordered implementation tasks for extensible PlayObject components"
---

# Tasks: Extensible PlayObject Components

**Input**: [plan](plan.md), [spec](spec.md), [research](research.md),
[data model](data-model.md), [contracts](contracts/component-api.md),
[quickstart](quickstart.md).

**Status**: T001–T069 complete within their stated scope. Full-scope ADR-0027
acceptance is recorded on 2026-11-07; G0/baseline and G1 evidence remain in
[layout accounting](evidence/layout-accounting.md). T013–T020 registration,
admission/composition and lookup retain their [original evidence](evidence/admission-lookup.md).
T021–T025 add copied/correlated diagnostics, initial component Prepare/Start and
independent update flags, two project-owned reusable component types and ordinary
header controls; see [US1 checkpoint evidence](evidence/us1.md). T015's five
previously guarded diagnostic cases now execute through the real emitter/bridge.
T026–T031 add mutation/access test oracles, frozen ordinary-add cohorts before
OnFrame and retained component/owner authority through nested/derived facades;
see [runtime-add/access evidence](evidence/runtime-add-access.md). T032–T037
implement removal, deferred update flags and certified reaping, activate those
three removal/access oracles and add rollback/zero-delta controls; see
[runtime mutation evidence](evidence/runtime-mutation.md). T038–T047 complete
lifecycle failure containment, global Stop-before-Release, certified close/retry
and scoped surface/replacement verification; see [lifecycle evidence](evidence/lifecycle.md).
T048–T050 add checked native World reparent and scene ownership/graph tests;
their originally pending public topology oracles are preserved in
[reparent foundation evidence](evidence/reparent-foundation.md). T051–T058 implement
copied/current scene placement, queued checked attachment, retained operation
outcomes and close cancellation, and execute those oracles in the ordinary suite;
see [scene attachment evidence](evidence/scene-attachment.md).
T059–T069 implement mesh/camera adapters, shared tuples, visibility restoration
and explicit camera selection; see [mesh/camera evidence](evidence/mesh-camera.md).
T070?T079 add the [v3 codec/composition foundation](evidence/authored-components-foundation.md).
T080?T085 complete explicit v3 authoring, operation-isolated LevelUpgradeV3
migration, both real project codecs/checkers and isolated Windows/Android cooked
fixtures; see [authored component evidence](evidence/authored-components.md).
Production/device acceptance was later work at that checkpoint; final scoped outcomes
are now recorded in [production](evidence/production.md).

T086–T092 add independent consumer behavior controls, actual component census,
default-false probe boot selection, two public-API scenarios and separately
cataloged v3 Levels. See [consumer/probe evidence](evidence/consumer-probes.md).
T093–T096 add the component assessor, Windows/Android production runners and
cataloged fixture controls; see [production tooling evidence](evidence/production-tooling.md).
T097–T098 retain the full matrix/production acceptance gates. The tooling
checkpoint preserves its failed real Windows smoke observation without claiming
production acceptance or changing that result to Passed.

**Tests**: required by the spec's seven independent-test journeys, 42 acceptance
scenarios and measurable outcomes. Write the stated tests before changing the
behavior; preserve expected failures until the implementation makes them pass.

**Organization**: setup/foundation, one phase per prioritized user story, then
cross-cutting closure. Every task has an exact target path and prerequisite.
Source paths denote future files where explicitly new; implemented behavior is
limited to the completed tasks and their scoped evidence.

## Format and execution rules

- Tasks use checkbox, sequential ID, optional [P], story label only in story phases,
  and concrete file paths. All markers stay unchecked until actual work completes.
- [P] means the identified files can be authored independently after the listed
  prerequisites. It never authorizes concurrent native builds sharing generated roots.
- Shared source integration is sequential; do not treat all stories as independent
  code branches merely because their acceptance oracles can be isolated.
- Constraint quotes are normative copies from data-model.md, not suggested values.
- Exact interfaces/failure/format rules are in contracts/; do not improvise APIs
  or claim general material slots, root replacement or affine storage.

## Phase 1: Setup and architecture gate

**Goal**: Close the architecture prerequisite and preserve a reproducible starting point; no production implementation before G0.

**Independent test / checkpoint**: Actual ADR approval is recorded, maintained authority is synchronized without rewriting history, and baseline receipts exist.

- [X] T001 Record actual affected-owner acceptance in Docs/Architecture/Decisions/0027-extensible-playobject-components.md and its index; if absent keep this task unchecked and stop before production code, never infer acceptance from planning.
- [X] T002 Synchronize accepted-target placement/lifetime/resource clauses in Docs/Architecture/09-runtime-layers.md, Docs/Architecture/Contracts/gameplay-lifecycle.md, Docs/Architecture/Contracts/level-management.md, Docs/Validation/resource-budgets.md and owning module READMEs; preserve original accepted ADR bodies and distinguish target from implemented state. Depends on T001.
- [X] T003 Capture current native/public-header/old-schema baseline commands, hashes and scoped outcomes in specs/014-playobject-components/evidence/baseline.md using Tests/Validation/run-validation.ps1; raw receipts stay under ignored Saved/Validation/014/baseline. Depends on T002.

## Phase 2: Foundational component infrastructure

**Goal**: Provide buildable shared declarations, compact accounted storage and exact access/mutation primitives used by every story.

**Independent test / checkpoint**: Existing profiles still build; layout/budget guards and source/header boundaries reject invalid inputs without enabling unapproved behavior.

- [X] T004 Add immutable ref, copied-key, descriptor/result/list/operation types in Framework/Source/GameFramework/Public/PlayComponentTypes.h and extend PlayTypes.h limits without changing ObjectId/ClassInfo/EntityId. Constraints: "key is ASCII [a-z][a-z0-9_]{0,63}; @-prefixed keys are reserved"; "updateEnabled defaults to false"; "creation, boundary and operation sequences never wrap; exhaustion rejects before publication"; "component phases are Pending, Prepared, Ready, Ending, Retiring; Prepared maps to public Pending"; "topology states are Queued, Succeeded, Failed, Cancelled; one pending operation per scene component"; "component identity is native ObjectId plus qualified owner ref; record hints are not authority"; "8192 components per World and 64 per owner include roots; types share the existing 128-type ceiling". Depends on T003.
- [X] T005 Declare PlayComponent, SceneComponent, ComponentBuilder and typed borrow interfaces in Framework/Source/GameFramework/Public/PlayComponent.h, SceneComponent.h, ComponentBuilder.h and PlayComponentBorrow.h; add minimal metadata/default-hook definitions in Private/PlayComponent.cpp and SceneComponent.cpp. Constraints: "owner is immutable and must match World and Level"; "local placement is finite TRS with a unit quaternion; initialize math values explicitly"; "root key is @root; its Entity is borrowed from owner and cannot be independently removed". Depends on T004.
- [X] T006 Create compact component arrays, fixed key storage, order/owner links and bounded scene mutation records in Framework/Source/GameFramework/Private/PlayComponentState.h and PlayComponentState.cpp; prohibit per-record FailureSummary clones or uncharged heap maps. Constraints: "owner-local keys remain reserved until certified native reaping"; "ComponentRecord is at most 160 bytes and SceneMutationRecord at most 64 bytes on both native graphs". Depends on T005.
- [X] T007 Extend PlayWorldState::ArrayBytes, PlaySessionAdapter::RequestedBytes and application admission in Framework/Source/GameFramework/Private/PlayWorldState.cpp, PlaySessionAdapter.h and PlayApplication.cpp; include all aligned arrays/indices/roots/providers before allocation. Constraints: "8192 components per World and 64 per owner include roots; types share the existing 128-type ceiling"; "4096 commands, 4 MiB Framework metadata, 8 MiB requested native bytes and 64 KiB per native object remain aggregate caps". Depends on T006.
- [X] T008 Extend CallbackOrigin/issued access keys and central issuer validation in Framework/Source/GameFramework/Private/PlayApplication.h, PlayApplication.cpp and Public/PlayTypes.h; retain component plus owner and intersect captured/current origins, with owner/game paths still compatible. Constraints: "borrowed access expires with its callback and validates both captured issuer and current outer issuer". Depends on T006.
- [X] T009 Update arena and factory terminal-invocation calculations in Framework/Source/GameFramework/Private/PlayApplication.cpp and boundary checks in PlayApplication.h; preserve Level cleanup additions and reject overflow/insufficient ceilings. Constraints: "terminal reserve is R = 2*(maxObjects+maxComponents)+8+3*maxLevels using checked arithmetic". Depends on T007, T008.
- [X] T010 Add tagged component work and finite cohort bookkeeping to Framework/Source/GameFramework/Private/PlayComponentState.h and PlayWorldState.h; share command reservation with owner work rather than adding a second allowance. Constraints: "creation, boundary and operation sequences never wrap; exhaustion rejects before publication"; "4096 commands, 4 MiB Framework metadata, 8 MiB requested native bytes and 64 KiB per native object remain aggregate caps". Depends on T006.
- [X] T011 Add sizeof/aggregate-accounting/tiny-limit controls in Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp and register all new foundational source/test files in Scripts/Build/JetEngineModules.psd1; require both native graphs' layout assertions and recorded actual size evidence before default adoption. Constraints: "ComponentRecord is at most 160 bytes and SceneMutationRecord at most 64 bytes on both native graphs". Depends on T007, T009, T010.
- [X] T012 Build/check both native graphs and old profile/header behavior through Tests/Validation/run-validation.ps1 and record G1 compile/layout evidence in specs/014-playobject-components/evidence/layout-accounting.md; no silent profile increase if aggregate fit fails. Depends on T011.

## Phase 3: User Story 1 — User-defined registration and reuse (P1, MVP)

**Goal**: Register arbitrary user components, compose them initially and access multiple keyed instances through the public facade.

**Independent test / checkpoint**: Two project-owned types each work on two owner classes; missing/duplicate/wrong-owner/type/ref cases and update independence are observable without rendering.

- [X] T013 [P] [US1] Write behavior/contract tests for registered/unregistered/native-unbound creation, duplicate/reserved keys, root second-admission failure and no constructor after rejected capacity in Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp. Depends on T012.
- [X] T014 [P] [US1] Write typed/key/enumeration/Pending/Ending/Expired/foreign owner/ABA and owner/component-side initial peer Ready-ceiling tests with a Pending owner in Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp; insufficient list capacity must leave output unchanged. Depends on T012.
- [X] T015 [P] [US1] Write component diagnostic query/category/UTF-8/chunk/loss/wrong-thread controls in Framework/Source/GameFramework/Tests/PlayComponentDiagnosticTests.cpp and the default-compatible critical sink bridge controls in Engine/Source/Runtime/EngineRuntime/Tests/ComponentDiagnosticBridgeTests.cpp; include Release sampling, World travel, registry-domain changes and failure-serial exhaustion without widening Core buffers. Depends on T012.
- [X] T016 [US1] Implement shared-family registration and explicit Host ClassInfo registration in Framework/Source/GameFramework/Public/PlayTypeRegistry.h and Private/PlayWorldState.cpp; require each concrete type's own metadata and preserve existing owner registration. Constraints: "8192 components per World and 64 per owner include roots; types share the existing 128-type ceiling". Depends on T013, T014.
- [X] T017 [US1] Implement final admission/destruction guards and synchronous native construction in Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp; reserve first, bind qualified owner, copy settings and publish only a Pending ref. Constraints: "key is ASCII [a-z][a-z0-9_]{0,63}; @-prefixed keys are reserved"; "updateEnabled defaults to false"; "owner is immutable and must match World and Level"; "component identity is native ObjectId plus qualified owner ref; record hints are not authority". Depends on T016.
- [X] T018 [US1] Extend Framework/Source/GameFramework/Private/PlayAdmission.cpp for sequential owner-plus-root admission, no nested binder creation and no public owner until both bind; keep failed provisional native owners/charges until safe reap. Constraints: "root key is @root; its Entity is borrowed from owner and cannot be independently removed"; "owner-local keys remain reserved until certified native reaping". Depends on T017.
- [X] T019 [US1] Implement OnCompose, builder Add/Root/ReferenceByKey and limited default admission in Framework/Source/GameFramework/Private/PlayComponentState.cpp, Public/ComponentBuilder.h and PlayObject.h; validate the finite graph before Prepare and reject implicit overrides or ordinary Pending-object borrowing. Depends on T018.
- [X] T020 [US1] Implement Add/Inspect/FindByRef/FindByKey/FindComponents and borrow Use in Framework/Source/GameFramework/Private/PlayComponentState.cpp, PlayComponentBorrow.cpp and Public/PlayObject.h plus Public/PlayComponent.h scoped sibling facades; include counted root/Ending enumeration and exact compatible initial-Start exception. Constraints: "component phases are Pending, Prepared, Ready, Ending, Retiring; Prepared maps to public Pending"; "component identity is native ObjectId plus qualified owner ref; record hints are not authority"; "borrowed access expires with its callback and validates both captured issuer and current outer issuer". Depends on T019.
- [X] T021 [US1] Implement compact failure stage/code, shared detail and copied GetComponentDiagnostic plus correlated critical emission in Framework/Source/GameFramework/Private/PlayComponentDiagnostics.cpp, Public/PlayComponentTypes.h, Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h and Private/EngineRuntime.cpp; preserve failure/ending meanings and reject incomplete observation groups and retain the failure serial in Framework/Source/GameFramework/Private/PlaySessionAdapter.h. Constraints: "diagnostic stage/message caps remain 31/95 UTF-8 bytes; complete component errors use bounded correlated parts"; "diagnostic group key is registry domain plus session-monotonic failure serial; it never resets on World travel or wraps". Depends on T020, T015.
- [X] T022 [US1] Integrate minimum initial component Prepare/Start and independent update flags in Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp and PlayDispatcher.cpp; owner Start can coordinate with started components before publication, ordinary observers cannot. Depends on T021.
- [X] T023 [P] [US1] Add SandboxHealthComponent plus SandboxPlayer/SandboxDestructible default compositions in Projects/Sandbox/Source/Sandbox/Private/SandboxComponents.h and SandboxComponents.cpp; maximum health is integer 1..10000, current defaults to maximum, damage clamps to 0..maximum, and no engine type switch recognizes it. Depends on T022.
- [X] T024 [P] [US1] Add ValidationLifetimeComponent plus ValidationMarker/ValidationProbe in Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponents.h and ContentValidationComponents.cpp; duration is finite 0<seconds<=60 and update is explicit; define expiry through RequestRemove for US2, while this reuse checkpoint does not require expiry before mutation support. Depends on T022.
- [X] T025 [US1] Register story sources/tests and ordinary-header controls through Scripts/Build/JetEngineModules.psd1 and Tests/Validation/JetEngineValidation.psd1; create Framework/Source/GameFramework/Tests/Contracts/component-authoring.cpp and Framework/Source/GameFramework/Tests/Contracts/invalid-component-inherited-metadata.cpp plus the documented native/unbound controls; run focused receipts under Saved/Validation/014/us1. Depends on T023, T024.

## Phase 4: User Story 2 — Safe runtime mutation (P1)

**Goal**: Add/remove inside callbacks with finite cohorts, immediate logical invalidation, deferred cleanup and no recovered owner authority.

**Independent test / checkpoint**: 100 add/Ready/use/remove cycles, self/peer removal, key reuse, expired/thread misuse and no owner restart pass.

- [X] T026 [P] [US2] Write callback-created cohort, self/peer removal, zero-constructor-on-reject, key retention/reuse and 100-cycle tests in Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp. Depends on T025.
- [X] T027 [P] [US2] Write self-removal followed by saved World/Level/input/owner/game-manager getters, nested visitor and wrong-thread tests in Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp. Depends on T025.
- [X] T028 [US2] Implement ordinary AddComponent admission/due boundary and bounded operation buffering in Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp and PlayComponentState.cpp; new additions cannot join the current cohort. Constraints: "creation, boundary and operation sequences never wrap; exhaustion rejects before publication"; "4096 commands, 4 MiB Framework metadata, 8 MiB requested native bytes and 64 KiB per native object remain aggregate caps". Depends on T026, T027.
- [X] T029 [US2] Integrate component BeginFrame/Prepare/Start before game OnFrame at the existing managed OnTick boundary in Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp and PlayComponentDispatcher.cpp; do not add EngineRuntime phases. Depends on T028.
- [X] T030 [US2] Implement Reference/GetOwnerRef/GetKey/FindOwner/GetWorld/GetLevel/GetLevelManager/Input in Framework/Source/GameFramework/Private/PlayComponent.cpp; owner borrow remains Ready-only and getters retain effective component issuer. Depends on T029.
- [X] T031 [US2] Apply tagged issuer validation through Framework/Source/GameFramework/Private/PlayLevelManager.cpp, PlayWorldState.cpp and PlayApplication.cpp; validate both component and owner on every saved/reacquired facade. Constraints: "borrowed access expires with its callback and validates both captured issuer and current outer issuer". Depends on T030.
- [X] T032 [US2] Implement RequestRemoveComponent/RequestRemove, pre-reserved Ending, idempotent cause and safe pending cancellation in Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp and PlayComponentDispatcher.cpp. Constraints: "owner-local keys remain reserved until certified native reaping". Depends on T031.
- [X] T033 [US2] Implement desired/actual component update flags and frozen creation-order traversal in Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp; owner updateEnabled only gates owner, removed peers are skipped. Constraints: "updateEnabled defaults to false"; "component phases are Pending, Prepared, Ready, Ending, Retiring; Prepared maps to public Pending". Depends on T032.
- [X] T034 [US2] Implement certified retiring/reaping and generation-qualified key release in Framework/Source/GameFramework/Private/PlayComponentState.cpp; repeated same-key add during Ending rejects and stale refs never bind the replacement. Depends on T033.
- [X] T035 [US2] Extend Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp and PlayLookupInputTests.cpp for zero-delta lifecycle progress, borrow Use unwinding and constructor/binder exception rollback. Depends on T034.
- [X] T036 [US2] Register the new access/mutation sources in Scripts/Build/JetEngineModules.psd1 and preserve negative compile controls in Framework/Source/GameFramework/Tests/Contracts/invalid-component-native.cpp and invalid-component-unbound.cpp. Depends on T035.
- [X] T037 [US2] Run the focused GameFramework/public-contract suite using Tests/Validation/run-validation.ps1 and verify no component command authority survives removal; record actual evidence in specs/014-playobject-components/evidence/runtime-mutation.md. Depends on T036.

## Phase 5: User Story 3 — Lifecycle, ownership and certified close (P1)

**Goal**: Extend complete startup/close/failure sequencing across owners and components without replay or premature native release.

**Independent test / checkpoint**: All hooks/failures and owner/Level/session closure satisfy exact once-only and Stop-before-Release; surface reload preserves identity.

- [X] T038 [P] [US3] Write startup order, initial Ready exception, dynamic failure, root failure, candidate commit/rollback and independent peer-update tests in Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp. Depends on T037.
- [X] T039 [P] [US3] Write each hook exception, unsafe/safe native cleanup, owner/root Entity ownership, terminal exhaustion and retry-without-replay tests in Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp. Depends on T037.
- [X] T040 [US3] Complete initial Compose/graph/Prepare/BeginPlay/Start/publication ordering and initial-vs-dynamic failure policy in Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp and PlaySessionAdapter.cpp; no public early publication. Depends on T038, T039.
- [X] T041 [US3] Carry component candidate/cleanup ceilings and staged intent cancellation through Framework/Source/GameFramework/Private/PlayApplication.cpp, PlaySessionAdapter.cpp and PlayLevelManager.cpp; component self-removal cannot recover rights through game getters. Depends on T040.
- [X] T042 [US3] Implement finite global Stop passes (owner first, child-first/reverse components) before any Release in Framework/Source/GameFramework/Private/PlayDispatcher.cpp and PlayComponentDispatcher.cpp. Depends on T041.
- [X] T043 [US3] Implement child-first component Release with root last, then owner Release; root wrapper must never destroy borrowed root Entity, in Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp and PlayDispatcher.cpp. Depends on T042.
- [X] T044 [US3] Integrate result versus releaseReady, retained owner/provider/native state, safe-point disposal and no Tick/extraction/flush on unsafe drain in Framework/Source/GameFramework/Private/PlaySessionAdapter.h and PlaySessionAdapter.cpp. Depends on T043.
- [X] T045 [US3] Update low-ceiling/root/counter fixtures in Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp, PlayCloseFailureTests.cpp and PlayLevelManagerAccessTests.cpp for component-aware reserves without weakening old failure meaning. Constraints: "terminal reserve is R = 2*(maxObjects+maxComponents)+8+3*maxLevels using checked arithmetic". Depends on T044.
- [X] T046 [US3] Extend Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp and project lifecycle tests to prove surface reload preserves components while owner/Level/World/session replacement expires only its scope. Depends on T045.
- [X] T047 [US3] Register sources and run GameFramework/EngineRuntime focused selections through Tests/Validation/run-validation.ps1; record once-only close and retained-failure evidence in specs/014-playobject-components/evidence/lifecycle.md. Depends on T046.

## Phase 6: User Story 4 — Spatial component graph (P2)

**Goal**: Add same-owner attachment with checked TRS KeepWorld, bounded result observation and explicit subtree removal.

**Independent test / checkpoint**: Root/two branches/grandchild move correctly; cycles/foreign/shear/conditioning reject unchanged; token eviction and removal policies are explicit.

- [X] T048 [P] [US4] Write native KeepLocal/KeepWorld, rotated nonuniform shear rejection, reflection/exact-zero versus tiny-nonzero scale/conditioning and atomic-failure cases in Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp; retain old EntityHierarchyTests semantics. Depends on T047.
- [X] T049 [P] [US4] Write component root/parent ownership, pending forward graph, queued-outcome/eviction, parent close and cascade/reject-child cases in Framework/Source/GameFramework/Tests/SceneComponentTests.cpp. Depends on T047.
- [X] T050 [US4] Add World::TryReparent and engine-owned rule in Engine/Source/Runtime/World/Public/World.h; implement PlacementReparent.h and PlacementReparent.cpp with binary64 rcond>2^-17, pair dot<=2^-16, reconstruction tolerance and deterministic reflection/zero axes from contracts/scene-rendering.md. Depends on T048, T049.
- [X] T051 [US4] Implement SceneComponent root wrapper/ordinary Entity binding, copied local/world reads, same-frame transform writes and Compose-only builder SetScenePlacement in Framework/Source/GameFramework/Private/SceneComponent.cpp and PlayComponentState.cpp. Constraints: "ordinary scene parent defaults to @root and must belong to the same owner"; "local placement is finite TRS with a unit quaternion; initialize math values explicitly"; "root key is @root; its Entity is borrowed from owner and cannot be independently removed". Depends on T050.
- [X] T052 [US4] Implement AttachTo validation/queued apply in Framework/Source/GameFramework/Private/SceneComponent.cpp and PlayComponentState.cpp; preserve old SetParent/ClearParent behavior and reject foreign/root/cycle/Ending participants. Depends on T051.
- [X] T053 [US4] Implement monotonic topology tokens, conflict rejection, eviction, parent cancellation and owner QueryComponentOperation in Framework/Source/GameFramework/Private/PlayComponentState.cpp and Public/PlayObject.h; Ending-target status requires no target borrow. Constraints: "topology states are Queued, Succeeded, Failed, Cancelled; one pending operation per scene component"; "a new accepted operation evicts the previous terminal result; stale tokens never name a replacement". Depends on T052.
- [X] T054 [US4] Implement same-owner attachment descendants, including Pending children, for explicit Cascade and atomic RejectChildren in Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp and PlayComponentDispatcher.cpp. Depends on T053.
- [X] T055 [US4] In Engine/Source/Runtime/World/Private/PlacementReparent.cpp reject unexpected outstanding settlement capture, settle placement for apply-time KeepWorld and preserve logical pose on rejection; verify the existing fenced PrepareWorld boundary in Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp and queued apply in Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp without exposing its executor. Depends on T054.
- [X] T056 [US4] Extend Engine/Source/Runtime/EngineRuntime/Tests/TransformSettleTests.cpp and Framework/Source/GameFramework/Tests/SceneComponentTests.cpp for same-frame values, parent movement before apply and cancel-after-close. Depends on T055.
- [X] T057 [US4] Register World helper/test and scene sources in Scripts/Build/JetEngineModules.psd1; update Engine/Source/Runtime/World/README.md with the separate checked operation and unchanged legacy semantics. Depends on T056.
- [X] T058 [US4] Run World/GameFramework/EngineRuntime selections via Tests/Validation/run-validation.ps1 and record numerical/graph evidence in specs/014-playobject-components/evidence/scene-attachment.md; no affine-storage or forbidden Forge helper shortcut. Depends on T057.

## Phase 7: User Story 5 — Built-in mesh and camera adapters (P2)

**Goal**: Use generic components to render independent mesh parts and select a camera without changing renderer ownership or legacy meaning.

**Independent test / checkpoint**: Four mesh parts and one camera, local/owner visibility, shared tuples, explicit camera selection/removal and old visual compatibility pass.

- [X] T059 [P] [US5] Write pair selection, shared asset/tuple cap, hide/show content restoration, owner/local visibility and old root-visual coexistence tests in Framework/Source/GameFramework/Tests/MeshComponentTests.cpp. Depends on T058.
- [X] T060 [P] [US5] Write camera lens/pose validation, no implicit takeover, candidate selection, active removal, empty-scene and old view compatibility tests in Framework/Source/GameFramework/Tests/CameraComponentTests.cpp. Depends on T058.
- [X] T061 [US5] Implement StaticMeshComponent settings and Get/SetVisual, SetMesh/SetMaterial conveniences, ClearVisual/SetVisible/GetVisualStatus in Framework/Source/GameFramework/Public/StaticMeshComponent.h and Private/StaticMeshComponent.cpp; missing opposite selection rejects unchanged. Depends on T059, T060.
- [X] T062 [US5] Extend aggregate tuple reservation and effective drawable state in Framework/Source/GameFramework/Private/PlayVisuals.cpp and PlayComponentState.cpp; include legacy visuals plus all mesh components under the existing 64-tuple ceiling. Depends on T061.
- [X] T063 [US5] Route mesh Entity extraction/readiness through existing World values and services in Framework/Source/GameFramework/Private/StaticMeshComponent.cpp and PlayVisuals.cpp; hide preserves selection, owner legacy setters affect only the compatibility lane. Depends on T062.
- [X] T064 [US5] Implement CameraSettings/GetPerspective/SetPerspective and PlayWorld SetCamera/ClearCamera in Framework/Source/GameFramework/Public/CameraComponent.h, PlayWorld.h and Private/CameraComponent.cpp; finite 0<FOV<pi and 0<near<far, no automatic selection. Depends on T063.
- [X] T065 [US5] Translate selected camera Entity/lens in Framework/Source/GameFramework/Private/PlayVisuals.cpp and PlayWorldState.cpp; stage only private Host main-startup selection, reject public global camera changes under candidate/cleanup ceilings, clear invalid targets and keep native ViewpointDesc unchanged. Depends on T064.
- [X] T066 [US5] Extend Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp and Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp for four part instances, camera scope/empty view and unchanged render snapshot contents. Depends on T065.
- [X] T067 [US5] Extend Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp and Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp for component claims/display-ready, held packet/fence lifetime and no per-component Asset scope. Depends on T066.
- [X] T068 [US5] Register adapter/test sources in Scripts/Build/JetEngineModules.psd1 and preserve old renderer/graphics module edges; no new material slots/shader format or native pointer exposure. Depends on T067.
- [X] T069 [US5] Run World/RenderCore/Renderer/GameFramework selections via Tests/Validation/run-validation.ps1; retain old API/profile comparison and scope of visual observations in specs/014-playobject-components/evidence/mesh-camera.md. Depends on T068.

## Phase 8: User Story 6 — Versioned data authoring (P2)

**Goal**: Cook/load component graphs using real codecs and a versioned format while preserving old source/wire semantics.

**Independent test / checkpoint**: Equivalent runtime/data compositions, zero constructors on malformed data, v1/v2 compatibility, canonical v3 vectors and guarded migration pass.

- [X] T070 [P] [US6] Write v3 owner/component/key/graph/lens/dependency/config-pool and runtime/data parity plus lying codec construct (invalid/foreign/wrong-type/pre-existing/extra admission) tests in Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp. Depends on T069.
- [X] T071 [P] [US6] Extend Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp for v3 nested scene/camera normalization and unchanged custom numbers; move unknown-version rejection from 3 to 4 while retaining 1/2. Depends on T069.
- [X] T072 [US6] Add explicit ComponentTypeCodec descriptors in Framework/Source/SceneFramework/Public/ComponentTypeCodec.h and extend WorldTypeRegistry.h and WorldTypeRegistry.cpp; runtime ClassInfo and source codec registration remain distinct. Constraints: "type keys are ASCII [a-z][a-z0-9_.-]{0,95}; dataVersion is a positive supported integer". Depends on T070, T071.
- [X] T073 [US6] Extend Framework/Source/SceneFramework/Public/LevelDocument.h and Private/CookedLevelDocument.cpp with strict v3 component/viewpoint records; reject object.visual mixing, reserved/duplicate keys, invalid graph, unsupported versions and undeclared assets. Constraints: "key is ASCII [a-z][a-z0-9_]{0,63}; @-prefixed keys are reserved"; "ordinary scene parent defaults to @root and must belong to the same owner"; "local placement is finite TRS with a unit quaternion; initialize math values explicitly". Constraints: "a v3 saved camera target must be an explicitly declared camera component of its named owner". Validate the target before constructors. Depends on T072.
- [X] T074 [US6] Extend Framework/Source/SceneFramework/Private/PreparedLevel.h and PreparedLevel.cpp for charged component/config/graph arrays, type-aware pure checks and declared expansion before construction; do not predict arbitrary OnCompose code. Constraints: "each custom data block is at most 16 KiB and depth 8; owner plus component custom data is at most 512 KiB per Level"; "canonical document is at most 1 MiB, depth 16 and 131072 nodes; all preparation owners share the existing 4 MiB plan pool". Depends on T073.
- [X] T075 [US6] Add default-compatible StartupViewSelection/PopulateWithViewSelection, ComposeObject and CompositionRequirements in Framework/Source/GameFramework/Public/Host/PlayLevelContent.h; old providers delegate to Populate/PopulationRequirements and add mandatory root counts exactly once. Depends on T074.
- [X] T076 [US6] Integrate charged created-owner mappings and Host ComposeObject in Framework/Source/SceneFramework/Private/PreparedLevel.cpp, LevelContentSession.cpp and Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp; admit source order then builder SetScenePlacement for forward parents before owner OnCompose, bind camera key after Start, and validate each codec construct result as exactly one fresh matching owner/key/ClassInfo admission and preserve zero population in preload Loaded. Depends on T075.
- [X] T077 [US6] Register jet.scene/jet.mesh/jet.camera codecs and copied component descriptors in Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp, LevelStreamingApplication.cpp and Public/Host/LevelStreamingApplication.h; explicit Level.dependencies covers all new component assets. Depends on T076.
- [X] T078 [US6] Update Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp and WorldLevelCooker.cpp for version dispatch, nested TRS/camera float normalization, v2/v3 initial streams and semanticVersion=3 hashing; preserve JETCOOK2/JETCOOK1 envelopes and old vectors. Depends on T077.
- [X] T079 [US6] Extend Tests/Integration/WorldLevelWireOracle.py and Engine/Source/Runtime/Asset/Tests/WorldLevelEnvelopeTests.cpp with v3 golden/corrupt nested DVAL cases; keep component semantics out of Asset and retain exact old vectors. Depends on T078.
- [X] T080 [US6] Add optional --schema 3 to new-level/create-starter in Framework/Source/Programs/WorldLevelTool/Private/Main.cpp and AuthoringOperations.h and AuthoringOperations.cpp; no-flag output/default behavior stays unchanged. Depends on T079.
- [X] T081 [US6] Extend Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp for explicit in-place migrate-level dry-run/preimages/receipt/apply/resume/rollback, stable IDs, materialized visual dependencies, conflicting legacy_visual/legacy_camera keys, v1/v2 cross-operation replay rejection and user edit preservation. Depends on T080.
- [X] T082 [US6] Implement migrate-level --source --schema 3 using operation-isolated schema-2 LevelUpgradeV3 plans/receipts/journals in Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.h, AuthoringOperations.cpp and Main.cpp plus Scripts/Build/PrepareComponentMigration.ps1; retain v1 World validators, materialize legacy visual dependencies and never apply to production source automatically. Depends on T081.
- [X] T083 [US6] Add real pure health/lifetime component codecs to Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp and Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp; extend Host/ContentCheck.h so both project checkers remain gameplayConstructors=0. Depends on T082.
- [X] T084 [US6] Create Tests/Integration/component-cooker.ps1 with isolated valid/malformed/cancel/preload/migration cases and bind its Windows/Android fixture entries in Tests/Validation/JetEngineValidation.psd1; register all semantic/host test sources in Scripts/Build/JetEngineModules.psd1. Depends on T083.
- [X] T085 [US6] Run SceneFramework/WorldLevelTool/project codec/cooker/wire controls through Tests/Validation/run-validation.ps1 and component-cooker.ps1; record v1/v2/v3 and real-codec provenance in specs/014-playobject-components/evidence/authored-components.md. Depends on T084.

## Phase 9: User Story 7 — Independent consumers and platform delivery (P2)

**Goal**: Demonstrate reusable user extension and truthful bounded/platform behavior in two production consumers.

**Independent test / checkpoint**: Two independent custom types on two owner classes each, real 100-cycle/four-mesh/camera runs, exact census/capacity and selected Windows/Android observations.

- [X] T086 [P] [US7] Write reuse/default-composition/events/removal/limit tests in Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp using the project-owned health type and both owner classes. Depends on T085.
- [X] T087 [P] [US7] Write duration/self-removal/reuse/zero-delta/surface and owner-close tests in Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp using lifetime type and both owners. Depends on T085.
- [X] T088 [US7] Extend copied PlayContentStatistics and actual store census in Framework/Source/GameFramework/Public/PlayTypes.h, Private/PlayLevelManager.cpp and PlayComponentState.cpp; total includes roots/retiring, pending includes Prepared, old resource fields retain meaning. Depends on T086, T087.
- [X] T089 [US7] Append default-false componentProbe to Engine/Source/Runtime/EngineRuntime/Public/LevelTransitionTypes.h and propagate through Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.h and LauncherProjectBootstrap.cpp plus FoundationHost/JetEngineApp.cpp; use JETENGINE_COMPONENT_PROBE/debug.jetengine.component_probe, reject simultaneous legacy resource probe. Depends on T088.
- [X] T090 [P] [US7] Add opt-in Projects/Sandbox/Source/Sandbox/Private/SandboxComponentProbe.cpp and select it in SandboxLevelStreamingApplication.cpp; implement public-API-only 100-cycle/four-parts/camera/Level/surface scenario and bounded actual census witnesses. Depends on T089.
- [X] T091 [P] [US7] Add opt-in Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponentProbe.cpp and select it in ContentValidationLevelStreamingApplication.cpp; use its different custom capability through the same public path, never copy dispatcher internals. Depends on T089.
- [X] T092 [US7] Add Projects/Sandbox/Content/Levels/ComponentsEntry.jetlevel and its .meta plus Projects/ContentValidation/Content/Levels/ComponentsEntry.jetlevel and its .meta; include them in each Project.psd1 AdditionalLevelRoots/catalogs while retaining original defaults and World migration inputs. Depends on T090, T091.
- [X] T093 [US7] Create Tests/Integration/ComponentEvidence.ps1 with positive/negative controls for duplicate hooks, incomplete cycles, identity rebinding, bogus final census, hash/profile drift, conflicting duplicate/cross-domain diagnostic parts, failure serial reuse and diagnostic loss; preserve existing PlayObjectEvidence/LevelStreamingEvidence behavior. Depends on T092.
- [X] T094 [US7] Create Tests/Integration/component-production-windows.ps1 with Debug default, fresh immutable output, selected artifact/profile binding, actual process/surface actions and property/env restore; synthetic controls and real run outcomes remain separate. Depends on T093.
- [X] T095 [US7] Create Tests/Integration/component-production-android.ps1 with explicit DeviceSerial/DeviceKind/AdbServerPort, package/ABI/bridge binding and property restore; never auto-select a device or infer physical hardware. Depends on T093.
- [X] T096 [US7] Register component probe/project tests/sources and fixture assessor controls in Scripts/Build/JetEngineModules.psd1 and Tests/Validation/JetEngineValidation.psd1; keep existing selections and fixture applicability intact. Depends on T094, T095.
- [X] T097 [US7] Run full selected Windows Debug/Release/Automation and Android Debug/Release native/fixture/compile-contract matrices through Tests/Validation/run-validation-matrix.ps1 and save actual scoped outcome index in specs/014-playobject-components/evidence/platform-matrix.md; stop for unavailable required device evidence rather than marking it passed. Depends on T096.
- [X] T098 [US7] Run both component production runners for both projects and assess real 100-cycle/mesh/camera/surface/unload/fence observations; record original hashed receipts and final census in specs/014-playobject-components/evidence/production.md, retaining all failed/inconclusive attempts. Depends on T097.

## Phase 10: Polish and cross-cutting closure

**Goal**: Reconcile actual evidence, current contracts, compatibility and every requirement; no speculative completion.

**Independent test / checkpoint**: All FR/SC/scenarios have real passing coverage in the agreed scope and no authored/generated/history boundary is weakened.

- [X] T099 Map FR-001–FR-044, SC-001–SC-010 and all 42 scenarios to named current cases/receipts in specs/014-playobject-components/evidence/traceability.md; distinguish targets, execution and device observations. Depends on T098.
- [X] T100 Complete actual Windows/Android aligned layout, RequestedBytes, config/capture/pool/census reports in specs/014-playobject-components/evidence/layout-accounting.md and verify unchanged aggregate budget semantics without raising limits. Depends on T099.
- [X] T101 Publish maintained component contract and integration descriptions in Docs/Architecture/Contracts/components.md, Docs/Architecture/Contracts/README.md, gameplay-lifecycle.md, rendering.md and level-management.md with current source authority links; do not rewrite accepted predecessor bodies. Depends on T100.
- [X] T102 Update Framework/Source/GameFramework/README.md, Framework/Source/SceneFramework/README.md, Engine/Source/Runtime/World/README.md and project READMEs for supported user authoring, root/v1 limitations, hooks and old compatibility. Depends on T101.
- [X] T103 Add a runnable user guide in Docs/Guides/component-authoring.md and link it from Docs/README.md; use checked Pending/Ready examples, explicit schema/camera/material limits and real project extension registration. Depends on T102.
- [X] T104 Execute specs/014-playobject-components/quickstart.md against a clean generated-output preparation and record actual repeatable command outcomes in specs/014-playobject-components/evidence/quickstart.md; no manual package mixing. Depends on T103.
- [X] T105 Run Tests/Documentation/verify-documentation.py, Tests/Architecture/verify-foundation-boundary.ps1 and verify-module-dependencies.ps1 with relevant negative controls; verify public headers/Forge/type/layout boundaries and ignored generated outputs. Depends on T104.
- [X] T106 Reconcile original eager/Legacy/LevelStreaming behaviors, v1/v2 vectors, new v3 receipts and accepted ADR scope in specs/014-playobject-components/evidence/compatibility.md; preserve historical Failed/Deferred/Inconclusive meanings. Depends on T105.
- [X] T107 Write specs/014-playobject-components/closure.md only after required gates really pass; list actual remaining exclusions/device limits and link source/profile/receipt provenance, with no invented FPS/thermal/peak claims. Depends on T106.
- [X] T108 After explicit feature closure, archive/remove only its ignored local selection .specify/feature.json using Docs/Guides/spec-kit-maintenance.md guidance and update specs/README.md history entry; preserve all other authored/local work. Depends on T107.

## Dependencies & Execution Order

### Phase and story graph

~~~text
Setup (G0) -> Foundational (G1 compile/accounting)
                 -> US1 -> US2 -> US3 -> US4 -> US5 -> US6 -> US7 -> Polish
~~~

US1 is the first functional MVP after the foundation. Runtime rollout also needs
US2/US3 mutation and close guarantees. US4 native math and US6 wire/host tests can
be authored from frozen contracts ahead of integration, but their production
wiring follows the explicit dependencies above. All shared dispatcher/state
mutations and all native builds run sequentially.

### Parallel execution examples per story

| Story | Independent tasks after prior checkpoint | Why safe |
| --- | --- | --- |
| US1 | T013 + T014; T023 + T024 after T022 | separate native test files / separate project modules |
| US2 | T026 + T027 | mutation versus permission cases in separate files |
| US3 | T038 + T039 | independent lifecycle and cleanup controls |
| US4 | T048 + T049 | World technical versus Framework graph cases |
| US5 | T059 + T060 | separate adapter test files |
| US6 | T070 + T071 | semantic versus host parser cases |
| US7 | T086 + T087; T090 + T091 after T089 | different project files; shared catalog integration remains sequential |

## Implementation Strategy

### MVP first

Close G0; establish the counted foundation and its layout/access controls; deliver
US1 with real project-owned types and checked lookup. Validate that checkpoint.
This demonstrates user extensibility without waiting for model import or an
editor, but does not waive later runtime/cleanup requirements.

### Incremental delivery

Integrate mutation, full lifecycle, scene graph, built-in adapters and authored
composition in the listed order. Run each independent oracle at its checkpoint.
Then prove cross-platform/native plus real production behavior, and reconcile all
requirements. Do not mark closure because unit tests or syntax alone pass.

### Counts and coverage

Total tasks: 108. Story task counts: US1=13, US2=12, US3=10, US4=11, US5=11, US6=16, US7=13.
Setup/foundation and polish have no story labels. All 23 field/budget constraints
from data-model.md are quoted at their relevant implementation steps.

The following contract-to-story links supplement the spec-quality coverage table:

| Contract | Stories |
| --- | --- |
| component-api.md | US1, US2, US5 |
| lifecycle-access.md | US1, US2, US3 |
| scene-rendering.md | US4, US5 |
| level-format.md | US6 |
| validation.md | US7 and final closure |

No task authorizes sending messages, publishing source, deleting original content
or changing accepted history. Runtime behavior starts only after the explicit
architecture gate is satisfied.
