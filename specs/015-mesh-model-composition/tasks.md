---
description: "Dependency-ordered Feature 015 implementation tasks"
---

# Tasks: Mesh sections, material slots and model composition

**Created**: 2026-11-12
**Input**: [spec.md](spec.md), [plan.md](plan.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts](contracts/README.md) and
[quickstart.md](quickstart.md).
**Prerequisites**: Constitution 4.0.0, the maintained runtime contracts and the actual
affected-owner acceptance of [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
before dependent implementation.
**Status**: Generated execution backlog; all105 tasks are intentionally unchecked.
ADR-0028 was Accepted on 2026-11-12 under the later owner review-and-finalize
instruction. Creating this backlog did not supply approval. All105 markers stay
unchecked: ordered baseline/traceability verification and implementation work
have not been executed by the acceptance action.

**Tests**: Included because the spec explicitly requires the six independent test
journeys, negative/capacity cases, compatibility and platform/lifecycle evidence
(FR-027/033/036, SC-001..009, Constitution VI). Tests target contract invariants,
not replicas of implementation. Write relevant tests first and observe semantic
failure with compilable fixtures; passing a compile-only probe is separate evidence.

**Organization**: Four setup tasks, eight foundational tasks, six story phases in
spec priority order, then cross-cutting closure. Each checklist entry names exact
repository-relative target files, dependencies and its story where applicable.
A missing target file is a planned new file in its stated owning module.

## Format: `[ID] [P?] [Story] Description`

- Every task is `- [ ] Tnnn [P?] [USn?] ...`; IDs follow execution order.
- [US1]..[US6] refer to the spec; setup/foundation/polish have no story tag.
- [P] permits concurrent FILE AUTHORING only after listed dependencies are complete
  and write sets are disjoint. It does not permit simultaneous shared native
  builds, cooker staging, Windows apps or device execution.
- All source changes require the approval/synchronization gate even if they have
  [P]. Read-only baseline/traceability authoring alone may precede acceptance.
- Dependency lists name direct prerequisites; transitive prerequisites still apply.
  Unmarked tasks sharing a file run sequentially even across story phases.
- Keep existing Windows builds valid, compile public/foundation changes on Android
  too, and use proportional affected checks at each changed contract.
- No new module edge, Core policy, Forge capability, GC/reflection or source
  importer. Renderer receives immutable technical values, never model/gameplay graphs.

## Path Conventions

All file paths below are relative to the repository root. New typed headers,
native test cases, source assets and Feature015 evidence summaries are explicit
implementation targets. Authored .jetsrc/.jetmodel/.jetlevel and .meta sidecars stay source;
cook/cache/raw evidence stays under ignored generated roots.

Model identity follows the current HostFilePath SidecarPath rule:
House.jetmodel -> House.jetmodel.meta. jetasset/1 names the format inside that
sidecar, not a new filename extension.

T001 records the original baseline; acceptance-time documentation/profile hashes
are recorded again after authorized synchronization without rewriting old records.
Raw output provenance is never reconstructed from an authored Markdown claim.
No Failed/Deferred/Inconclusive result becomes Passed by checking a task.

Two confirmed requirements apply throughout: Windows + Android on explicitly
selected MuMu suffice for Feature015 acceptance (physical ARM64 later); every
used slot has a valid mesh default even if a model/instance will override it.


## Phase 1: Setup (shared preparation and architecture gate)

**Goal**: Freeze the old-input baseline and make approval/provenance explicit before any dependent source change.

**Independent Test / checkpoint**: Source/profile/suite inventories and requirement mapping exist; acceptance is actually recorded before the synchronization gate.

Read-only baseline and traceability can be authored before approval. No dependent source task can bypass the recorded-acceptance gate.

- [ ] T001 [P] Record the current native-input/toolchain/resource-profile hashes, old JETSCENE1/JETCOOK1/Level-v1..v3 golden-vector inventory and supported suite/matrix -List selections; preserve raw output under a fresh ignored Saved/Validation/015 root and do not call this runtime acceptance. Files: specs/015-mesh-model-composition/evidence/baseline.md.

- [ ] T002 [P] Create the expected FR-001..FR-038, SC-001..SC-009 and 30-scenario-to-oracle register, including both clarification answers and unknown/unexecuted evidence cells; preserve Failed/Deferred/Inconclusive semantics. Files: specs/015-mesh-model-composition/evidence/traceability.md.

- [ ] T003 Verify the existing 2026-11-12 owner acceptance and exact affected scope in ADR-0028 after T001/T002. Reuse its recorded review-and-finalize instruction; do not request approval again for unchanged scope or semantically edit the accepted body. If the contract changes, use a superseding ADR. Acceptance alone is not runtime evidence. Files: Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md. After: T001, T002.

- [ ] T004 After recorded acceptance, synchronize the ADR index, ownership/dependency/layer/lifecycle contracts, owning module READMEs and resource-profile terminology for versioned sections, complete selections, retained plans and the injected facade; distinguish accepted targets from implemented/verified behavior and preserve predecessor bodies and numeric ceilings. Record the accepted post-sync profile-byte hash separately if authorized terminology changes it; never rebind old receipts to new bytes. Files: Docs/Architecture/Decisions/README.md; Docs/Architecture/02-module-map.md; Docs/Architecture/03-dependency-rules.md; Docs/Architecture/04-runtime-lifecycle.md; Docs/Architecture/09-runtime-layers.md; Docs/Architecture/Contracts/README.md; Docs/Validation/resource-budgets.md. After: T003.

**Checkpoint**: T004 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 2: Foundational (blocking contract vocabulary and accounting)

**Goal**: Introduce approved value contracts, unsupported compatibility defaults and measurable layout guards; enable no new format or generic model mechanism without the relevant story implementation.

**Independent Test / checkpoint**: Windows and Android compile old compositions and new ordinary-header probes; old input behavior stays valid and the initial layout census is recorded.

Contract vocabulary/stubs are not completed features or the two-consumer proof. New semantic tests must compile before failing on missing behavior; do not count compiler errors as behavior coverage.

- [ ] T005 [P] Add bounded mesh slot/section descriptors and version dispatch declarations (JETCOOK3/envelope3, numeric tags6/7/DEPS); preserve legacy enum/encoder meanings and keep all new readers unsupported until their story implementation. Freeze 32 slots/sections, key[64], UUID[16] and section u32 field shapes. Required fields: "AssetId, ContentKey, digest; vertex/index data; 1..32 slots; 1..32 sections; direct material dependency rows". Constraint: "JETCOOK3, typed ranges/counts; immutable CPU view only while bytes retained". Files: Engine/Source/Runtime/Asset/Public/MeshSections.h; Engine/Source/Runtime/Asset/Public/CookedPayload.h. After: T004.

- [ ] T006 [P] Append the 16-byte RenderSelectionId {domain:u64,index:u32,generation:u32}; make zero-token legacy and nonzero-token/zero-legacy-field variants exclusive, preserve old aggregate initializers and reject mixed values; all-zero None is nondrawable clear/unbind with no resident entry, and prepared JETCOOK1 nodes retain the legacy-pair variant. Add no World/Framework/native pointer. Files: Engine/Source/Runtime/RenderCore/Public/RenderContent.h. After: T004.

- [ ] T007 Declare checked slot enumeration/origin/query/set/reset and validated-host settings, copied fixed 32-key/base/override state and presence mask; keep ordinary legacy settings callable, new behavior Unsupported until implemented, no borrowed plans and target native sizeof<=4096 B. Required fields: "variant, mesh ID/key/layout revision; 32 bounded copied slot keys, base materials + model-node presence mask, instance override IDs + instance presence mask; selected technical value". Constraint: "Native requested-byte charge; model/node defaults copied, no plan pointer; generic ComponentRecord remains compact". Files: Framework/Source/GameFramework/Public/StaticMeshComponent.h; Framework/Source/GameFramework/Public/PlayTypes.h. After: T005.

- [ ] T008 Declare the approved ModelDocument/ModelNode value vocabulary, non-owning provider/session/exact-Level/generation-qualified PreparedModelRef, PlayLevel lookup/CreateModel signatures and lower-owned describe/reserve/compose/cancel seats with compatibility Unsupported defaults; do not implement shared preparation/creation yet. Files: Framework/Source/SceneFramework/Public/ModelDocument.h; Framework/Source/GameFramework/Public/PreparedModel.h; Framework/Source/GameFramework/Public/PlayLevel.h; Framework/Source/GameFramework/Public/Host/PlayLevelContent.h. After: T007.

- [ ] T009 Declare IGameMeshSelectionAccess reserve/commit/cancel/release/reacquire tickets and optional initialization-context injection; keep IGameVisualStatus.Query read-only, add no Core result code and no Renderer->EngineRuntime edge. Renderer implementation will be called through an EngineRuntime-private adapter. Files: Engine/Source/Runtime/EngineRuntime/Public/GameContentStatus.h; Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h. After: T006, T005.

- [ ] T010 Add positive ordinary-header/legacy-initializer probes and expected-failure native/provider/World-access probes for the new values; fixture-only stubs must compile and fail semantically as Unsupported rather than treating compiler errors as behavior tests. Files: Framework/Source/GameFramework/Tests/Contracts/mesh-model-authoring.cpp; Framework/Source/GameFramework/Tests/Contracts/invalid-mesh-model-native.cpp; Framework/Source/GameFramework/Tests/Contracts/invalid-mesh-model-provider.cpp; Engine/Source/Runtime/RenderCore/Tests/RenderSceneBuilderTests.cpp. After: T008, T009.

- [ ] T011 Add initial and final aligned sizeof/RequestedBytes census hooks and independent tiny-limit controls for new fields, keys, reserved credits and World/packet values; retain ComponentRecord<=160 B, SceneMutationRecord<=64 B, 4 MiB metadata, 8 MiB native and the unique 4 MiB plan pool. Stop for representation correction if fit fails; no cap inflation or 8192/64 reduction. Files: Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp; Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp; specs/015-mesh-model-composition/evidence/layout-accounting.md. After: T010.

- [ ] T012 Register/prove authored source discovery and compile-contract inventory for the added files, run supported Windows/Android public compile/affected native checks sequentially, preserve raw initial census, and verify no new dependency/foundation capability or old-byte regression. Files: Scripts/Build/JetEngineModules.psd1; Tests/Validation/JetEngineValidation.psd1; specs/015-mesh-model-composition/evidence/foundation.md. After: T011.

**Checkpoint**: T012 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 3: User Story 1 — Render one mesh with multiple material regions (P1, MVP)

**Goal**: Render complete sectioned meshes with correct material mapping using one component/Entity and shared qualified geometry.

**Independent Test / checkpoint**: A three-section/three-slot mesh renders all triangles exactly once; cover disconnected/shared/unused slots, transforms, 32/33, invalid defaults and whole-component pending/failure.

Tests: the first four tasks are contract/property/negative controls requested by the spec. Run them before implementation and observe meaningful failures, then rerun after changes.

### Tests and prerequisite proof

- [ ] T013 [P] [US1] Add corrupt/golden tests for header/table/digest/DEPS, sorted bounded key decoding, default material kind/catalog validity and the clarified rule rejecting a used slot with no mesh default even if an override exists; exercise both exact32 and33. Required fields: "key[64], defaultMaterial AssetId". Constraint: "Unique sorted ASCII key; full 64-byte key is valid without NUL; used slot has nonzero valid material; unused may have zero". Files: Engine/Source/Runtime/Asset/Tests/MeshSectionsTests.cpp. After: T012.

- [ ] T014 [P] [US1] Add complete-selection tests for dedup, repeated materials, all-required Ready versus pending/failed slot, None, canonical legacy-model/plain-pair sharing and mixed/stale tokens and 64/65 entries; no per-section service tuple or partial pin/render success. Required fields: "domain/index/generation, exact mesh ID/key, used-slot mask, canonical material IDs/keys, resource indices, aggregate readiness". Constraint: "Up to 64 immutable complete selections per store; repeated material retained once; no Framework/Level pointer". Files: Engine/Source/Runtime/RenderCore/Tests/MeshSelectionTests.cpp. After: T012.

- [ ] T015 [P] [US1] Add one-item-per-Entity extraction and indexed firstIndex/count/material/batch tests, including >128 instances, complete readiness and no omitted/duplicate triangles; use the existing RHI range contract. Required fields: "firstIndex, indexCount, slotIndex, reserved0". Constraint: "Positive triangle range; sorted contiguous partition; slot index valid; no spatial/Entity identity". Files: Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp; Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp. After: T012.

- [ ] T016 [P] [US1] Generate deterministic valid/corrupt JETCOOK3 and JETMESH2 vectors with full64-byte non-NUL keys, unused zero/nonzero defaults and dependency-key changes; retain every unchanged old fixture recipe/vector. Files: Tests/Content/GenerateCookedFixtures.ps1; Tests/Content/test-cooked-fixtures.ps1. After: T012.

### Implementation and integration

- [ ] T017 [US1] Implement exact JETCOOK3/schema3/kind1/five-chunk decoding and safe borrowed typed views, overflow checks and the contiguous positive triangle partition; validate 32-slot/32-section bounds and default/DEPS rules without modifying JETCOOK1 or JETCOOK2 meanings. Files: Engine/Source/Runtime/Asset/Private/CookedPayload.cpp; Engine/Source/Runtime/Asset/Public/MeshSections.h. After: T013, T016.

- [ ] T018 [US1] Validate new typed dependencies/catalog kinds in sequential and captured-worker request paths, copy required validation metadata into charged work and reject mismatched ID/key/kind/digest before delivery; unused defaults are package edges rather than unconditional requests. Files: Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp; Engine/Source/Runtime/Asset/Private/ProjectContent.cpp. After: T017.

- [ ] T019 [US1] Implement host JETMESH2 parsing, --asset-manifest validation, canonical slot sorting/remap and sections, the exact JetMeshSectionsCook/1 key recipe and closed technical dependency output; keep the old parser/encoder/key route byte-identical. Files: Engine/Source/Programs/AssetCooker/Private/Main.cpp. After: T018, T016.

- [ ] T020 [US1] Cook independent old material sets first and sectioned mesh sets second; preserve the three-output rule for JETSCENE1 only, deduplicate shared dependency descriptors only on exact ID/key/digest/kind/path/size agreement, reject conflicts and stage the full closure transactionally. Files: Scripts/Build/CookLevelStreamingContent.ps1. After: T019.

- [ ] T021 [US1] Copy validated slot/section metadata once per qualified mesh into charged RenderCore storage before CPU bytes release; preserve AssetId+ContentKey geometry sharing across different material selections and enforce the existing <1 MiB store metadata guard. Files: Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp; Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h. After: T014, T018.

- [ ] T022 [US1] Generalize resident entries to complete immutable used-slot material vectors; retain geometry and each distinct material once, reserve all table rows transactionally, coalesce exact scope+selection claims and keep selections/resources/claims/pins independently capped at64. Required fields: "AssetScope, selection generation, claim generation". Constraint: "At most 64 live claims independently of selection count; no implicit claim per instance". Files: Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp; Engine/Source/Runtime/RenderCore/Public/ContentPin.h. After: T021.

- [ ] T023 [US1] Implement renderer-owned provisional selection reserve/commit/cancel/release/reacquire operations; reserve metadata/claim/resource-table credits, not future upload bytes, and ensure rollback releases only provisional ownership. Files: Engine/Source/Runtime/Renderer/Public/SceneRenderer.h; Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp. After: T022.

- [ ] T024 [US1] Implement the EngineRuntime-private writable adapter and inject it before gameplay into PlaySessionAdapter; validate current thread/session/device/scope, keep Query admission-free and retain the facade/store through checked teardown and packet drain. Files: Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp; Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp; Framework/Source/GameFramework/Private/PlayWorldState.h. After: T023, T009.

- [ ] T025 [US1] Store/copy the complete technical selection variant in World and extract exactly one settled item per drawable Entity; preserve source ordering, visibility gating and legacy content values without adding per-section Entities. Files: Engine/Source/Runtime/World/Public/World.h; Engine/Source/Runtime/World/Private/World.cpp. After: T015, T024.

- [ ] T026 [US1] Group by complete pinned selection, preflight all resources/pipelines/bindings before its first draw and use DrawIndexed(section.indexCount,section.firstIndex,0,instanceCount) in existing <=128-instance batches; suppress a not-ready whole component and never clip scene population. Files: Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp. After: T025, T022.

- [ ] T027 [US1] Implement validated-host sectioned settings, copied defaults, aggregate visual status and basic checked SetSlotMaterial for the single-component/shared-slot US1 oracles; wire ordinary component Prepare/show/internal-unbind/close to the new seat while keeping existing legacy single-material behavior and native requested-byte charging. Files: Framework/Source/GameFramework/Private/StaticMeshComponent.cpp; Framework/Source/GameFramework/Private/PlayVisuals.cpp; Framework/Source/GameFramework/Public/StaticMeshComponent.h. After: T026, T007.

- [ ] T028 [US1] Add direct jet.mesh/dataVersion2 configuration and opt-in Level-v4 direct-component preflight with bounded mesh-request/poll/layout-copy before constructors; validate every used mesh default, retain Level-qualified temporary settings through construction and allow unused slots without residency. Model declarations remain explicitly Unsupported until US4. Files: Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp; Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp; Framework/Source/SceneFramework/Private/PreparedLevel.cpp; Framework/Source/SceneFramework/Private/LevelContentSession.cpp. After: T027.

- [ ] T029 [US1] Enable source normalization/cooking for the direct-component-only Level-v4 slice, using kind5/semantic4 in the unchanged DVAL/key recipe; preserve no-flag schema2 and explicit schema3, old golden bytes and zero-constructor invalid-input checks. Files: Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp; Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp; Framework/Source/Programs/WorldLevelTool/Private/Main.cpp. After: T028, T020.

- [ ] T030 [P] [US1] Implement the opt-in real Sandbox sectioned-mesh content/entry and checker wiring with distinguishable material regions, shared/unused slots and a camera; use only public composition and technical contracts, not a renderer/project-name branch. Files: Projects/Sandbox/Content/Source/HouseShell.jetsrc; Projects/Sandbox/Content/Levels/MeshSectionsEntry.jetlevel; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp; Projects/Sandbox/Project.psd1. After: T029.

- [ ] T031 [P] [US1] Implement a distinct real ContentValidation sectioned assembly/entry and checker wiring using different authored geometry/material choices through the same APIs and cook path. Files: Projects/ContentValidation/Content/Source/AssemblyShell.jetsrc; Projects/ContentValidation/Content/Levels/MeshSectionsEntry.jetlevel; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp; Projects/ContentValidation/Project.psd1. After: T029.

- [ ] T032 [US1] Run the focused format/residency/extraction/render/direct-codec/public-header tests, cook both real entries and compile the affected Windows/Android graphs sequentially; observe both actual opt-in Windows renders/captures, record native one-item/mapping/sharing witnesses and aligned World/packet/native deltas against unchanged ceilings; later full matrix/MuMu acceptance stays open until US6. Files: specs/015-mesh-model-composition/evidence/us1.md; Tests/Validation/JetEngineValidation.psd1. After: T030, T031.

**Checkpoint**: T032 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 4: User Story 2 — Per-instance material overrides (P1)

**Goal**: Set/query/reset named slots independently with explicit precedence and atomic rejection.

**Independent Test / checkpoint**: Three mesh instances: only B changes/reset; cover instance>node>mesh origin, key reorder, rejected capacity/catalog/authority, accepted loading/failure and whole-component readiness.

Tests: the first three tasks isolate native state, public authoring and pinned failure behavior. Validated host fixtures exercise node-origin precedence without depending on the later model loader.

### Tests and prerequisite proof

- [ ] T033 [P] [US2] Add semantic tests using validated host-baseline fixtures (including ModelNode origin, without requiring the later model loader) for copied origins/presence masks, equal-valued node defaults and instance overrides (retain both layer presence masks), reset, shared/unused slots, stable key reordering and unchanged A/C/untargeted slots after a B mutation. Files: Framework/Source/GameFramework/Tests/MeshSlotOverrideTests.cpp. After: T032.

- [ ] T034 [P] [US2] Add ordinary-header positive and expected-failure slot access tests; verify bounded enumeration returns required count/written=0 with unchanged output and forbids expired/native/provider access. Register the positive/negative ordinary-header probe lists. Files: Framework/Source/GameFramework/Tests/Contracts/mesh-slot-authoring.cpp; Framework/Source/GameFramework/Tests/Contracts/invalid-mesh-slot-access.cpp; Tests/Validation/JetEngineValidation.psd1. After: T032.

- [ ] T035 [P] [US2] Test replacement while an old packet is pinned, metadata/claim exhaustion preserving the old choice, accepted later load/upload failure without fallback, and no partial section submission. Files: Engine/Source/Runtime/Renderer/Tests/MeshSelectionMutationTests.cpp. After: T032.

### Implementation and integration

- [ ] T036 [US2] Complete checked copy/enumeration/resolved-origin and per-key reset APIs around the US1 basic setter on the charged native state; maintain separate node/instance presence masks and copied base origin/fallback and unchanged rejected read buffers. Files: Framework/Source/GameFramework/Private/StaticMeshComponent.cpp; Framework/Source/GameFramework/Public/StaticMeshComponent.h. After: T033, T034.

- [ ] T037 [US2] Complete/harden the US1 selection transaction for all override/reset cases: check -> candidate resolution -> full logical/table/claim reserve -> complete World apply -> nonallocating commit and cancellation rollback; keep source assets/other instances immutable and distinguish immediate rejection from accepted later failure. Files: Framework/Source/GameFramework/Private/PlayVisuals.cpp. After: T036, T035.

- [ ] T038 [US2] Count hidden and occupied Ending desired selections in GF's64 logical reservation census; release L3 demands only when no other visible producer needs them, invalidate evicted IDs and reacquire fresh tokens before show/extraction. Files: Framework/Source/GameFramework/Private/PlayVisuals.cpp; Framework/Source/GameFramework/Private/PlayComponentState.cpp. After: T037.

- [ ] T039 [US2] Preserve all checked issuer/owner/Level/session/thread and allowed-state limits through slot methods and nested visitors; stale/Ending refs cannot target replacements, and Stop/Release only retain existing permitted final copied reads. Files: Framework/Source/GameFramework/Private/PlayComponentBorrow.cpp; Framework/Source/GameFramework/Private/PlayWorldState.cpp. After: T038.

- [ ] T040 [US2] Keep plain legacy GetVisual/SetVisual/SetMesh/SetMaterial behavior; reject SetVisual/SetMesh/ClearVisual on fixed-layout prepared/sectioned state (retain ordinary legacy clear), validate cold legacy-pair encoding before any draw and fail unsupported sectioned payloads without eager legacy-startup IO, isolate the legacy root lane and provide no implicit slot-wide material replacement or duplicate rendering. Files: Framework/Source/GameFramework/Private/StaticMeshComponent.cpp; Framework/Source/GameFramework/Private/PlayVisuals.cpp. After: T039.

- [ ] T041 [US2] Copy selected material/origin and failing slot/section/stage to bounded status observations; report Loading/Failed independently of gameplay Ready and restore content before drawable after safe eviction. Files: Framework/Source/GameFramework/Public/PlayTypes.h; Engine/Source/Runtime/EngineRuntime/Public/GameContentStatus.h; Framework/Source/GameFramework/Private/PlayVisuals.cpp. After: T040.

- [ ] T042 [US2] Decode initial direct-component materials as instance overrides, preserve stable key semantics under source ordering, and expose the validated baseline/origin hook for later model-node settings without introducing plan borrows. Files: Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp; Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp. After: T041.

- [ ] T043 [US2] Run named-slot, public compile, pinned-replacement, legacy and tiny-limit tests on both compiler graphs and record the three-instance oracle plus unchanged geometry count; full model origin integration is repeated in US4/US6. Files: specs/015-mesh-model-composition/evidence/us2.md; Tests/Validation/JetEngineValidation.psd1. After: T042.

**Checkpoint**: T043 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 5: User Story 3 — Shared resources and certified release (P1)

**Goal**: Preserve shared geometry/survivors and explain/retire actual remaining holds after logical destruction.

**Independent Test / checkpoint**: Use existing legacy assets or new sectioned selections across two Levels; remove one, then the final instance; distinguish preload/cache/preparation/packet/fence holds and compare only after certified drain/trim.

Tests: the first three tasks can use existing legacy content; final 12-model/100-cycle acceptance is deliberately deferred to US6.

### Tests and prerequisite proof

- [ ] T044 [P] [US3] Add coalesced-demand and cancel/ack tests across two Level scopes, including no objects with live preload data, deferred material/texture corruption rejected before delivery/upload even when an owner already exists, exact release charges and later legitimate reload after eviction. Files: Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp; Engine/Source/Runtime/Asset/Tests/AssetSessionServiceTests.cpp. After: T032.

- [ ] T045 [P] [US3] Add cross-Level sharing, repeated-material user counts, hidden eviction, stale token, independent64 claim/pin/entry pressure and real delayed-fence retirement controls; geometry survives while any qualified selection still uses it. Required fields: "existing ledger mask, exact entry generations, submission obligation". Constraint: "Pin whole selections; old bindings remain immutable through retirement; service outlives pin". Files: Engine/Source/Runtime/RenderCore/Tests/ContentPinTests.cpp; Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp. After: T032.

- [ ] T046 [P] [US3] Add bounded copied retention-reason and certified shutdown/surface-reload/device-reset tests with fixed last-relevant submission watermarks; prove zero owners/claims/packets and zero allocations are separate observations. Required fields: "asset/selection identity, reasons bitset, bounded counts, current/retiring bytes, submitted/completed watermark". Constraint: "Copied bounded observation, no raw pointer or guarantee that zero instances means freed bytes". Files: Engine/Source/Runtime/EngineRuntime/Tests/ContentRetentionTests.cpp. After: T032.

### Implementation and integration

- [ ] T047 [US3] Finalize distinct-material/geometry resource-user accounting across complete selections, all-required upload cancellation, old packet pins and fence-aware collection/trim; release no in-use native allocation and keep cache reuse separate from logical membership. Files: Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp; Engine/Source/Runtime/RenderCore/Public/ContentPin.h. After: T045.

- [ ] T048 [US3] Preserve coalesced requests and cancellation acknowledgement, scoped demand release, generation checks and byte charges; reclaim only eligible CPU cache nodes and allow later requests without a once-per-session loading promise. Files: Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp. After: T044.

- [ ] T049 [US3] Complete scope-union reconciliation and hidden reacquisition in the writable facade/renderer so one removed producer cannot drop a survivor's claim; keep temporary old/new generations bounded and reject pressure instead of overbooking. Files: Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp; Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp. After: T047, T048.

- [ ] T050 [US3] Add generation-qualified copied bitset/count/byte/watermark observations for Level/preload, preparation/cancellation, reusable cache, held packet and incomplete fence; several reasons may coexist and no raw pointer/global permission escapes. Files: Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h; Engine/Source/Runtime/Asset/Public/AssetSessionService.h; Engine/Source/Runtime/EngineRuntime/Public/GameContentStatus.h; Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp. After: T049, T046.

- [ ] T051 [US3] Expose the new copied reasons through current checked content/manager facades without broadening candidate/Stop/Release/global rights; preserve old statistics and finite diagnostics/loss behavior. Files: Framework/Source/GameFramework/Public/PlayTypes.h; Framework/Source/GameFramework/Private/PlayLevelManager.cpp; Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp. After: T050, T043.

- [ ] T052 [US3] Verify/fix direct Level-v4 effective population/preload requests so unused mesh defaults are catalog/key edges only; a data-only preload creates zero owners/components and a shared survivor Level remains resident after peer close. Files: Framework/Source/SceneFramework/Private/LevelContentSession.cpp; Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp. After: T051.

- [ ] T053 [US3] Integrate fixed-watermark packet/native drain, surface reload and checked failure retry with the new facade lifetime; do not wait for an advancing empty frame, infer completion from time, or destroy services while pins/leases remain. Files: Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp; Engine/Source/Runtime/EngineRuntime/Tests/ContentRetentionTests.cpp. After: T052.

- [ ] T054 [US3] Run scope/coalescing/pin/fence/holder/trim/reload tests and a two-Level shared-resource workload using current assets; record same-scoped baseline recovery with intentional holds identified and final certified shutdown, retaining failed attempts. Files: specs/015-mesh-model-composition/evidence/us3.md. After: T053.

**Checkpoint**: T054 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 6: User Story 4 — Reusable multi-part models (P2)

**Goal**: Author one model graph, instantiate it under one owner, and create prepared instances safely at runtime.

**Independent Test / checkpoint**: Use existing one-material meshes for a four-node shell/pivot/door/porch model; place it at least three times, alter only one instance, then validate graph/admission/close behavior without advanced materials.

Tests/proof: write the three contract test groups first. Project-private prototypes are intermediate real consumers, not the final authored workflow; the shared extraction gate must observe both before continuing.

### Tests and prerequisite proof

- [ ] T055 [P] [US4] Add native model/Level-v4 corrupt and golden tests for exact dependency sets, one owner, 1..63 nodes, forward parents, key collisions, required legacy material/virtual slot, mixed visual rejection and canonical legacy-pair render identity even inside a prepared model and immutable definition/config separation. Required fields: "kind6, semantic1, AssetId/key, name, ordered 1..63 nodes". Constraint: "No nested recipes/code factories; source root and identity checked; own direct DEPS only". Files: Framework/Source/SceneFramework/Tests/ModelDocumentTests.cpp. After: T032.

- [ ] T056 [P] [US4] Add semantic prepared-ref, Preparing/Prepared/Failed/NotFound lookup, stale/wrong-Level/thread/issuer, reserved-future-child accounting, creation after transient PreparedLevel disposal, shared two-Level claims and pending lease drain, constructor counters, exception/rollback and finite non-reentrant CreateModel tests, plus source-initial versus post-Ready runtime behavior admission with no owner hook replay; reject nonempty PlaySpawnDesc.visual before any factory. Required fields: "checked prepared ref, copied instance overlay, batch credits, owner creation identity, separate created-ref map and composition lease". Constraint: "Reserved before constructor; mutable per-instance block charged once; no reuse until cancel/compose/cleanup certified". Files: Framework/Source/GameFramework/Tests/PreparedModelTests.cpp. After: T032.

- [ ] T057 [P] [US4] Add host Model-v1/Level-v4 parsing/canonicalization tests, valid one-pivot new-model scaffold, legacy and sectioned node material forms, forbidden scene visibility/materials, parent/transform/override/unknown-field errors and unchanged old vectors. Required fields: "owner-local key, scene/mesh kind, parent or @root, local TRS; mesh visibility/ID, legacy singular material or sectioned keyed defaults". Constraint: "Unique owner keys, acyclic TRS tree; legacy virtual slot material; scene-only has no material/visibility fields". Files: Framework/Source/Programs/WorldLevelTool/Tests/ModelSourceTests.cpp. After: T032.

### Implementation and integration

- [ ] T058 [P] [US4] Implement an opt-in, project-private four-part model graph with existing checked composition and legacy mesh assets; prepare the real Sandbox opt-in for sequential execution at the consumer gate. This narrow consumer is a precursor proof, not final public model workflow evidence. Files: Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp. After: T032.

- [ ] T059 [P] [US4] Implement a distinct opt-in project-private assembly graph in the real ContentValidation application through existing component composition, with different geometry/material/default needs; prepare its real application entry for the sequential consumer proof. Files: Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp. After: T032.

- [ ] T060 [US4] Build and execute both narrow opt-in Windows application consumers sequentially, compile both Android graphs, and record distinct implemented model needs/lifecycle/resource traces before shared extraction. Do not count a declaration, synthetic double or future consumer as proof. Files: specs/015-mesh-model-composition/evidence/model-consumers.md. After: T058, T059.

- [ ] T061 [US4] Enable ModelDocument kind6 as a generic JETCOOK2/DVAL1 envelope in Asset/catalog/sequential/captured validation; validate sorted exact ID/key metadata without interpreting model nodes or creating a Framework dependency. Files: Engine/Source/Runtime/Asset/Private/CookedPayload.cpp; Engine/Source/Runtime/Asset/Private/ProjectContent.cpp; Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp. After: T060, T055.

- [ ] T062 [US4] Implement Model-v1 decode and exact direct DEPS = mesh IDs + singular legacy node.material + sectioned node.materials; enforce 1..128-byte UTF-8 name, stable keys, finite TRS/unit quaternion, implicit @root and no nested recipe/code factory. Files: Framework/Source/SceneFramework/Public/ModelDocument.h; Framework/Source/SceneFramework/Private/CookedModelDocument.cpp. After: T061.

- [ ] T063 [US4] Implement .jetmodel and jetasset/1 kind=model parsing, binary32 normalization and deterministic kind6/semantic1 cook; add minimal schema4 model-source discovery and new-model pivot scaffold without changing no-flag schema2 or schema3 behavior. Files: Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp; Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp; Framework/Source/Programs/WorldLevelTool/Private/Main.cpp. After: T062, T057.

- [ ] T064 [US4] Complete Level-v4 object.model, nodeOverrides, preparedModels and runtimeMaterials decoding/cooking; validate up to64 unique preparedModels/runtimeMaterials declarations subject to total catalog, up to63 unique node overlays and32 material keys/node, copied effective defaults, camera rules and all combined component keys before owner construction. Required fields: "existing object UUID/type/data/version/spawn; optional model asset; keyed node placement/visibility/material overrides; explicit extra components". Constraint: "Resolve exactly one model per owner, reject mixed model + legacy object.visual; reject duplicate keys across all declarations". Files: Framework/Source/SceneFramework/Public/LevelDocument.h; Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp; Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp. After: T063.

- [ ] T065 [US4] Separate exact packageDeps, preparation definitions/layouts and effective population/preload demands for version4; include runtime-only material choices and unused defaults in closure/keys without eager residency, preserve v1-v3 projection and keep preparedModels from creating owners. Files: Framework/Source/SceneFramework/Private/LevelContentSession.h; Framework/Source/SceneFramework/Private/LevelContentSession.cpp; Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp. After: T064, T054.

- [ ] T066 [US4] Implement one provider-owned PreparedModelStore in the existing unique 4 MiB pool with at most64 model and64 layout records, <=16 Level-generation claims and <=4 preparation owners; transfer/release claims and keep mutable instance maps outside immutable definitions. Required fields: "exact model ID/key, normalized node configs, referenced copied mesh layouts, expanded counts/native bytes; Level claim mask and generation". Constraint: "Immutable retained block from shared plan pool; no created-component map inside definition". Files: Framework/Source/SceneFramework/Private/PreparedModelStore.h; Framework/Source/SceneFramework/Private/PreparedModelStore.cpp; Framework/Source/SceneFramework/Private/PlanDecodeContext.cpp. After: T065.

- [ ] T067 [US4] Implement bounded request/poll/copy preparation and pure combined-graph expansion with TRS-only scene-pivot overlays and mesh-only visibility/material overlays: model nodes then explicit components, forward-parent binding, legacy singleton layout, instance>node>mesh resolution, exact native/component totals and zero-constructor rejection; dispose transient plans only after retained claims/settings transfer. Files: Framework/Source/SceneFramework/Private/PreparedLevel.cpp; Framework/Source/SceneFramework/Private/LevelContentSession.cpp; Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp. After: T066, T043.

- [ ] T068 [US4] Implement pure DescribePreparedModel, unique admission-lease reserve, finite checked ComposePreparedModel and certified finish/cancel through the GF-owned provider seat; supply registered SceneObject ClassInfo/factory without downward SF types or opaque arbitrary-graph callbacks. Files: Framework/Source/GameFramework/Public/Host/PlayLevelContent.h; Framework/Source/SceneFramework/Private/LevelContentSession.h; Framework/Source/SceneFramework/Private/LevelContentSession.cpp. After: T067.

- [ ] T069 [US4] Hold owner/root/all initially expanded component slots, native bytes, commands, overlay and map credits before the owner factory; integrate one-time consumption into existing admissions, include unbuilt credits in caps/statistics, cancel unused credits safely and do not double-charge later node creation. Files: Framework/Source/GameFramework/Private/PlayAdmission.cpp; Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp; Framework/Source/GameFramework/Private/PlayWorldState.h; Framework/Source/GameFramework/Private/PlayComponentState.h. After: T068, T056.

- [ ] T070 [US4] Implement checked PlayLevel FindPreparedModel/CreateModel and copied status values: Preparing lookup is status, create-before-Prepared InvalidTransition; unknown NotFound, stale Cancelled, wrong thread ThreadViolation and capacity failure are explicit. CreateModel v1 composes spatial nodes only; runtime behavior is added through the Ready owner in a later cohort. CreateModel performs no IO/source parsing and grants no new callback authority. Files: Framework/Source/GameFramework/Public/PreparedModel.h; Framework/Source/GameFramework/Public/PlayLevel.h; Framework/Source/GameFramework/Private/PlayWorldState.cpp. After: T069.

- [ ] T071 [US4] Compose only at the normal finite managed boundary before owner OnCompose; apply existing Prepare/Start/Stop-before-Release and reaping, exact owner/type/count checks, pending cancellation and failure containment. Keep a composition lease while unsafe cleanup or callback use remains; handles pin nothing. Required fields: "one PlayObject/root, component identities/node keys; copied per-component state". Constraint: "Existing Pending/Ready/Ending/Retiring rules; no new object table or World". Files: Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp; Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp; Framework/Source/GameFramework/Private/PlayDispatcher.cpp. After: T070.

- [ ] T072 [US4] Apply instance TRS/local visibility/material overlays only; forbid node rename/parent/type/mesh/removal in source overlays, preserve owner-local keys for checked lookup, copy settings into components and support legacy virtual material slot plus sectioned baselines. Files: Framework/Source/SceneFramework/Private/PreparedLevel.cpp; Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp; Framework/Source/GameFramework/Private/StaticMeshComponent.cpp. After: T071.

- [ ] T073 [US4] Author reusable House/Assembly .jetmodel + .jetmodel.meta pairs (jetasset/1 format) and Level-v4 model references in both real projects, include required legacy and sectioned forms and project behavior/camera components, and route both pure checkers through exactly the production preflight. Files: Projects/Sandbox/Content/Models/House.jetmodel; Projects/Sandbox/Content/Models/House.jetmodel.meta; Projects/ContentValidation/Content/Models/Assembly.jetmodel; Projects/ContentValidation/Content/Models/Assembly.jetmodel.meta; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp. After: T072.

- [ ] T074 [US4] Measure retained-store/source/provider/destructor/scratch/map/native/batch/World/packet costs on both compilers; prove separate unchanged 4 MiB Framework metadata, unique 4 MiB plan/config, 4 MiB transform capture and 8 MiB native ceilings, 160/64-byte records and <=4096-byte mesh target, including exact-limit/one-over and unsafe-close reservations. Files: Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp; Framework/Source/SceneFramework/Tests/PreparedModelLimitsTests.cpp; specs/015-mesh-model-composition/evidence/layout-accounting.md. After: T073.

- [ ] T075 [US4] Run model/source/public/graph/lease/admission/lifecycle tests on both graphs and both real code/checker paths; prove four-node repeated instances, independent root/pivot/material state, data-only preload, runtime prepared creation, old refs expired and no partial publication. Files: specs/015-mesh-model-composition/evidence/us4.md; Tests/Validation/JetEngineValidation.psd1. After: T074.

**Checkpoint**: T075 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 7: User Story 5 — Reliable authoring, cook and compatibility (P2)

**Goal**: Finish deterministic identity-preserving authoring/packaging, validation and failure recovery for user content.

**Independent Test / checkpoint**: Cook new and old content from isolated clean inputs, corrupt each boundary, repeat identical cook, move/duplicate/canonicalize model sources and verify no failure or implicit migration damages the last successful package.

Tests: author identity, package and compatibility controls before expanding tooling; no implicit/bulk schema4 migration is required.

### Tests and prerequisite proof

- [ ] T076 [P] [US5] Add model/source-pair canonicalize/move/duplicate tests with unchanged AssetId on move, fresh model ID on duplicate, technical refs preserved, referencer updates, path/case/symlink conflicts, interruption/source-edit guards and untouched v3 migration receipts. Files: Framework/Source/Programs/WorldLevelTool/Tests/ModelAuthoringOperationsTests.cpp. After: T075.

- [ ] T077 [P] [US5] Add exact closure/key/membership tests for mesh defaults (including unused nonzero), model legacy/default references, instance/runtime alternatives, initial Level refs and wrong/missing/mismatched/cyclic edges; assert package-only choices cause no demand. Files: Framework/Source/SceneFramework/Tests/ModelPackageTests.cpp. After: T075.

- [ ] T078 [P] [US5] Freeze old parser/default CLI/source bytes/keys/cook timestamps across Level-v1/v2/v3, JETSCENE1 and eager/Legacy/PlayObjects/LevelStreaming; exercise new unknown versions, stage-separated source/required-metadata zero-constructor failures and deferred cooked-payload rejection before upload and failed/interrupted publication preserving the previous package. Files: Tests/Integration/mesh-model-cooker.ps1. After: T075.

### Implementation and integration

- [ ] T079 [US5] Extend canonicalize/duplicate/move/validate to model sidecars/bodies and known project referencers, enforcing checked roots/identity/ordered nodes and existing guarded transactional source-pair publication; provide no bulk Level-v4 migration or automatic source rewrite. Files: Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp; Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp; Framework/Source/Programs/WorldLevelTool/Private/Main.cpp. After: T076.

- [ ] T080 [US5] Finalize exact direct sets, schema/key/version dispatch, closed technical+model+Level manifests and staged package validation; keep kind semantics in SF, generic integrity in Asset, and reject catalog/recipe caps instead of clipping or flattening dependencies. Files: Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp; Engine/Source/Runtime/Asset/Private/ProjectContent.cpp. After: T077, T079.

- [ ] T081 [US5] Integrate the two-pass technical catalog and model/Level cooking in both project descriptors/build staging on Windows/Android, bind the real project codec receipts before publish, preserve fresh-output/conflict recovery and default profiles, and deduplicate only exact shared dependency descriptors. Files: Scripts/Build/CookLevelStreamingContent.ps1; Scripts/Build/BuildWorldLevelTool.ps1; Projects/Sandbox/Project.psd1; Projects/ContentValidation/Project.psd1. After: T080, T078.

- [ ] T082 [US5] Add bounded mesh/model/owner/node/section/slot/field provenance through parser, codec, selection and cleanup errors, preserving distinct DataInvalid/Unsupported/CapacityExceeded/IoFailure/Cancelled/readiness meanings and existing diagnostic overflow/loss rules. Files: Framework/Source/SceneFramework/Private/CookedModelDocument.cpp; Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp; Framework/Source/GameFramework/Private/PlayComponentDiagnostics.cpp; Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp. After: T081.

- [ ] T083 [US5] Complete separate Feature015 cooker controls with valid fresh targets and corrupt source/cooked/identity/DEPS/capacity/transaction cases for both platforms, zero-constructor project preflight and repeat-cook byte/key/timestamp checks; preserve all failed attempts. Files: Tests/Integration/mesh-model-cooker.ps1; Tests/Content/test-cooked-fixtures.ps1. After: T082.

- [ ] T084 [US5] Register MeshModelCooker and MeshModelCookerAndroid plus relevant authored suite/public-contract sources in the current inventories, with explicit host-only/platform exclusions; verify -List selectors and old compatibility inventory without generating native source. Files: Tests/Validation/JetEngineValidation.psd1; Scripts/Build/JetEngineModules.psd1. After: T083.

- [ ] T085 [US5] Run the new cooker controls, both real project checkers and affected old compatibility/identity suites; record clean input hashes, old-byte equality, repeat output determinism and failure-preserved package evidence separately by platform/profile. Files: specs/015-mesh-model-composition/evidence/us5.md. After: T084.

**Checkpoint**: T085 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 8: User Story 6 — Independent users/projects and production evidence (P2)

**Goal**: Deliver the public authored workflow in both projects and prove pixel mapping, shared resources and certified release on Windows/MuMu.

**Independent Test / checkpoint**: Each project builds from clean authored inputs, uses its own >=4-node model, places12 copies across two Levels, runs100 settled cycles and produces independent scoped mapping/resource/visual/reload/shutdown evidence.

Evidence protocol controls precede probe/runners. New script names below are implementation targets and are not runnable yet. New fixtures never relabel Feature014 evidence.

### Tests and prerequisite proof

- [ ] T086 [US6] Define a new Feature015 evidence schema/assessor and adversarial self-tests for wrong/omitted/duplicate section, wrong origin, cross-instance leak, geometry multiplication, stale token, unexplained holds, GPU lag, lost/conflicting logs, provenance mismatch and uncertified shutdown and wrong validation-stage/constructor claims; never relabel Feature014 ComponentEvidence. Files: Tests/Integration/MeshModelEvidence.ps1. After: T043, T054, T085.

### Implementation and integration

- [ ] T087 [P] [US6] Replace the opt-in narrow Sandbox prototype path with the public prepared-model/source workflow and a separate Debug-only probe: six instances in main and six in a stream, >=4 nodes, per-slot/default/reset/pivot/visibility operations, post-Ready runtime behavior added in a later cohort without owner hook replay,100 ordered settled cycles and fixed-watermark drain; Release must declare probe unavailable. Files: Projects/Sandbox/Source/Sandbox/Private/SandboxMeshModelProbe.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp; Projects/Sandbox/Content/Levels/ModelsEntry.jetlevel; Projects/Sandbox/Content/Levels/ModelsStream.jetlevel. After: T086.

- [ ] T088 [P] [US6] Implement the independent ContentValidation counterpart using its different authored assembly/content and identical public API/protocol oracles including source-initial and post-Ready runtime behavior timing, with no engine project-name switch or private Sandbox implementation dependency. Files: Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationMeshModelProbe.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp; Projects/ContentValidation/Content/Levels/ModelsEntry.jetlevel; Projects/ContentValidation/Content/Levels/ModelsStream.jetlevel. After: T086.

- [ ] T089 [P] [US6] Implement the Windows runner with Project All/per-project, Debug instrumentation, fresh output, self-test mode, selected-app capture provenance, real packet/submission/retirement/shutdown witnesses and restored process environment; preserve failed/inconclusive attempts. Files: Tests/Integration/mesh-model-production-windows.ps1. After: T087, T088.

- [ ] T090 [P] [US6] Implement the Android/MuMu runner with explicit current DeviceSerial/DeviceKind/AdbServerPort, package/install/run provenance, self-tests that never contact devices, surface-reload and fixed-watermark drain; report Release probe limitation and no physical ARM64/OS TERM/INIT claim. Files: Tests/Integration/mesh-model-production-android.ps1. After: T087, T088.

- [ ] T091 [US6] Register MeshModelWindowsEvidence/MeshModelAndroidEvidence self-test fixtures, probe compile tests and both real production opt-ins; enumerate full updated native/fixture/project/config/profile coverage and bind new source/resource-profile/artifact hashes. Files: Tests/Validation/JetEngineValidation.psd1; Projects/Sandbox/Source/Sandbox/Tests/SandboxMeshModelProbeTests.cpp; Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationMeshModelProbeTests.cpp; specs/015-mesh-model-composition/evidence/platform-matrix.md. After: T089, T090.

- [ ] T092 [US6] Run both new assessor/runner self-test sets and malicious controls, public compile/boundary/module/governance fixtures and final exact-layout census; fix failures before freezing the acceptance inputs, without changing evidence labels or raising caps. Files: Tests/Integration/MeshModelEvidence.ps1; specs/015-mesh-model-composition/evidence/governance.md; specs/015-mesh-model-composition/evidence/layout-accounting.md. After: T091.

- [ ] T093 [US6] Execute the entire applicable Windows native inventory for both projects and all supported Legacy/PlayObjects/LevelStreaming configurations plus full platform fixtures; use sequential builds and immutable matching receipts, recording every selection and attempt. Files: Tests/Validation/run-validation-matrix.ps1; specs/015-mesh-model-composition/evidence/platform-matrix.md. After: T092.

- [ ] T094 [US6] Execute the entire applicable Android native inventory and full platform fixtures on the explicitly selected MuMu for both projects/profiles/configurations; keep compilation/package and device execution separate and freeze the same accepted source/toolchain/profile inputs. Files: Tests/Validation/run-validation-matrix.ps1; specs/015-mesh-model-composition/evidence/platform-matrix.md. After: T093.

- [ ] T095 [US6] Run both actual Windows project cases from fresh cooked inputs with the separate probe protocol; require12 instances/two Levels/100 settled cycles, baselines frozen before the first cycle with identical survivor/resource scope and no post-hoc exclusions, unchanged survivors, true GPU completion and certified final shutdown. Retain raw logs/artifact binding. Files: Tests/Integration/mesh-model-production-windows.ps1; specs/015-mesh-model-composition/evidence/production.md. After: T094.

- [ ] T096 [US6] Run both actual selected-MuMu project cases with explicit device/ADB parameters and the same fixed-baseline/no-post-hoc-exclusion oracles, real app/surface/submission observations and new immutable attempt directories; never promote emulator behavior to physical acceptance. Files: Tests/Integration/mesh-model-production-android.ps1; specs/015-mesh-model-composition/evidence/production.md. After: T095.

- [ ] T097 [US6] Inspect app-bound Windows and selected-MuMu captures for correct triangle/material regions, no duplicate/missing sections and isolated pivot/override effects in both projects; bind pixel captures to the exact case/artifacts and keep programmatic readiness distinct from observed pixels. Files: specs/015-mesh-model-composition/evidence/visual-observations.md. After: T096.

- [ ] T098 [US6] Run the quickstart from isolated clean caches for both projects/platforms, author a different valid model through public tooling without engine edits and repeat cook/place/create/override/close; record reproducible inputs/commands and failures rather than borrowing old cooked outputs. Files: specs/015-mesh-model-composition/quickstart.md; specs/015-mesh-model-composition/evidence/quickstart.md. After: T097.

- [ ] T099 [US6] Assess all four real project/platform cases against SC-001..SC-009 and the full inventoried selections; preserve explicit Debug/Release, native/device/visual and survivor/total-process limits, and leave missing/Failed/Deferred/Inconclusive legs open. Files: specs/015-mesh-model-composition/evidence/us6.md; specs/015-mesh-model-composition/evidence/traceability.md. After: T098.

**Checkpoint**: T099 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Phase 9: Polish and cross-cutting closure

**Goal**: Publish supported contracts/guides and close only the scope actually proven by all required gates.

**Independent Test / checkpoint**: Every FR/scenario/SC maps to observed evidence, all affected contracts match source, generated artifacts remain ignored and no historical result is rewritten.

Run only after all story checkpoints; documentation edits do not retroactively prove runtime gates.

- [ ] T100 [P] Write the supported section/slot/component and model authoring guide with default/override/reset semantics, legacy adapter, prepared runtime creation, package-vs-resident sets, cache/trim/holder explanations, errors and runnable source-to-package steps. Files: Docs/Guides/mesh-and-model-authoring.md; Docs/Guides/component-authoring.md; Docs/Guides/level-authoring-and-migration.md. After: T099.

- [ ] T101 [P] Reconcile implemented public interfaces, lifecycle/ownership/accounting, accepted ADR lineage, module READMEs, layer/module map and current contracts; describe only implemented behavior and keep every original approval/history record intact. Files: Docs/Architecture/Contracts/components.md; Docs/Architecture/Contracts/rendering.md; Docs/Architecture/Contracts/assets-and-resources.md; Docs/Architecture/Contracts/cooked-content.md; Docs/Architecture/Contracts/level-management.md; Docs/Architecture/09-runtime-layers.md. After: T099.

- [ ] T102 Audit the final native/Framework/plan/RenderCore/World/packet accounting and resource-profile bytes frozen after approved synchronization; verify generated cook/cache/evidence remain ignored and no authored source is replaced by generated output or stale receipts. Files: specs/015-mesh-model-composition/evidence/layout-accounting.md; Tests/Architecture/verify-generated-output.ps1; Docs/Validation/resource-budgets.md. After: T099.

- [ ] T103 Complete the observed FR-001..FR-038, 30 acceptance scenario and SC-001..SC-009 traceability and exact platform/visual/resource provenance, referencing raw immutable attempts; a task checkbox or quality checklist alone never proves delivery. Files: specs/015-mesh-model-composition/evidence/traceability.md; specs/015-mesh-model-composition/evidence/platform-matrix.md. After: T102, T100, T101.

- [ ] T104 Run documentation/link/protected-history and affected governance/foundation/module/compile-contract checks after final edits; re-run native selections only where new native/cook/build changes invalidate evidence, retaining every original attempt. Files: Tests/Documentation/verify-documentation.py; Tests/Architecture/verify-forge-math-governance.ps1; Tests/Architecture/verify-foundation-boundary.ps1; Tests/Architecture/verify-module-dependencies.ps1; specs/015-mesh-model-composition/evidence/governance.md. After: T103.

- [ ] T105 Create a scoped closure only after actual ADR acceptance, aligned fit, two-consumer proof, all required contract tests, full agreed matrix, four production cases, visual checks and clean-cache workflow pass; record remaining physical/OS/performance limits and preserve original failed evidence. Update navigation/history without changing predecessor markers. Files: specs/015-mesh-model-composition/closure.md; specs/README.md; Docs/README.md; Docs/Plans/engine-user-workflow-roadmap.md. After: T104.

**Checkpoint**: T105 is the phase exit. A phase label or task marker is not evidence of execution; keep blockers and actual limits visible.

---

## Dependencies & Execution Order

### Phase and story dependency graph

```text
T001 + T002 (read-only preparation)
  -> T003 (actual ADR acceptance gate)
  -> T004 -> Foundation through T012
  -> US1 through T032                       [MVP exit]
       -> US2 through T043
       -> US3 low-level tests; stats integration follows US2 -> T054
       -> US4 contract tests + two project-private prototypes
            -> T060 (two implemented consumers, before shared extraction)
            -> model format/preparation/store/runtime integration
                 + US2 override baseline + US3 resource projection
            -> US4 checkpoint T075
       -> US5 through T085
US2 + US3 + US5 checkpoints -> US6 protocol/production -> T099
  -> documentation/profile/trace/governance -> T105 (scoped closure only)
```

Default execution is ascending task order within phases. The graph permits only
the explicit ready-file authoring opportunities below; it does not imply every
story can be completed concurrently. Source APIs/storage are layered, so an
independent acceptance oracle is distinct from having no code dependency.

| Story | Entry / completion prerequisites | Independent oracle |
| --- | --- | --- |
| US1 | Foundation T012; finish T032 | Three-section mapping, shared/unused slots, one Entity and complete readiness without model/import |
| US2 | US1 T032; finish T043 | A/B/C isolation, origin/reset and atomic rejection with validated fixture settings |
| US3 | Tests after US1; facade integration after US2; finish T054 | Existing assets across two Levels, survivor sharing, explicit holder/drain/trim/reload |
| US4 | Tests/prototypes after US1; shared mechanisms after T060; integrated with US2/US3; finish T075 | Legacy-asset four-node model and prepared runtime creation with exact finite lifecycle |
| US5 | US4 T075; finish T085 | Fresh/deterministic cook, identity guards and unchanged old inputs/failed-package preservation |
| US6 | US2, US3, US5 checkpoints; finish T099 | Two distinct public authored workflows,12 instances/two Levels/100 cycles in four real platform/project cases |

### Within each story

Tests/proof precede their implementation. Value validation precedes service use;
service/table credits precede World publication; composition counts/bytes precede
constructors; native retirement follows actual pins/fences. Run native checks
sequentially once changes justify them. Expand to full agreed inventory in US6,
then repeat only selections invalidated by later relevant changes.

### Contract and requirement coverage

| Requirement group | Primary tasks | Main success criteria |
| --- | --- | --- |
| FR-001..005 | T013, T017, T021, T025, T026, T032 | SC-001,006 |
| FR-006..011 | T027, T033, T034, T037, T039, T043 | SC-002,006,009 |
| FR-012..017 | T055, T062, T064, T066, T069, T070, T071, T075 | SC-005,006,009 |
| FR-018..024 | T044, T045, T047, T050, T053, T054, T095, T096 | SC-003,004,009 |
| FR-025..032 | T019, T029, T063, T076, T080, T083, T085 | SC-006,007 |
| FR-033..034 | T011, T022, T069, T074, T092, T102 | SC-004,006 |
| FR-035..037 | T060, T086, T091, T093, T094, T097, T098, T100 | SC-008,009 |
| FR-038 | T003, T004, T010, T012, T104, T105 | SC-007,008 |

| Contract | User stories / task anchors |
| --- | --- |
| Mesh content | US1: T017, T019; US5: T080, T083 |
| Model authoring | US4: T063, T064, T067; US5: T079, T081 |
| Runtime and rendering | US1: T022, T024, T026; US2: T037; US4: T070 |
| Lifetime and validation | US3: T047, T050, T053; US4: T074; US6 and closure |

The baseline traceability task maps every one of the30 individual acceptance
scenarios to named native/fixture/production oracles, including the used-default
negative case and Windows/MuMu-only closure choice. Coverage tables here are
execution intent, not native/protocol Passed results.

## Parallel Example: US1

After T012 complete, the following independent write sets can be authored together:

```text
T013 -> Engine/Source/Runtime/Asset/Tests/MeshSectionsTests.cpp
T014 -> Engine/Source/Runtime/RenderCore/Tests/MeshSelectionTests.cpp
T015 -> Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp; Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp
T016 -> Tests/Content/GenerateCookedFixtures.ps1; Tests/Content/test-cooked-fixtures.ps1
```

After T029 complete, the following independent write sets can be authored together:

```text
T030 -> Projects/Sandbox/Content/Source/HouseShell.jetsrc; Projects/Sandbox/Content/Levels/MeshSectionsEntry.jetlevel; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp; Projects/Sandbox/Project.psd1
T031 -> Projects/ContentValidation/Content/Source/AssemblyShell.jetsrc; Projects/ContentValidation/Content/Levels/MeshSectionsEntry.jetlevel; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp; Projects/ContentValidation/Project.psd1
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Parallel Example: US2

After T032 complete, the following independent write sets can be authored together:

```text
T033 -> Framework/Source/GameFramework/Tests/MeshSlotOverrideTests.cpp
T034 -> Framework/Source/GameFramework/Tests/Contracts/mesh-slot-authoring.cpp; Framework/Source/GameFramework/Tests/Contracts/invalid-mesh-slot-access.cpp; Tests/Validation/JetEngineValidation.psd1
T035 -> Engine/Source/Runtime/Renderer/Tests/MeshSelectionMutationTests.cpp
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Parallel Example: US3

After T032 complete, the following independent write sets can be authored together:

```text
T044 -> Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp; Engine/Source/Runtime/Asset/Tests/AssetSessionServiceTests.cpp
T045 -> Engine/Source/Runtime/RenderCore/Tests/ContentPinTests.cpp; Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp
T046 -> Engine/Source/Runtime/EngineRuntime/Tests/ContentRetentionTests.cpp
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Parallel Example: US4

After T032 complete, the following independent write sets can be authored together:

```text
T055 -> Framework/Source/SceneFramework/Tests/ModelDocumentTests.cpp
T056 -> Framework/Source/GameFramework/Tests/PreparedModelTests.cpp
T057 -> Framework/Source/Programs/WorldLevelTool/Tests/ModelSourceTests.cpp
```

After T032 complete, the following independent write sets can be authored together:

```text
T058 -> Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp
T059 -> Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Parallel Example: US5

After T075 complete, the following independent write sets can be authored together:

```text
T076 -> Framework/Source/Programs/WorldLevelTool/Tests/ModelAuthoringOperationsTests.cpp
T077 -> Framework/Source/SceneFramework/Tests/ModelPackageTests.cpp
T078 -> Tests/Integration/mesh-model-cooker.ps1
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Parallel Example: US6

After T086 complete, the following independent write sets can be authored together:

```text
T087 -> Projects/Sandbox/Source/Sandbox/Private/SandboxMeshModelProbe.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp; Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp; Projects/Sandbox/Content/Levels/ModelsEntry.jetlevel; Projects/Sandbox/Content/Levels/ModelsStream.jetlevel
T088 -> Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationMeshModelProbe.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp; Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp; Projects/ContentValidation/Content/Levels/ModelsEntry.jetlevel; Projects/ContentValidation/Content/Levels/ModelsStream.jetlevel
```

After T087, T088 complete, the following independent write sets can be authored together:

```text
T089 -> Tests/Integration/mesh-model-production-windows.ps1
T090 -> Tests/Integration/mesh-model-production-android.ps1
```

Builds, fixture execution and live app/device runs for these changes stay sequential. A new incomplete prerequisite or overlapping edit removes the parallel opportunity.

## Implementation Strategy

### MVP First (US1 only)

1. Complete read-only setup, obtain actual recorded ADR acceptance and synchronize
   target contracts. Do not mistake the user's clarification A answers for G0.
2. Finish foundation and exact initial compiler/layout gates.
3. Execute US1 through T032 (T001..T032,32 tasks).
   The MVP is an opt-in real sectioned mesh entry in both project consumers,
   one component per mesh, basic slot changes and complete render readiness.
4. Validate that isolated story. Runtime generic model creation, all public reset/
   origin cases, full platform acceptance and Feature015 closure remain later work.

### Incremental Delivery

Add US2 overrides, US3 shared-lifetime observability, US4 reusable/prepared models,
US5 robust authoring/package workflow and US6 real scoped acceptance, then polish.
Preserve working old compositions at each checkpoint. Keep the original baseline
and previous attempts; each new proof binds the exact source/toolchain/artifacts.

### Parallel Team Strategy

Use only ready [P] write groups with disjoint files, including the six examples.
Serialize edits to shared CookedPayload/WorldTypeRegistry/PlayVisuals/LevelContentSession/
EngineRuntime/SceneRenderer and inventory files. Finish both narrow consumer
proofs before extracting generic model mechanisms. Shared generated build roots,
Windows applications and Android targets remain single-owner execution surfaces.

## Notes

- There are105 tasks and30 [P] authoring opportunities; no marker is checked.
- All14 data-model entity field/constraint rows are quoted in owning task descriptions.
- Future file/CLI/probe names are planned targets, not proof they exist today.
- Raw generated output stays ignored; authored evidence summaries cite immutable logs.
- The accepted runtime phases, checked borrows, owner/root lifetime and non-wrapping
  domains remain mandatory; root replacement/cross-owner attachment/import/PBR/
  nested models/hot replacement are not smuggled into a task.
- Physical ARM64, OS-native TERM/INIT, thermal/battery, race-free, universal FPS and
  whole-process peaks remain separate, unclaimed scope.
- Close only after actual scoped evidence satisfies all required gates, never
  because the backlog is long, budgets are low or a quality checklist passed.
