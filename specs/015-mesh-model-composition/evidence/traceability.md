# Feature 015 requirement traceability

Date: 2026-11-18. Scope: Final Phase 9 traceability (`T103`) covering FR-001..FR-038, SC-001..SC-009, and all 30 acceptance scenarios (`US1.1`..`US6.3`).
Status: Passed in explicitly scoped Windows D3D12 + selected MuMu Android Vulkan Debug acceptance; Release probe remains `Inconclusive`, physical ARM64 remains `Deferred`, and OS-native `TERM_WINDOW`/`INIT_WINDOW`, thermal/FPS, and TSan remain `Unexecuted`.

Authoritative references: [spec](../spec.md), [plan](../plan.md),
[tasks](../tasks.md), [validation map](../contracts/lifetime-and-validation.md),
[closure](../closure.md), and
[ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).

## Clarification and status rules

1. **Platform scope (Session 2026-11-12)**: Windows and Android on an explicitly
   selected MuMu emulator suffice for Feature 015 closure. Physical ARM64
   execution is separate later work (`Deferred`) and does not block closure.
2. **Used-slot default rule (Session 2026-11-12)**: Every slot referenced by any
   section in a new-format sectioned mesh MUST declare a valid nonzero default
   material in the mesh asset, even when a model or instance overrides it. Unused
   slots may use zero (`none`) or a nonzero default.
3. **Result semantics**: `Failed`, `Deferred`, `Inconclusive`, and `Unexecuted`
   preserve their recorded meaning and are never rewritten to `Passed`.

## Functional requirements (FR-001..FR-038)

| Requirement | Task anchors | Verified source & oracle evidence | Current status |
| --- | --- | --- | --- |
| FR-001 | T005, T013, T017, T019 | `Engine/Source/Runtime/Asset/Public/MeshSections.h`, `AssetCooker/Private/Main.cpp`; `AssetFormatTests` `34/34` (`t093`), `MeshModelCooker`/`Android` ([us1](us1.md), [us5](us5.md)) | Passed |
| FR-002 | T013, T015, T017, T026 | `Asset::MeshSectionsView`, `Renderer` indexed section range draws; `CombinedTests` `227/227` Win / `216/216` And (`t093`), [us1](us1.md) | Passed |
| FR-003 | T013, T017, T018, T028 | Shared slot / unused slot / nonzero used-default checks in `AssetFormatTests` & `WorldLevelToolTests` (`t093`, [us1](us1.md)) | Passed |
| FR-004 | T015, T025, T026, T032, T097 | `Renderer` pixel-accurate section draws + Windows/MuMu swapchain captures (`t095`, `t096`, `t104`, [visual-observations](visual-observations.md)) | Passed |
| FR-005 | T015, T025, T027, T032 | One `RenderItem` per drawable `Entity` in `World` + `StaticMeshComponent` transform (`RuntimeTests` `155/155` Win / `144/144` And, [us1](us1.md)) | Passed |
| FR-006 | T007, T033, T036, T042, T067, T072 | `InstanceOverride > ModelNode > MeshDefault`, `EqualValue` mask, sorted key invariance; `GameFrameworkTests` `232/232` (`t093`, [us2](us2.md)) | Passed |
| FR-007 | T034, T036, T037, T042, T043 | `StaticMeshComponent` (`SetMaterialOverride`, `ResetMaterialOverride`, `ClearMaterialOverrides`, `GetSlotState`, `FindSlotState`) + ordinary compile contracts (`t091`, `t093`, [us2](us2.md)) | Passed |
| FR-008 | T033, T037, T038, T072, T097 | Three-instance isolation & 12-instance production cross-instance checks (`t095`, `t096`, `t104`, [visual-observations](visual-observations.md)) | Passed |
| FR-009 | T009, T023, T035, T037, T043 | Atomic rejection without fallback; whole-component `Loading`/`Failed` status ([us2](us2.md), [us3](us3.md)) | Passed |
| FR-010 | T014, T026, T027, T035, T041 | `PlayVisualStatus` / `PlayMeshSectionsStatus` qualified readiness (`CombinedTests`, `GameFrameworkTests`, [us2](us2.md)) | Passed |
| FR-011 | T010, T034, T039, T056, T070 | Ordinary C++ negative compile contracts (`exit=2` MSVC / `exit=1` Clang) + thread/authority/generation tests ([governance](governance.md), [us2](us2.md)) | Passed |
| FR-012 | T055, T057, T062, T063, T066, T073 | `ModelDocument.h`, `CookedModelDocument.cpp`; `SceneFrameworkTests` `38/38`, `WorldLevelToolTests` `39/39` ([us4](us4.md)) | Passed |
| FR-013 | T055, T064, T067, T069, T071 | Single `PlayObject` owner + `@root` Entity borrow + `PreparedModelStore` (`t093`, [us4](us4.md)) | Passed |
| FR-014 | T057, T062, T064, T072, T075, T097 | Hierarchy `pivot`/`hub` offsets, `porch`/`trim` visibility, child-branch isolation (`t093`, `t095`, `t096`, `t104`, [visual-observations](visual-observations.md)) | Passed |
| FR-015 | T028, T055, T064, T067, T069, T074 | Preconstruction graph/cycle/key/bounds validation with zero gameplay constructors (`t093`, `t098`, [us4](us4.md)) | Passed |
| FR-016 | T008, T056, T068, T070, T071, T075 | Source-initial vs post-`Ready` `AddComponent` cohort separation without owner hook replay (`t095`, `t096`, `t104`, [us4](us4.md)) | Passed |
| FR-017 | T070, T072, T073, T075 | `PlayLevel::FindPreparedModel`, `GetPreparedModelInfo`, `CreateModel`, `PlayObject::FindComponentByKey` (`t093`, [us4](us4.md)) | Passed |
| FR-018 | T021, T022, T045, T047, T049, T054 | `GpuContentStore` shared vertex/index/material buffers across 1->12 instances (`t093`, `t095`, `t096`, `t104`, [us3](us3.md)) | Passed |
| FR-019 | T018, T044, T048, T052, T065 | `AssetSessionService` request coalescing and valid post-eviction reload (`AssetFormatTests` `34/34`, [us3](us3.md)) | Passed |
| FR-020 | T045, T047, T048, T049, T053, T071 | Two-Level close & survivor preservation across `100` settled cycles ([us3](us3.md), [production](production.md)) | Passed |
| FR-021 | T044, T046, T050, T051, T052, T065, T066 | `PlayLevelManager::ContentRetention` / `PlayContentRetention` hold reasons & bitsets ([us3](us3.md)) | Passed |
| FR-022 | T045, T047, T049, T050, T053, T054 | Content pin / `TrimContentCache` fixed-watermark drain returning to baseline (`t095`, `t096`, `t104`, [us3](us3.md)) | Passed |
| FR-023 | T046, T047, T048, T053, T056, T069, T071 | Batch lease cancellation on `Pending` unsafe close (`cancels=1, finishes=0`) & failure containment (`t093`, [layout-accounting](layout-accounting.md)) | Passed |
| FR-024 | T024, T045, T046, T053, T056, T071 | Surface reload generation increment (`SurfaceGenerations=["2","1"]`), survivor identity preservation, session expiry ([production](production.md)) | Passed |
| FR-025 | T019, T028, T029, T063, T079, T081, T083 | `WorldLevelTool` / `CookLevelStreamingContent.ps1` / `ProjectContent.cpp` cooked-only runtime enforcement (`t092`, `t104`, [us5](us5.md)) | Passed |
| FR-026 | T020, T065, T077, T080, T083 | Package closure (`packageDeps`) vs initial residency (`effectivePopulationDemands`) (`SceneFrameworkTests` `38/38`, [us5](us5.md)) | Passed |
| FR-027 | T013, T017, T018, T028, T044, T061, T062, T067, T083 | Stage-separated source/metadata validation (`0` constructors) vs deferred payload rejection prior to upload ([us5](us5.md)) | Passed |
| FR-028 | T041, T046, T050, T051, T082, T086 | Bounded mesh/model/slot/section/node provenance (`CookedModelDocument`, `SourceDocumentParser`, `PlayComponentDiagnostics`, `GpuContentStore`) ([us5](us5.md)) | Passed |
| FR-029 | T016, T019, T076, T077, T079, T080, T083 | Clean-repeat byte/key determinism & atomic failure package preservation (`MeshModelCooker`, `t098`, [us5](us5.md), [quickstart](quickstart.md)) | Passed |
| FR-030 | T012, T016, T019, T029, T061, T076, T078, T083 | `Legacy`/`PlayObjects`/`JETSCENE1`/`JETCOOK1`/`Level-v1..v3` untouched bytes/keys/golden vectors (`t092`, `t093`, [us5](us5.md)) | Passed |
| FR-031 | T076, T078, T079, T083 | `ModelAuthoringOperationsTests` guarded move/duplicate/canonicalize + unsupported version reject (`WorldLevelToolTests` `39/39`, [us5](us5.md)) | Passed |
| FR-032 | T006, T040, T064, T072, T078, T085 | Legacy `LegacyPair` lane, virtual slot adapter, and `fixedLayout_` rejection on plain ops ([us2](us2.md), [us5](us5.md)) | Passed |
| FR-033 | T005, T007, T011, T022, T066, T069, T074, T102 | MSVC & Android Clang `sizeof`/`alignof` census + tiny-limit controls ([layout-accounting](layout-accounting.md)) | Passed |
| FR-034 | T013, T014, T015, T022, T069, T074, T080, T083 | Exact cap (`32`/`63`/`64`) vs one-over rejection without wrap/clip/cap inflation ([layout-accounting](layout-accounting.md), [us4](us4.md)) | Passed |
| FR-035 | T030, T031, T058, T059, T060, T073, T087, T088, T098 | Independent `Sandbox` (`House`) and `ContentValidation` (`Assembly`) public workflow with zero engine project switches ([us6](us6.md)) | Passed |
| FR-036 | T012, T032, T043, T054, T075, T081, T084, T091, T093..T096, T099 | Applicable Windows & selected MuMu matrix + 4 production cases (`t091`–`t096`, `t104`) + Release `Inconclusive` record ([platform-matrix](platform-matrix.md)) | Passed (Debug; Release probe `Inconclusive`) |
| FR-037 | T098, T100 | Published guide [mesh-and-model-authoring.md](../../../Docs/Guides/mesh-and-model-authoring.md) verified against clean-cache quickstart ([quickstart](quickstart.md)) | Passed |
| FR-038 | T002..T004, T006, T009, T010, T012, T060, T092, T101, T103..T105 | `verify-documentation.py` (`405` pages, `0` errors), `Governance`, `Foundation`, `Vocabulary`, `GeneratedOutput`, `ModuleDependencies` (`t104-fixtures`) | Passed |

## Success criteria (SC-001..SC-009)

| Criterion | Task anchors | Observed outcome & authoritative record | Current status |
| --- | --- | --- | --- |
| SC-001 | T013, T014, T015, T017, T026, T032, T086, T095..T097 | `>=3` sections/slots `100%` pixel mapping, shared slot & disconnected regions verified in native tests & 4 swapchain PNG captures ([visual-observations](visual-observations.md)) | Passed |
| SC-002 | T033, T036, T037, T072, T087, T088, T095, T096 | `12` instances across two Levels; slot/branch isolation on 11 untouched peers verified on Windows & MuMu ([production](production.md), [visual-observations](visual-observations.md)) | Passed |
| SC-003 | T021, T045, T047, T054, T087, T088, T095, T096 | Shared geometry reused across 1->12 instances (`UnusedSlotResidency=0`); 6 Main survivors remain intact after Stream unload | Passed |
| SC-004 | T046, T050, T053, T086, T087, T088, T095, T096, T102 | `100` settled cycles returning to pre-cycle frozen baseline (`35 -> 35`, `planCurrent=9256`/`9264`) after fixed-watermark GPU drain & trim (`t095`, `t096`, `t104`) | Passed |
| SC-005 | T055, T058, T059, T062, T067, T070, T073, T075, T098 | `4`-node models (`House`, `Assembly`) placed 12x without per-model C++ class; `QuickstartTower` authored without engine edits ([quickstart](quickstart.md)) | Passed |
| SC-006 | T013, T014, T055, T056, T074, T077, T078, T083, T086 | Corrupt/over-limit negative controls rejected at exact boundaries while exact-limit cases pass (`t092`, `t093`, `t104`, [layout-accounting](layout-accounting.md)) | Passed |
| SC-007 | T001, T016, T019, T029, T076, T078, T083, T085 | Unchanged old compatibility vectors + clean-repeat deterministic cook without source mutation (`t092`, `t098`, [us5](us5.md)) | Passed |
| SC-008 | T060, T073, T081, T087..T090, T098, T100 | Independent clean-cache `Sandbox` & `ContentValidation` builds on Windows/MuMu + guide repeatability ([quickstart](quickstart.md), [us6](us6.md)) | Passed |
| SC-009 | T035, T045, T046, T053, T056, T071, T086, T095, T096 | Pin retention, stale ref rejection, host surface reload (`SurfaceGenerations=2,1`), and fixed-watermark certified shutdown (`nativeBytes=0`) ([production](production.md)) | Passed |

## Acceptance scenarios (30 scenarios across US1..US6)

| Scenario | Task anchors | Verified evidence source | Current status |
| --- | --- | --- | --- |
| US1.1 | T015, T026, T032, T097 | `SceneRendererTests`, `Sandbox`/`ContentValidation` PNG captures ([us1](us1.md), [visual-observations](visual-observations.md)) | Passed |
| US1.2 | T015, T026, T032, T097 | `SceneRendererTests` + `House` wall/roof disconnected section checks ([us1](us1.md), [visual-observations](visual-observations.md)) | Passed |
| US1.3 | T013, T018, T026, T028, T032 | `MeshSectionsTests` shared slot & `unused_nonzero` (`UnusedSlotResidency=0`) ([us1](us1.md), [production](production.md)) | Passed |
| US1.4 | T015, T025, T027, T032 | `ExtractRenderSceneTests` + single-Entity `StaticMeshComponent` transform ([us1](us1.md)) | Passed |
| US1.5 | T014, T026, T027, T032, T041 | `MeshSelectionTests` + `SceneRendererTests` `Loading`/`Failed` suppression ([us1](us1.md), [us2](us2.md)) | Passed |
| US2.1 | T033, T037, T043, T095, T096 | `MeshSlotOverrideTests` three-instance isolation + 12-instance production ([us2](us2.md), [production](production.md)) | Passed |
| US2.2 | T033, T036, T042, T072, T073 | `GameFrameworkTests` precedence (`InstanceOverride > ModelNode > MeshDefault`) & key reorder ([us2](us2.md)) | Passed |
| US2.3 | T033, T034, T035, T037, T043 | `MeshSelectionMutationTests` atomic rejection preserving prior choice ([us2](us2.md)) | Passed |
| US2.4 | T035, T037, T041, T043 | `GameFrameworkTests` async `Loading`/`Failed` without wrong-material fallback ([us2](us2.md)) | Passed |
| US2.5 | T039, T043, T056, T095, T096 | `PlayComponentTests` stale/Ending/unauthorized ref rejection ([us2](us2.md)) | Passed |
| US3.1 | T021, T045, T054, T095, T096 | `GpuContentStore` shared resident geometry across 12 instances ([us3](us3.md), [production](production.md)) | Passed |
| US3.2 | T045, T052, T054, T095, T096 | Two-Level Stream unload leaving 6 Main survivors intact ([us3](us3.md), [production](production.md)) | Passed |
| US3.3 | T044, T046, T050, T051, T054 | `ContentRetentionTests` exact hold reasons without false free claim ([us3](us3.md)) | Passed |
| US3.4 | T045, T046, T047, T053, T054 | `ContentPinTests` live packet/fence retention until GPU completion ([us3](us3.md)) | Passed |
| US3.5 | T046, T050, T053, T054, T095, T096 | Fixed-watermark drain/trim returning to baseline across 100 cycles ([us3](us3.md), [production](production.md)) | Passed |
| US3.6 | T044, T045, T053, T054, T095, T096 | Valid respawn after eviction & surface reload while old refs reject ([us3](us3.md), [production](production.md)) | Passed |
| US4.1 | T055, T064, T072, T073, T075 | `PreparedModelTests` + 12-instance placed `House`/`Assembly` ([us4](us4.md), [visual-observations](visual-observations.md)) | Passed |
| US4.2 | T058..T060, T072, T075, T095..T097 | `MainHouse2/3`, `StreamHouse2/3`, `MainAssembly2/3`, `StreamAssembly2/3` branch/visibility isolation ([visual-observations](visual-observations.md)) | Passed |
| US4.3 | T057, T072, T073, T075, T097 | `pivot`/`hub` parent transforms moving children coherently ([visual-observations](visual-observations.md)) | Passed |
| US4.4 | T056, T069, T070, T071, T075 | Authored `ModelsEntry` behavior vs post-`Ready` `AddComponent` (`OwnerHookReplays=0`) ([us4](us4.md), [production](production.md)) | Passed |
| US4.5 | T055..T057, T067, T069, T074, T075 | `PreparedModelLimitsTests` pre-publish cycle/key/capacity rejection ([layout-accounting](layout-accounting.md), [us4](us4.md)) | Passed |
| US4.6 | T056, T071, T075, T095, T096 | Safe owner/Level teardown while shared geometry survives (`Play.Census` `objects=0`, `nativeBytes=0`) ([production](production.md)) | Passed |
| US5.1 | T029, T063, T064, T081, T085 | Clean cook/package (`gameplayConstructors=0`) + cooked-only runtime load ([us5](us5.md), [quickstart](quickstart.md)) | Passed |
| US5.2 | T013, T019, T057, T078, T082, T083 | Stage-separated corrupt source/cooked/DEPS error provenance ([us5](us5.md)) | Passed |
| US5.3 | T016, T019, T078, T083, T085 | Clean repeat determinism (`sb-win-receipt1 == sb-win-receipt2`) & failed-package preservation ([us5](us5.md), [quickstart](quickstart.md)) | Passed |
| US5.4 | T001, T016, T019, T029, T078, T085 | Legacy single-material meshes & Level-v1..v3 unchanged bytes/keys (`t092`, `t093`, [us5](us5.md)) | Passed |
| US5.5 | T076, T078, T079, T083, T085 | `ModelAuthoringOperationsTests` version reject & guarded move/duplicate/canonicalize ([us5](us5.md)) | Passed |
| US6.1 | T030, T031, T058..T060, T073, T087, T088 | Independent `Sandbox` & `ContentValidation` consumers ([us6](us6.md), [model-consumers](model-consumers.md)) | Passed |
| US6.2 | T098, T100 | Clean-cache quickstart with custom `QuickstartTower` model via public CLI & guide ([quickstart](quickstart.md)) | Passed |
| US6.3 | T089, T090, T095..T097, T099 | 100-cycle + surface reload across Windows D3D12 & MuMu Vulkan with zero growth ([production](production.md), [visual-observations](visual-observations.md)) | Passed |

## Scope exclusions and non-closure obligations

| Obligation / observation domain | Status | Notes |
| --- | --- | --- |
| Physical ARM64 device execution | Deferred | Explicitly excluded from Feature 015 closure per Session 2026-11-12; required later outside MuMu (`ASUS_AI2201_A`, `libnb.so`) |
| OS-native `TERM_WINDOW` / `INIT_WINDOW` | Unexecuted | Host `RenderTargetChange` surface reload is distinct from OS-native background/window teardown |
| Release production probe instrumentation | Inconclusive | Probe & logcat/stdout cycle instrumentation are Debug-only (`t095-win-rel-inconc`, `t096-mumu-rel-inconc`); Release retains native/compile coverage |
| Thermal / battery / universal FPS / whole-process heap peak | Unexecuted | Outside Feature 015 aggregate asset-pool acceptance; requires separate profiling |
| TSan / formal data-race proof | Unexecuted | Not established by Debug/Release functional runs |
