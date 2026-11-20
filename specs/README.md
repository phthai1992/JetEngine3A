# Historical features and follow-ups

Scope: delivery history and remaining observations. Owner: repository maintainer. Reviewed: 2026-11-08.

Original 001–013 paths, task markers, acceptance results and evidence remain intact.
This is a history register, not an active execution tracker. New implementation
requires separately scoped work. Requirements checklist completion is not native
or device acceptance. Current contracts start at [Docs](../Docs/README.md).

| Feature/task record | Checked/unchecked | Delivery, evidence and remaining scope |
| --- | --- | --- |
| [001-engine-entry-lifecycle](001-engine-entry-lifecycle/tasks.md) | 47/0 | Implemented entry/session delivery; original Draft spec is historical. No dedicated closure exists; acceptance remains in the feature records. [Record](001-engine-entry-lifecycle/tasks.md) |
| [002-android-build-support](002-android-build-support/tasks.md) | 56/3 | Android build/package delivered. Physical/full-flow and exact OS-window observations remain deferred; later MuMu evidence does not establish physical criteria. [Record](002-android-build-support/tasks.md) |
| [003-forge-math-foundation](003-forge-math-foundation/tasks.md) | 46/13 | Math gateway delivered. Later governance/native checks cover successor source; original physical silicon and timed quickstart observations remain unverified. [Record](003-forge-math-foundation/tasks.md) |
| [004-core-lifecycle-architecture](004-core-lifecycle-architecture/tasks.md) | 75/1 | Core session/World/headless delivery. T045 is explicitly N/A because bespoke software fakes already supply the required capability. [Record](004-core-lifecycle-architecture/tasks.md) |
| [005-world-entity-transform](005-world-entity-transform/tasks.md) | 36/0 | Entity/transform delivery. Two physical obligations remain: SC-002 native-silicon math parity and SC-003 exact OS-surface entity survival. [Record](005-world-entity-transform/closure.md) |
| [006-render-scene-boundary](006-render-scene-boundary/tasks.md) | 48/3 | Extracted render boundary delivered; checked views/content later supersede initial fallbacks/caps. Three physical Android legs remain deferred. [Record](006-render-scene-boundary/closure.md) |
| [007-depth-reverse-z](007-depth-reverse-z/tasks.md) | 26/0 | Reverse-Z delivered; closure T018/T019/T022 hardware parity/visual/resume legs remain deferred despite checked task markers. [Record](007-depth-reverse-z/closure.md) |
| [008-object-runtime-core](008-object-runtime-core/tasks.md) | 67/0 | Object tier stages 1/2 delivered. Cross-table collision limitation superseded by ADR-0013/domain implementation in 010; stage 3 still requires a real consumer. [Record](008-object-runtime-core/closure.md) |
| [009-input-path](009-input-path/tasks.md) | 65/4 | Polling delivery is historical; ordered native acquisition superseded it under ADR-0014/0019/0020 and 010. Keep N/A/interactive/physical limits separate. [Record](009-input-path/closure.md) |
| [010-architecture-remediation](010-architecture-remediation/tasks.md) | 102/0 | P1/P2 final selected Windows/MuMu scope complete in validation-matrix/p2-acceptance and 102 checked tasks. Intermediate closure open rows are historical. Physical/thermal/battery unmeasured; TSan Inconclusive before workload. [Record](010-architecture-remediation/closure.md); [final matrix](010-architecture-remediation/validation-matrix.md), [P2 acceptance](010-architecture-remediation/p2-acceptance.md) |
| [011-playobject-lifecycle](011-playobject-lifecycle/tasks.md) | 111/0 | Managed lifecycle complete in final closure, overriding stale implementation-pending spec prose. Release observability, selected MuMu and root-borrow limits remain. [Record](011-playobject-lifecycle/closure.md) |
| [012-world-level-streaming](012-world-level-streaming/tasks.md) | 113/0 | Authored World/additive delivery complete in owner-approved Windows/MuMu scope. ADR-0026 partially supersedes roots/admission; physical/OS TERM/INIT remains outside scope. [Record](012-world-level-streaming/closure.md) |
| [013-level-centric-management](013-level-centric-management/tasks.md) | 110/0 | Level-centric management complete T001–T110. Final closure/traceability records Windows/MuMu; no physical/FPS/thermal/whole-process-peak claim. [Record](013-level-centric-management/closure.md) |
| [014-playobject-components](014-playobject-components/tasks.md) | 108/0 | Extensible components and Level-v3 complete in agreed Windows/MuMu scope. Full 32-cell matrix, four production cases, layout/traceability/quickstart recorded; physical ARM64, OS TERM/INIT, performance and manual Windows pixel inspection unclaimed. [Closure](014-playobject-components/closure.md) |
| [015-mesh-model-composition](015-mesh-model-composition/tasks.md) | 105/0 | Sectioned meshes (`JETMESH2`/`JETCOOK3`), slot overrides, `.jetmodel` (`Model-v1`), and opt-in Level-v4 composition complete in agreed Windows D3D12 + selected MuMu Android Vulkan Debug scope (`T001`–`T105`, dual `Sandbox`/`ContentValidation` proof, `4` visual PNG captures, `t104` hash-matched closure). Release probe `Inconclusive`; physical ARM64 `Deferred`; OS TERM/INIT, FPS/thermal, and TSan `Unexecuted`. [Closure](015-mesh-model-composition/closure.md) |

## Unchecked task reconciliation

All 24 original unchecked tasks are accounted for below. Successor completion is
limited to the named evidence; no historical checkbox is changed.

| Original task | Disposition/evidence | Remaining limit |
| --- | --- | --- |
| [002 T036](002-android-build-support/tasks.md) | still deferred; [support](002-android-build-support/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [002 T037](002-android-build-support/tasks.md) | still deferred; [support](002-android-build-support/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [002 T049](002-android-build-support/tasks.md) | still deferred; [support](002-android-build-support/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [003 T047](003-forge-math-foundation/tasks.md) | still deferred; [support](003-forge-math-foundation/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [003 T048](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T049](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T050](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T051](003-forge-math-foundation/tasks.md) | superseded workflow; [support](../Docs/Build/Windows.md) | Current build/native/authoring guides replace old command flow; original timer acceptance is not claimed. |
| [003 T052](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T053](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T054](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T055](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T056](003-forge-math-foundation/tasks.md) | still deferred; [support](003-forge-math-foundation/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [003 T057](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [003 T058](003-forge-math-foundation/tasks.md) | still deferred; [support](003-forge-math-foundation/tasks.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [003 T059](003-forge-math-foundation/tasks.md) | completed by successor for current source; [support](010-architecture-remediation/validation-matrix.md) | Final P1 native, fixture, Windows-isolation and governance matrix; historical markers unchanged. Current instructions promoted to maintained guides. |
| [004 T045](004-core-lifecycle-architecture/tasks.md) | explicitly not applicable; [support](004-core-lifecycle-architecture/tasks.md) | Original software-fake/absent-target rationale retained; later catalog does not rewrite the old task. |
| [006 T014](006-render-scene-boundary/tasks.md) | still deferred; [support](006-render-scene-boundary/closure.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [006 T037](006-render-scene-boundary/tasks.md) | still deferred; [support](006-render-scene-boundary/closure.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [006 T044](006-render-scene-boundary/tasks.md) | still deferred; [support](006-render-scene-boundary/closure.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [009 T006](009-input-path/tasks.md) | explicitly not applicable; [support](009-input-path/closure.md) | Original software-fake/absent-target rationale retained; later catalog does not rewrite the old task. |
| [009 T025](009-input-path/tasks.md) | still deferred; [support](009-input-path/closure.md) | Automated half passed originally; interactive original two-triangle observation remains unperformed. Later source/consumer evidence is distinct. |
| [009 T051](009-input-path/tasks.md) | still deferred; [support](009-input-path/closure.md) | Missing original physical/interactive/timed observation; no retroactive acceptance. |
| [009 T052](009-input-path/tasks.md) | still deferred; [support](009-input-path/closure.md) | Physical drag observation unperformed; retired MouseLeft polling limitation superseded by native ordered touch in 010, without a physical claim. |

## Closure obligations beyond checkbox counts

- 005: native ARM64 SC-002 math parity and exact OS-surface SC-003 identity survival
  remain deferred. CreateEntity diagnostics remain an open decision; obsolete
  active-viewpoint roadmap was superseded by ADR-0009/L5 extraction. Historical
  diagnostic retention issue is superseded by ADR-0023 and 010 policy evidence.
- 006: native math, Android visual comparison and surface resume remain deferred.
  Depth delivery followed in 007; built-in content was replaced in 010. Original
  validation-layer follow-up remains unresolved unless separately evidenced.
- 007: closure T018/T019/T022 hardware legs remain deferred, regardless of all tasks
  being checked. Later MuMu scope does not discharge native-silicon criteria.
- 008: stages 1/2 complete, no device leg required by that feature. Domain identity
  succeeded the cross-table limit; World:Object/EntityId widening remains gated.
- 009: FR-004 production collapsed-edge acquisition and Android suite omissions
  were superseded by 010 native event/catalog work; original T025 human and
  T051/T052 physical observations remain distinct. Polling-specific cautions are history.
- 010: final validation matrix/P2 acceptance supersedes intermediate pending work.
  Original Windows collector Failed and Android raw Inconclusive captures remain
  unchanged; separate assessments/recovered evidence have their own scope.
  MuMu accommodation replaces physical thermal acceptance only for that delivery;
  physical temperature/throttling/battery/silicon and TSan remain unmeasured/Inconclusive.
- 011: final closure controls status. Release commands are not Debug callback
  witnesses; force-stop is not root teardown. Physical ARM64 is unclaimed.
- 012/013: final Windows/MuMu deliveries are complete in the explicit owner-approved
  scope. Physical/OS-native TERM/INIT remains unobserved outside that acceptance.
  No FPS/hitch, seamless travel or exact total-process heap guarantee follows.

Components are delivered by Feature 014 in its recorded scope. Stage 3, editor,
spatial/nested/transformed streaming, save games,
seamless/network travel and runtime source hot reload remain future design scope.
Original closure sections provide detailed rationale and retrieval paths.

## Explicit retrieval

```powershell
rg --no-ignore -n --glob '*.md' 'ObjectId' specs/008-object-runtime-core
git ls-files -- specs
```

Ordinary search excludes only these reconciled bodies, historical lifecycle design
and dated reviews. Future features remain visible; upstream sequential numbering
still sees original directories. Missing ignored raw artifacts require the named
owner's original evidence store; a Markdown claim cannot reconstruct their bytes.
