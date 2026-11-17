# Feature 015 requirement traceability

Date: 2026-11-14. Scope: T002 initial register prior to Feature 015 implementation.
Status: Unexecuted. No implementation, compiler layout proof, native execution,
visual check or device acceptance has run yet.

Authoritative references: [spec](../spec.md), [plan](../plan.md),
[tasks](../tasks.md), [validation map](../contracts/lifetime-and-validation.md)
and [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).

## Clarification and status rules

1. **Platform scope (Session 2026-11-12)**: Windows and Android on an explicitly
   selected MuMu emulator suffice for Feature 015 closure. Physical ARM64
   execution is separate later work (`Deferred`) and does not block closure.
2. **Used-slot default rule (Session 2026-11-12)**: Every slot referenced by any
   section in a new-format sectioned mesh MUST declare a valid nonzero default
   material in the mesh asset, even when a model or instance overrides it. Unused
   slots may use zero (`none`) or a nonzero default.
3. **Result semantics**: `Unexecuted` means the planned oracle has not yet been
   implemented or run. `Failed`, `Deferred` and `Inconclusive` preserve their
   recorded meaning and are never rewritten to `Passed` by checklists or prose.

## Functional requirements (FR-001..FR-038)

| Requirement | Primary task anchors | Planned oracle target | Current status |
| --- | --- | --- | --- |
| FR-001 | T005, T013, T017, T019 | AssetFormatTests (MeshSectionsTests) + JETMESH2/JETCOOK3 cooker controls | Unexecuted |
| FR-002 | T013, T015, T017, T026 | MeshSectionsTests triangle partition + SceneRendererTests section range draws | Unexecuted |
| FR-003 | T013, T017, T018, T028 | MeshSectionsTests (shared/unused slots, missing used default, duplicate/unknown keys) | Unexecuted |
| FR-004 | T015, T025, T026, T032, T097 | SceneRendererTests + Sandbox/ContentValidation Windows/MuMu pixel checks | Unexecuted |
| FR-005 | T015, T025, T027, T032 | ExtractRenderSceneTests (one item/Entity) + StaticMeshComponent transform tests | Unexecuted |
| FR-006 | T007, T033, T036, T042, T067, T072 | MeshSlotOverrideTests (instance > node > mesh default, equal-value masks, key reorder) | Unexecuted |
| FR-007 | T034, T036, T037, T042, T043 | GameFramework slot query/set/reset + ordinary compile contracts | Unexecuted |
| FR-008 | T033, T037, T038, T072, T097 | Three-instance isolation (A/B/C) + 12-instance production mapping/pixels | Unexecuted |
| FR-009 | T009, T023, T035, T037, T043 | MeshSelectionMutationTests (atomic reject vs accepted Loading/Failed without fallback) | Unexecuted |
| FR-010 | T014, T026, T027, T035, T041 | MeshSelectionTests + GameFramework status + SceneRenderer whole-component readiness | Unexecuted |
| FR-011 | T010, T034, T039, T056, T070 | Ordinary compile contracts + PlayComponentBorrow/authority/thread/generation tests | Unexecuted |
| FR-012 | T055, T057, T062, T063, T066, T073 | ModelDocumentTests + ModelSourceTests + Sandbox/ContentValidation models | Unexecuted |
| FR-013 | T055, T064, T067, T069, T071 | ModelDocumentTests + PreparedModelTests (single owner, @root, ownership isolation) | Unexecuted |
| FR-014 | T057, T062, T064, T072, T075, T097 | ModelSourceTests + PreparedModelTests + Windows/MuMu pivot/child observations | Unexecuted |
| FR-015 | T028, T055, T064, T067, T069, T074 | Preconstruction graph/key/cycle/bounds checks with zero constructors on reject | Unexecuted |
| FR-016 | T008, T056, T068, T070, T071, T075 | PreparedModelTests (Level initial cohort vs post-Ready runtime AddComponent) | Unexecuted |
| FR-017 | T070, T072, T073, T075 | PlayLevel FindPreparedModel/CreateModel + checked component part lookup | Unexecuted |
| FR-018 | T021, T022, T045, T047, T049, T054 | RenderCore GpuContentStore sharing + production 12-instance geometry witness | Unexecuted |
| FR-019 | T018, T044, T048, T052, T065 | AssetSessionService/LevelAssetScope coalescing and valid post-eviction reload | Unexecuted |
| FR-020 | T045, T047, T048, T049, T053, T071 | LevelResidencyTests + two-Level close with intact survivors | Unexecuted |
| FR-021 | T044, T046, T050, T051, T052, T065, T066 | ContentRetentionTests (preload/cache/preparation/packet/fence reason bitset) | Unexecuted |
| FR-022 | T045, T047, T049, T050, T053, T054 | ContentPinTests + fixed-watermark drain/trim returning to baseline | Unexecuted |
| FR-023 | T046, T047, T048, T053, T056, T069, T071 | Cancellation/lease/unsafe-close retention and failure cleanup containment | Unexecuted |
| FR-024 | T024, T045, T046, T053, T056, T071 | Surface reload survivor preservation + World/Level/session handle invalidation | Unexecuted |
| FR-025 | T019, T028, T029, T063, T079, T081, T083 | Host cooking/staging integration + runtime cooked-only enforcement | Unexecuted |
| FR-026 | T020, T065, T077, T080, T083 | ModelPackageTests (packageDeps vs effectivePopulationDemands, runtime-only materials) | Unexecuted |
| FR-027 | T013, T017, T018, T028, T044, T061, T062, T067, T083 | Preconstruction layout/model validation vs deferred payload delivery/upload validation | Unexecuted |
| FR-028 | T041, T046, T050, T051, T082, T086 | Bounded mesh/model/slot/section/node diagnostic context and stage distinction | Unexecuted |
| FR-029 | T016, T019, T076, T077, T079, T080, T083 | MeshModelCooker clean-repeat byte/key determinism and atomic failure recovery | Unexecuted |
| FR-030 | T012, T016, T019, T029, T061, T076, T078, T083 | Unchanged JETSCENE1/JETCOOK1/Level-v1..v3 golden vectors and non-mutating load/cook | Unexecuted |
| FR-031 | T076, T078, T079, T083 | ModelAuthoringOperationsTests guarded move/duplicate/canonicalize + unsupported version reject | Unexecuted |
| FR-032 | T006, T040, T064, T072, T078, T085 | Legacy pair lane isolation, None semantics, virtual slot adapter and fixed-layout rejection | Unexecuted |
| FR-033 | T005, T007, T011, T022, T066, T069, T074, T102 | MSVC & Android clang sizeof/alignof census + tiny-limit controls | Unexecuted |
| FR-034 | T013, T014, T015, T022, T069, T074, T080, T083 | Exact-cap vs one-over rejection without wrap, clipping or cap inflation | Unexecuted |
| FR-035 | T030, T031, T058, T059, T060, T073, T087, T088, T098 | Narrow + public Sandbox & ContentValidation consumers without engine switches | Unexecuted |
| FR-036 | T012, T032, T043, T054, T075, T081, T084, T091, T093..T096, T099 | Complete Windows + selected-MuMu matrix and four real production cases | Unexecuted |
| FR-037 | T098, T100 | Published authoring guide verified by clean-cache quickstart execution | Unexecuted |
| FR-038 | T002..T004, T006, T009, T010, T012, T060, T092, T101, T103..T105 | Documentation, governance, foundation boundary, module dependency and compile checks | Unexecuted |

## Success criteria (SC-001..SC-009)

| Criterion | Primary task anchors | Target acceptance oracle | Current status |
| --- | --- | --- | --- |
| SC-001 | T013, T014, T015, T017, T026, T032, T086, T095..T097 | >=3 sections/slots 100% pixel mapping, shared slot & disconnected regions | Unexecuted |
| SC-002 | T033, T036, T037, T072, T087, T088, T095, T096 | 12 instances across two Levels; slot/branch isolation on 11 untouched peers | Unexecuted |
| SC-003 | T021, T045, T047, T054, T087, T088, T095, T096 | Constant shared geometry across 1->12 instances; 6 survivors remain after Level unload | Unexecuted |
| SC-004 | T046, T050, T053, T086, T087, T088, T095, T096, T102 | 100 settled cycles returning to pre-cycle frozen baseline after certified drain/trim | Unexecuted |
| SC-005 | T055, T058, T059, T062, T067, T070, T073, T075, T098 | >=4-node reusable model (including pivot+child) placed >=3 times without per-model class | Unexecuted |
| SC-006 | T013, T014, T055, T056, T074, T077, T078, T083, T086 | 100% corrupt/over-limit Edge Cases rejected at exact boundary; exact-limit cases pass | Unexecuted |
| SC-007 | T001, T016, T019, T029, T076, T078, T083, T085 | Unchanged old compatibility vectors + clean-repeat deterministic cook without source mutation | Unexecuted |
| SC-008 | T060, T073, T081, T087..T090, T098, T100 | Independent clean-cache Sandbox & ContentValidation builds on Windows/MuMu + guide repeatability | Unexecuted |
| SC-009 | T035, T045, T046, T053, T056, T071, T086, T095, T096 | Pin retention, stale ref rejection, surface reload and fixed-watermark certified shutdown | Unexecuted |

## Acceptance scenarios (30 scenarios across US1..US6)

| Scenario | Primary task anchors | Target oracle description | Current status |
| --- | --- | --- | --- |
| US1.1 | T015, T026, T032, T097 | Three sections mapped to wall/roof/glass render every triangle once with assigned slot material | Unexecuted |
| US1.2 | T015, T026, T032, T097 | Disconnected regions in one section all update when that slot changes; other sections unchanged | Unexecuted |
| US1.3 | T013, T018, T026, T028, T032 | Two sections sharing one slot track changes together; unused slot creates no geometry/residency | Unexecuted |
| US1.4 | T015, T025, T027, T032 | Component transform moves all sections together without extra owners/components/transforms | Unexecuted |
| US1.5 | T014, T026, T027, T032, T041 | Pending/failed required material distinguishes Loading vs Failed, never Ready or partial draw | Unexecuted |
| US2.1 | T033, T037, T043, T095, T096 | Three instances A/B/C: overriding B wall changes only B wall; A, C, other slots & asset intact | Unexecuted |
| US2.2 | T033, T036, T042, T072, T073 | Resolution precedence instance > model node > mesh default; reset to node; key reorder stability | Unexecuted |
| US2.3 | T033, T034, T035, T037, T043 | Unknown slot, wrong/out-of-catalog asset, invalid value or capacity error preserves old choice | Unexecuted |
| US2.4 | T035, T037, T041, T043 | Accepted async overrides show Loading/Failed without fallback or partial-section render | Unexecuted |
| US2.5 | T039, T043, T056, T095, T096 | Expired/Ending/unauthorized ref fails slot override/reset without touching new/other instances | Unexecuted |
| US3.1 | T021, T045, T054, T095, T096 | Multiple instances with distinct transforms/visibility/materials share one resident geometry | Unexecuted |
| US3.2 | T045, T052, T054, T095, T096 | Destroying A or unloading A's Level preserves B's rendering, identity, state and needed resources | Unexecuted |
| US3.3 | T044, T046, T050, T051, T054 | Zero owners/instances reports exact Level/preload or cache hold reasons without claiming freed | Unexecuted |
| US3.4 | T045, T046, T047, T053, T054 | Live submitted/pinned frame keeps resources alive until fence completion rather than forcing zero | Unexecuted |
| US3.5 | T046, T050, T053, T054, T095, T096 | Releasing all demands/pins + confirmed GPU completion + trim restores frozen baseline | Unexecuted |
| US3.6 | T044, T045, T053, T054, T095, T096 | Re-spawning after valid release or device recreation reloads/reuploads validly; old refs stay invalid | Unexecuted |
| US4.1 | T055, T064, T072, T073, T075 | Four-node model placed repeatedly via Level data gives isolated instances & shared geometry | Unexecuted |
| US4.2 | T058..T060, T072, T075, T095..T097 | Moving A root or editing A branch/visibility affects only A; B and unrelated branches intact | Unexecuted |
| US4.3 | T057, T072, T073, T075, T097 | Rotating pivot node transforms child node correctly via scene hierarchy rather than sections | Unexecuted |
| US4.4 | T056, T069, T070, T071, T075 | Level-declared initial behavior vs post-Ready runtime AddComponent join exact cohorts without hook replay | Unexecuted |
| US4.5 | T055..T057, T067, T069, T074, T075 | Duplicate keys, missing parent, cycle, invalid TRS or over-budget expansion rejects pre-publish | Unexecuted |
| US4.6 | T056, T071, T075, T095, T096 | Destroying instance or unloading Level terminates all model/behavior parts safely while sharing survives | Unexecuted |
| US5.1 | T029, T063, T064, T081, T085 | Valid sources cook/package cleanly; runtime reads cooked bytes only with correct mapping/hierarchy | Unexecuted |
| US5.2 | T013, T019, T057, T078, T082, T083 | Bad section, duplicate/unknown slot, missing used mesh default, bad material or DEPS fails with context | Unexecuted |
| US5.3 | T016, T019, T078, T083, T085 | Clean repeat cook preserves bytes/IDs/keys/membership; failed cook preserves prior good package | Unexecuted |
| US5.4 | T001, T016, T019, T029, T078, T085 | Legacy single-material meshes, Level-v1..v3 and old compositions keep exact old behavior/bytes/keys | Unexecuted |
| US5.5 | T076, T078, T079, T083, T085 | Unsupported version rejects clearly; explicit guarded edits preserve IDs and protect source edits | Unexecuted |
| US6.1 | T030, T031, T058..T060, T073, T087, T088 | Sandbox & ContentValidation author/cook/place independent models without engine switches | Unexecuted |
| US6.2 | T098, T100 | Clean-cache quickstart repeatability by authoring an alternative model via guide alone | Unexecuted |
| US6.3 | T089, T090, T095..T097, T099 | 100-cycle workload + surface reload across Windows/MuMu preserves survivors with zero growth | Unexecuted |

## Scope exclusions and non-closure obligations

| Obligation / observation domain | Status | Notes |
| --- | --- | --- |
| Physical ARM64 device execution | Deferred | Explicitly excluded from Feature 015 closure per Session 2026-11-12; required later |
| OS-native TERM_WINDOW / INIT_WINDOW | Unexecuted | Host surface reload is distinct from OS-native window lifecycle |
| Thermal / battery / universal FPS / whole-process heap peak | Unexecuted | Outside Feature 015 asset-pool acceptance; requires separate measurement |
| TSan / formal data-race proof | Unexecuted | Not established by Debug/Release functional runs |
