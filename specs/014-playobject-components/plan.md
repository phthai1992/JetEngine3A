# Implementation Plan: Extensible PlayObject Components

**Feature selector**: 014-playobject-components | **Date**: 2026-11-07 | **Spec**: [spec.md](spec.md)

**Git branch**: codex/010-architecture-remediation-p1 (retained; setup resolves the feature independently through local selection).

**Input**: specs/014-playobject-components/spec.md.

**Status**: T001?T108 complete in the agreed Windows/MuMu scope; see [closure](closure.md). Earlier checkpoints retain their original narrower scope.
ADR-0027 approval is recorded on 2026-11-07. Baseline/G1 receipts remain in
[baseline](evidence/baseline.md) and [layout accounting](evidence/layout-accounting.md).
Registration/admission/lookup retain their [original scoped record](evidence/admission-lookup.md).
The [US1 checkpoint](evidence/us1.md) records diagnostics, initial Prepare/Start,
independent updates, two project-owned component samples, Windows Debug/Release
execution and Android compilation. The [T026–T031 checkpoint](evidence/runtime-add-access.md)
adds frozen ordinary-add cohorts and retained component/owner access.
[T032–T037](evidence/runtime-mutation.md) adds runtime removal, deferred update
flags, certified key/native reaping and executed mutation/access/rollback controls.
[T038–T047](evidence/lifecycle.md) completes lifecycle failure containment,
global Stop-before-Release, certified retry and scoped surface/replacement tests.
T048–T050 add native checked World reparent and scene graph test authoring; see
[reparent foundation](evidence/reparent-foundation.md). T051–T058 implement current
scene placement, queued checked attachment, copied operation outcomes and close
cancellation; all four formerly guarded public topology oracles now execute.
See [scene attachment evidence](evidence/scene-attachment.md) for Windows
Debug/Release execution and same-source Android build/compile controls.
T059–T069 implement mesh/camera adapters, shared tuples, visibility restoration
and explicit view selection; see [mesh/camera evidence](evidence/mesh-camera.md).
T070-T079 add v3 codecs, pure charged preparation, Host composition/view selection,
nested source normalization and wire controls; see
[authored component foundation](evidence/authored-components-foundation.md).
T080-T085 add explicit v3 authoring, operation-isolated in-place migration,
real project component checkers and Windows/Android cooked fixtures; see
[authored component evidence](evidence/authored-components.md). Production/device
acceptance was later work at that checkpoint; the final scoped closure is linked above.

T086–T092 implement independent consumer controls, actual copied census,
component-probe selection/scenarios and two cataloged v3 Levels. The
[consumer checkpoint](evidence/consumer-probes.md) records scoped validation;
T093–T096 implement the production assessor, Windows/Android runners and fixture
inventory integration; see [production tooling](evidence/production-tooling.md).
Full platform and production acceptance remain T097–T098.

## Summary

Build an extensible L6 component authoring system on existing GameFramework:
user types, runtime add/remove, checked refs/borrows, shared lifecycle, spatial
attachment, built-in mesh/camera adapters and Level-v3 composition.
Reuse the session ObjectTable, one World, existing renderer snapshots/services
and explicit host codecs. Do not introduce UObject/GC/reflection, a generic ECS
or a new runtime module.

The feature covers roadmap foundation/scene adapters/component authoring.
Multi-material sections, model/prefab inheritance, glTF import, project tools and
advanced renderer work remain later features.

## Technical Context

**Language/Version**: C++17; Windows PowerShell build/validation tooling; Python
documentation/wire checks; host TOML source, existing canonical cooked values.

**Primary Dependencies**: current Core math/RuntimeResult/Owned, ObjectRuntime
ClassInfo/ObjectTable, GameFramework access arena/dispatcher, World, existing
Asset/RenderCore/Renderer services, SceneFramework/WorldLevelTool and pinned
host-only parser. No new third-party dependency or module edge.

**Storage**: bounded private component arrays in PlayWorldState-owned state,
native component objects in the existing session ObjectTable, spatial data in
World, configuration/scratch in the existing source plan pool. Definitions retain
JETCOOK2; technical assets retain JETCOOK1.

**Testing**: existing GameFramework/ObjectRuntime/World/SceneFramework/host/project
native targets, ordinary-header compile controls, canonical wire/cooker/migration
fixtures, two project-owned consumers and separate observed production evidence.

**Target Platform**: Windows MSVC/Windows SDK Debug/Release/Automation; Android
clang/NDK Debug/Release under repository-pinned tooling. Runtime device selection
is explicit; build success alone is not device acceptance.

**Project Type**: native engine/framework libraries, host tools and independent
game consumers; no web/mobile application scaffold.

**Performance Goals**: finite cohorts and bounded metadata/commands; no hook
recursion or iterator invalidation; 100 mutation cycles with no net retained
members. No FPS/hitch/parallel-tick promise is introduced.

**Constraints**: owner-thread apply; existing math/Forge boundaries; immutable
qualified identity; no new per-component arena/Asset scope; precise failure and
certified cleanup. KeepWorld must reject non-TRS-representable shear unchanged.

**Scale/Scope**: 2048 owners, accepted target 8192 total components/64 per owner including
roots, 128 shared native types, 4096 shared commands; unchanged 4-MiB metadata,
8-MiB native request, 64-KiB/object, 4-MiB plan and transform-capture bounds.
Actual aggregate sizeof fit is an implementation admission gate, not a measured
result of this plan.

## Constitution Check

Gate review applies to design first and again after contracts. Planning may
record a proposed change; it may not execute it before acceptance.

| Principle | Pre-research/design evaluation | Post-design evaluation |
| --- | --- | --- |
| I — Dependency direction | PASS: L6 consumes existing lower public contracts | PASS: no World/Renderer dependency on Framework; host/runtime ownership remains separate |
| II — Forge containment | PASS: exact Core math gateway only | PASS: reparent uses approved aliases/scalars, no upstream decomposition/helper includes |
| III — Core scope | PASS: no new Core gameplay/asset responsibilities | PASS: component storage/dispatch stays GameFramework, semantics stays SceneFramework |
| IV — Accepted architecture | PASS: actual full-scope ADR-0027 approval recorded 2026-11-07 | PASS: G0 complete; maintained targets synchronized, implementation/layout/evidence remain separate |
| V — Ownership/lifetime | PASS: one owner/table/World retained | PASS: refs, issuer checks, safe points, root ownership, operation outcomes and cleanup specified |
| VI — Verification | PASS: spec explicitly requires testable outcomes | PASS: per-story native/fixture and production evidence mapped; no runtime pass claimed |
| VII — Generated output | PASS: authored planning only | PASS: receipts/packages stay in ignored Saved/Intermediate/Binaries roots |

### Execution gates

- **G0 Architecture:** record actual owner acceptance of
  [ADR-0027](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
  and synchronize maintained contracts/index/layers/profile boundaries without
  rewriting accepted historical bodies. PASS 2026-11-07: T001–T002 complete,
  with current and accepted-target behavior kept distinct.
- **G1 Layout/admission:** validate proposed compact layouts and aligned aggregate
  accounting on both toolchains before enabling defaults. Stop for reviewed
  correction if 8192/64 cannot fit unchanged budgets. PASS 2026-11-07 for the
  T004–T012 foundation; measured records/arrays fit unchanged ceilings on MSVC
  and Android clang. Functional admission/scene/runtime accounting remains in
  its story tasks and T100.
- **G2 Compatibility:** each integration retains old APIs/profiles/schema vectors
  and existing cleanup authority; no mixed-binary ABI or silent migration.
- **G3 Evidence:** all seven stories and FR/SC outcomes require actual passing
  observations in their selected platform/device scope before feature closure.

## Project Structure

### Documentation (this feature)

~~~text
specs/014-playobject-components/
  spec.md
  checklists/requirements.md
  plan.md
  research.md
  data-model.md
  quickstart.md
  contracts/
    component-api.md
    lifecycle-access.md
    scene-rendering.md
    level-format.md
    validation.md
  tasks.md
~~~

### Source Code (repository root)

The foundation headers, state, minimal metadata/hooks and limits tests below
are present after T004–T012. Other new paths remain planned story work.

~~~text
Framework/Source/GameFramework/
  Public/
    PlayComponentTypes.h
    PlayComponentBorrow.h
    PlayComponent.h
    ComponentBuilder.h
    SceneComponent.h
    StaticMeshComponent.h
    CameraComponent.h
    PlayObject.h / PlayTypeRegistry.h / PlayTypes.h / PlayWorld.h  [extend]
    Host/PlayLevelContent.h                                    [extend]
  Private/
    PlayComponent.cpp
    PlayComponentState.h/.cpp
    PlayComponentAdmission.cpp
    PlayComponentDispatcher.cpp
    PlayComponentBorrow.cpp
    PlayComponentDiagnostics.cpp
    SceneComponent.cpp
    StaticMeshComponent.cpp
    CameraComponent.cpp
    PlayApplication.h/.cpp / PlayWorldState.h/.cpp              [extend]
    PlayAdmission.cpp / PlayDispatcher.cpp / PlayVisuals.cpp   [extend]
    PlaySessionAdapter.h/.cpp / PlayLevelManager.cpp           [extend]
  Tests/
    PlayComponentAdmissionTests.cpp / PlayComponentLookupTests.cpp
    PlayComponentMutationTests.cpp / PlayComponentLifecycleTests.cpp
    PlayComponentCloseFailureTests.cpp / PlayComponentLimitsTests.cpp
    PlayComponentDiagnosticTests.cpp
    SceneComponentTests.cpp / MeshComponentTests.cpp / CameraComponentTests.cpp
    Contracts/component-authoring.cpp and expected-failure controls

Engine/Source/Runtime/World/
  Public/World.h                                              [extend]
  Private/PlacementReparent.h/.cpp
  Tests/EntityReparentTests.cpp

Framework/Source/SceneFramework/
  Public/ComponentTypeCodec.h
  Public/LevelDocument.h / WorldTypeRegistry.h                 [extend]
  Public/Host/LevelStreamingApplication.h / ContentCheck.h     [extend]
  Private/PreparedLevel.h/.cpp / CookedLevelDocument.cpp        [extend]
  Private/WorldTypeRegistry.cpp / LevelContentSession.cpp      [extend]
  Private/LevelStreamingApplication.cpp                       [extend]
  Tests/ComponentCompositionTests.cpp

Framework/Source/Programs/WorldLevelTool/
  Private/SourceDocumentParser.cpp / WorldLevelCooker.cpp       [extend]
  Private/Main.cpp / AuthoringOperations.h/.cpp                [extend]
  Tests/SourceSchemaTests.cpp / AuthoringOperationsTests.cpp   [extend]

Projects/Sandbox/Source/Sandbox/Private/SandboxComponents.h/.cpp
Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponents.h/.cpp
Projects/*/Source/*/Tests/*ComponentTests.cpp                   [explicit per-project tasks]
Tests/Integration/component-cooker.ps1
Tests/Integration/ComponentEvidence.ps1
Tests/Integration/component-production-windows.ps1
Tests/Integration/component-production-android.ps1
Scripts/Build/JetEngineModules.psd1                            [extend catalogs]
Scripts/Build/PrepareComponentMigration.ps1                    [isolated v2 receipt helper]
Tests/Validation/JetEngineValidation.psd1                      [extend controls]
Engine/Source/Runtime/EngineRuntime/Public/LevelTransitionTypes.h [opt-in probe value]
Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h        [critical diagnostic seat]
Engine/Source/Runtime/EngineRuntime/Tests/ComponentDiagnosticBridgeTests.cpp
Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.h/.cpp [probe]
Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp [probe]
~~~

**Structure Decision**: extend current owning modules; private component state is
owned by the existing PlayWorldState and reuses its application arena/source.
No per-owner registries, public private-header includes or component pointers in
render packets. World/Renderer storage is not replaced with an ECS.

## Phase 0 — Research results

[research.md](research.md) resolves identity/admission, callback issuer retention,
initial Ready, actual mutation boundary, layout strategy, TRS/shear rejection,
visibility restoration, startup selection, semantic/wire ownership, normalization
and validation catalogs. No unresolved design question remains.

Important implementation traps are explicit: root creation cannot nest in the
ObjectTable binder; owner-ID-only permission checks are insufficient; initial
component Ready differs from public population publication; old SetParent permits
cases the new checked operation must reject; hiding clears native render content.

## Phase 1 — Design artifacts

- [Data model](data-model.md): immutable identities, keys, phases, operation state,
  exact field/budget constraints and aggregate accounting.
- [Component API](contracts/component-api.md): fixed method names, result/borrow
  conventions, registration, default composition and adapter configuration.
- [Lifecycle/access](contracts/lifecycle-access.md): authority table, startup Ready
  exception, cohort order, failure/close and terminal reserve.
- [Scene/render](contracts/scene-rendering.md): checked reparent numerics,
  topology outcomes, visual tuples and explicit camera selection/host bridge.
- [Level format](contracts/level-format.md): v3 grammar, codecs, normalization,
  exact dependency rules, schema migration and compatibility vectors.
- [Validation](contracts/validation.md), [quickstart](quickstart.md): native,
  authored, production and device observations kept separate.

## Implementation sequence

1. Close G0; freeze baseline receipts and declarations.
2. Establish compact shared values/state/issuer/layout accounting.
3. US1: registration, atomic owner/root admission, refs/lookup and user components.
4. US2: runtime mutation, deferred cohorts, remove and authority invalidation.
5. US3: complete lifecycle/rollback/close ordering and failure certification.
6. US4: scene graph, atomic checked reparent and bounded topology status.
7. US5: mesh/camera adapters, shared content/visibility and legacy compatibility.
8. US6: Level-v3 codecs, Host selection bridge, normalization/wire/migration.
9. US7: independent consumers, cross-platform/capacity and production evidence.
10. Reconcile traceability, docs and actual results; leave no required
    Failed/Deferred/Inconclusive gate relabeled as passed.

US1 is the first functional MVP on the common foundation. It is not sufficient
for full feature acceptance; US2/US3 provide the production mutation/teardown
guarantees required before broader rollout. US4 and US6 can be designed/tested in
isolated fixtures after shared contracts; actual integration follows their listed
dependencies. Native builds sharing output roots run sequentially.

## Complexity Tracking

No constitution exception is waived by this plan. The explicit component product
requirement justifies ADR-0027's accepted replacement of ADR-0008's L6 component
deferral; the general shared-extraction gate remains. Layout proof and real consumer/device observations remain
execution work rather than fictional research results.

No new module/dependency/GC/reflection/ECS mechanism is introduced. Root
replacement, cross-owner attachment, material sections, prefab inheritance and
advanced camera behaviors remain outside this feature.
