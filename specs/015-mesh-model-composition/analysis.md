# Specification Analysis Report — Feature 015

Date: 2026-11-12. Scope: [spec](spec.md), [plan](plan.md), [tasks](tasks.md)
and their linked data-model/contracts/research/quickstart/Proposed ADR.
User instruction: speckit-analyze review and fix loop three rounds.

The user explicitly authorized remediation, overriding the skill's default
read-only/ask-before-edit workflow for these design documents. Constitution and
accepted decision authority were not changed. This is an authored document-review
record, not a native execution, compiler-layout, production or device receipt.

## Three-round result

| Round | Review focus | Findings at entry | Fix and verification |
| --- | --- | ---: | --- |
| 1 | Spec/contract/data-shape consistency | 4: 3 High, 1 Medium | Authored versus legacy slots, layer-origin masks, frozen baseline and kind-specific overlays fixed; documentation/structure/constraints checks passed |
| 2 | Lifecycle and async validation boundaries | 2: 1 High, 1 Medium | Initial versus post-Ready behavior and admission versus later payload validation made explicit; tests/probes/guide synchronized; checks passed |
| 3 | Render states, compatibility, coverage and task DAG | 2: 1 High, 1 Low | Canonical legacy/new/None semantics and fixed-layout operations made explicit, behavior-level spec wording restored; complete coverage/DAG/authority checks passed |

All eight findings below are fixed. No additional review cycle is claimed.
The final verification of each round followed its edits; task IDs,38 FR,9 SC,
30 acceptance scenarios and both recorded user answers were preserved.

## Findings and applied remediation

Locations identify stable requirement/task/section anchors from the relevant input
round; numeric line references are pre-edit locations and are not final line ranges.

| ID | Category | Severity | Location(s) | Summary | Applied remediation / status |
| --- | --- | --- | --- | --- | --- |
| I1 | Inconsistency | HIGH | spec.md:L320; spec.md:L330; contracts/model-authoring.md:L31 | Used mesh-default rule did not distinguish authored new-format slots from legacy model compatibility binding. | Fixed in round 1: Scoped authored-slot requirements and explicitly preserved legacy pair binding without a missing-default escape for new meshes. |
| U1 | Underspecification | HIGH | data-model.md:L26; contracts/runtime-and-rendering.md:L12; tasks.md:T007,T033,T036 | Copied base material values lacked a model-node presence mask, losing origin when node/default IDs are equal. | Fixed in round 1: Added separate model-node and instance presence masks, reset/origin rules and equal-value test tasks. |
| A1 | Ambiguity | HIGH | spec.md:L480; contracts/lifetime-and-validation.md:L81 | Baseline comparison allowed unspecified/post-hoc exclusion of intentional retained resources. | Fixed in round 1: Freeze baseline survivor/resource scope and exclusions before cycle1; compare identical settled state and fail unexplained growth. |
| I2 | Inconsistency | MEDIUM | data-model.md:L62; contracts/model-authoring.md:L72 | Generic overlay text could permit visibility/materials on scene-only pivots although the source contract forbids them. | Fixed in round 1: Made overlays kind-specific and added explicit expansion-task checks. |
| I3 | Inconsistency | MEDIUM | spec.md:US4.4/FR-016; data-model.md:Runtime model admission; contracts/runtime-and-rendering.md:Prepared model public values | Source-initial behavior and runtime model creation were described as the same initial configuration although CreateModel accepts spatial nodes/overlays only. | Fixed in round 2: Aligned the spec with the already designed API: source extras are initial; runtime callers add behavior after owner Ready through normal later cohorts, without hook replay; added explicit test/probe requirements. |
| I4 | Inconsistency | HIGH | spec.md:FR-027/SC-006; spec.md:FR-009/FR-010; contracts/model-authoring.md:Pure expansion | Unqualified preconstruction validation language could force package-only shading payloads resident or require zero constructors for corruption discovered by a later async read. | Fixed in round 2: Separated mandatory preconstruction model/mesh-layout checks from payload validation before later delivery/upload; added stage-specific tests and assessor controls. |
| I5 | Inconsistency | HIGH | contracts/runtime-and-rendering.md:Technical selection value; tasks.md:T006,T014,T027,T040,T055 | The value omitted explicit None and called the new lane sectioned/prepared, leaving legacy model identity, empty unbind and fixed-layout replacement inconsistent; old cold requests must not require eager new-layout IO. | Fixed in round 3: Canonicalized by validated mesh encoding, preserved None/ordinary legacy clear, deduplicated legacy pairs, made prepared whole-selection replacement unsupported and retained lazy legacy validation; added specific task/test cases. |
| L1 | Implementation detail | LOW | spec.md:US4.4/FR-016 | Round2 wording used the concrete proposed creation method name in the behavior-level spec. | Fixed in round 3: Replaced the method name with runtime model-creation behavior; concrete signatures remain in contracts/tasks. |

Round3 also propagated the earlier baseline rule into the guide: freeze only
after the workload model population is closed/drained/trimmed, before cycle1,
with fixed documented survivors and no post-hoc exclusions.

## Coverage Summary Table

Has Task means planned implementation/test/validation work exists, not that its
behavior passed. All nine SC require buildable engineering/validation work, so the
inventory is38 functional requirements +9 success criteria. There are no business
KPIs or post-launch outcomes to include/exclude here.

| Requirement Key | Has Task? | Task IDs | Notes |
| --- | --- | --- | --- |
| FR-001 | Yes | T005, T013, T017, T019 | Author sections/slots |
| FR-002 | Yes | T013, T015, T017, T026 | Triangle partition |
| FR-003 | Yes | T013, T017, T018, T028 | Used defaults/unused slots |
| FR-004 | Yes | T015, T025, T026, T032, T097 | Correct draw/material regions |
| FR-005 | Yes | T015, T025, T027, T032 | One spatial component |
| FR-006 | Yes | T007, T033, T036, T042, T067, T072 | Precedence and equal-value origin |
| FR-007 | Yes | T034, T036, T037, T042, T043 | Set/reset/query |
| FR-008 | Yes | T033, T037, T038, T072, T097 | Instance isolation |
| FR-009 | Yes | T009, T023, T035, T037, T043 | Atomic reject / later failure |
| FR-010 | Yes | T014, T026, T027, T035, T041 | Whole-component readiness |
| FR-011 | Yes | T010, T034, T039, T056, T070 | Checked authority |
| FR-012 | Yes | T055, T057, T062, T063, T066, T073 | Reusable definitions |
| FR-013 | Yes | T055, T064, T067, T069, T071 | One owner/root |
| FR-014 | Yes | T057, T062, T064, T072, T075, T097 | Hierarchy and pivot |
| FR-015 | Yes | T028, T055, T064, T067, T069, T074 | Preconstruction graph/bounds |
| FR-016 | Yes | T008, T056, T068, T070, T071, T075 | Initial versus later cohorts |
| FR-017 | Yes | T070, T072, T073, T075 | Checked part lookup |
| FR-018 | Yes | T021, T022, T045, T047, T049, T054 | Shared qualified geometry |
| FR-019 | Yes | T018, T044, T048, T052, T065 | Coalescing and valid reload |
| FR-020 | Yes | T045, T047, T048, T049, T053, T071 | Scoped close/survivors |
| FR-021 | Yes | T044, T046, T050, T051, T052, T065, T066 | Retention reasons |
| FR-022 | Yes | T045, T047, T049, T050, T053, T054 | Certified trim/retirement |
| FR-023 | Yes | T046, T047, T048, T053, T056, T069, T071 | Failure cleanup and leases |
| FR-024 | Yes | T024, T045, T046, T053, T056, T071 | Reload identity/generations |
| FR-025 | Yes | T019, T028, T029, T063, T079, T081, T083 | Host author/check/cook |
| FR-026 | Yes | T020, T065, T077, T080, T083 | Package closure versus demand |
| FR-027 | Yes | T013, T017, T018, T028, T044, T061, T062, T067, T083 | Stage-specific byte validation |
| FR-028 | Yes | T041, T046, T050, T051, T082, T086 | Bounded diagnostics |
| FR-029 | Yes | T016, T019, T076, T077, T079, T080, T083 | Deterministic cook |
| FR-030 | Yes | T012, T016, T019, T029, T061, T076, T078, T083 | Version/old-byte compatibility |
| FR-031 | Yes | T076, T078, T079, T083 | Guarded edits; no new bulk migration |
| FR-032 | Yes | T006, T040, T064, T072, T078, T085 | Legacy binding, None and fixed layout |
| FR-033 | Yes | T005, T007, T011, T022, T066, T069, T074, T102 | Bounded accounting |
| FR-034 | Yes | T013, T014, T015, T022, T069, T074, T080, T083 | Explicit capacity rejection |
| FR-035 | Yes | T030, T031, T058, T059, T060, T073, T087, T088, T098 | Two real consumers |
| FR-036 | Yes | T012, T032, T043, T054, T075, T081, T084, T091, T093, T094, T095, T096, T099 | Windows/MuMu matrix scope |
| FR-037 | Yes | T098, T100 | Repeatable guide |
| FR-038 | Yes | T002, T003, T004, T006, T009, T010, T012, T060, T092, T101, T103, T104, T105 | Constitution/boundary gates |
| SC-001 | Yes | T013, T014, T015, T017, T026, T032, T086, T095, T096, T097 | Complete region/mapping oracle |
| SC-002 | Yes | T033, T036, T037, T072, T087, T088, T095, T096 | 12-instance isolation |
| SC-003 | Yes | T021, T045, T047, T054, T087, T088, T095, T096 | Shared geometry / six survivors |
| SC-004 | Yes | T046, T050, T053, T086, T087, T088, T095, T096, T102 | 100 settled fixed-baseline cycles |
| SC-005 | Yes | T055, T058, T059, T062, T067, T070, T073, T075, T098 | Four nodes / repeated definition |
| SC-006 | Yes | T013, T014, T055, T056, T074, T077, T078, T083, T086 | All bad cases at correct boundary |
| SC-007 | Yes | T001, T016, T019, T029, T076, T078, T083, T085 | Old vectors / repeated cook |
| SC-008 | Yes | T060, T073, T081, T087, T088, T089, T090, T098, T100 | Two clean public workflows |
| SC-009 | Yes | T035, T045, T046, T053, T056, T071, T086, T095, T096 | Pins/ref/surface/shutdown safety |

Every task is mapped to at least one requirement/criterion. Baseline, approval,
traceability and closure tasks map to governance/compatibility/evidence duties;
they do not substitute for implementation or runtime oracles.

## Constitution Alignment Issues

No remaining document-level conflict was detected against Constitution I–VII.
The constitution and all27 accepted ADR bodies retain their initial SHA-256 bytes
(28 protected inputs total). Only the Proposed ADR-0028 was refined to match the
corrected target design; its status remains Proposed and no supersession applies.

The implementation gate remains CLOSED until actual affected-owner acceptance is
recorded and current authority synchronized, as tasks T003/T004 require. The user's
two clarification answers establish product choices, not ADR approval. Exact
MSVC/Android aligned layout/native/plan/packet fits remain future measured gates;
no numeric ceiling, accepted boundary or two-consumer requirement was weakened.

## Unmapped Tasks

None:105/105 tasks have a requirement/criterion association. All tasks remain
unchecked. No task was executed or marked complete by this review.

## Metrics

| Metric | Final value |
| --- | ---: |
| Functional requirements | 38 |
| Buildable success criteria | 9 |
| Total requirement inventory | 47 |
| Tasks | 105 |
| Planned requirement coverage | 47/47 (100%) |
| Unmapped tasks | 0 |
| Remaining ambiguity findings | 0 |
| Remaining duplicate requirements requiring consolidation | 0 |
| Remaining Critical findings | 0 |
| Remaining High findings | 0 |
| Remaining Medium / Low findings | 0 / 0 |
| Fixed findings across three rounds | 8 |
| Task-authoring parallel markers | 30 |
| Unordered parallel write-set conflicts | 0 |
| Verbatim entity field/constraint rows preserved | 14 |
| Protected authority inputs unchanged | 28 |

Some closely related requirements are intentionally separate (selection validation
versus precedence, logical close versus retirement eligibility, format compatibility
versus guarded source edits). No requirement was removed merely to reduce apparent
duplication or improve coverage percentage.

## Validation performed

- Documentation/link/protected-history audit passed after each round with zero
  failures; the final run includes this report.
- Strict unchecked task syntax, unique sequential IDs, story labels, file targets,
  direct dependencies, transitive DAG and disjoint ready [P] write sets passed.
- Spec counts and the two recorded clarification answers stayed unchanged.
- All14 data-model entity field/constraint rows remain quoted in owning tasks,
  including the added base-layer presence mask.
- Quality checklist was re-evaluated:16/16 remains satisfied; no marker/content
  change was needed. This is requirements quality only.
- Native builds, device execution, visual captures, GPU retirement workloads,
  exact compiler layouts and performance tests were not run.

## Next Actions

1. Review the revised [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
   and record actual acceptance for the affected owners before dependent implementation.
2. After that gate and authority synchronization, run speckit-implement on
   [tasks.md](tasks.md), beginning with its recorded baseline/approval checks.
3. Keep Windows/MuMu acceptance, physical ARM64 follow-up and every prior
   Failed/Deferred/Inconclusive result at their actual scope.

Concrete remediation has already been applied under the user's fix-loop request;
no additional permission question is needed to propose these same edits again.
