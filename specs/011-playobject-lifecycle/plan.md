# Implementation Plan: PlayObject and PlayWorld Gameplay Layer

**Branch**: `codex/010-architecture-remediation-p1` (actual reused Git branch) | **Date**: 2026-11-02 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/011-playobject-lifecycle/spec.md`

**Workflow feature key**: `011-playobject-lifecycle`. setup-plan reports this logical key through feature.json; no Git branch was created or switched.

**Status**: Phase 0 research and Phase 1 design complete; [ADR-0024 is Accepted](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md#acceptance-record) on 2026-11-02. The architecture approval gate is satisfied. Source implementation and native matrices are complete. Authoritative ownership documents reflect the source. Final device/capture status and remaining external-state limitations are recorded in tasks.md and closure.md.

## Summary

Add a thin GameFramework gameplay layer: PlayObject inherits the existing Object base and owns no native registry authority; checked PlayWorld access binds object and manager operations to an engine-owned World. Public hooks are OnPrepare(), OnStart(), OnUpdate(float), OnStop(reason), OnRelease(); public commands remain self RequestDestroy(), GetWorld().RequestDestroy(ref), manager world.RequestDestroy(ref), SetUpdateEnabled and SetVisible.

Use a no-reference-count application-owned access arena, a private IGameInstance adapter, bounded logical queues and existing Object/Asset/render identities. Extend only the Engine contracts actually missing: persistent session source, post-BeginPlay ready notification, checked World/session cleanup disposition, generic managed-object admission/destruction guards and per-content display-readiness observation. World entity storage and render extraction stay unchanged.

Keep legacy project composition and tests; add an explicit PlayObjects profile in the same two project modules. The same Engine/Launcher builds both. The design does not add another simulation World, engine-to-Framework dependency, GC, reflection, component system, job policy, render thread or importer.

## Technical Context

**Language/Version**: C++17; existing MSVC v142 Windows graph and Android NDK 21.4.7075529/Clang graph. Verify exception handling on JetEngine-owned callback boundaries; use existing ClassInfo/Cast rather than language RTTI. Foundation/Ozz flags remain unchanged.

**Primary Dependencies**: Core, Application, ObjectRuntime, Asset; World/RenderCore and EngineRuntime for private integration. A separate public Host/ integration header consumes the graphics-free EngineRuntime source contract. No GameFramework dependency on Programs, ForgeBackend, Renderer or native graphics APIs.

**Storage**: In-memory native objects/records; existing cooked mesh/texture/material assets. No new persistent wire format or generic data/configuration system.

**Testing**: Existing TestSupport/headless host and native inventory runner; new Framework-owned lifecycle/access/guard/visual integration tests and restricted header compile guards; real managed profile app/input/content/surface probes on Windows and selected MuMu.

**Target Platform**: Windows x64/D3D12, Debug/Release/Automation; Android arm64-v8a/API31+/Vulkan, Debug/Release. Selected MuMu is translated/emulator coverage. No new physical-device claim.

**Project Type**: Native engine/library feature plus two opt-in game-project consumers and build/validation tooling.

**Performance Goals**: Allocation-free copied World/input/borrow tokens; bounded pre-reserved dispatch; exact 1000-object/10000-step oracles. Preserve existing resource ceilings and same-frame extraction. No unmeasured FPS, latency or speedup target.

**Constraints**: 64 scope slots/64 KiB application validation arena; 2048 objects/pending preparations; 4096 commands; 128 types; 64 distinct content tuples; 4 MiB requested Framework metadata and 8 MiB requested native-object bytes/session, 64 KiB/object; 32 KiB observation feedback. No per-object Asset scope/demand fan-out. Application-root borrow lifetime is explicit.

**Scale/Scope**: Seven user stories, 36 requirements, 55 acceptance scenarios and nine outcomes; two object behaviors and a non-object manager in each of two project consumers. Logical scope and protected-resource completion are separately observable.

## Constitution Check

### Before Phase 0

| Principle/gate | Planning disposition |
|---|---|
| I: downward dependencies | Pass: Framework consumes Engine-owned contracts; no World/Renderer knowledge of gameplay implementation. |
| II: Forge containment/math | Pass: no Foundation modification/new include role; exact Core math gateway only. |
| III: Core foundation | Pass: Core remains unchanged. |
| IV: ADR before implementation | Satisfied: ADR-0024 was explicitly accepted on 2026-11-02 for all affected owner scopes. Remaining source/documentation/verification gates still apply. |
| V: ownership/lifetime | Design questions explicitly assigned to research: root arena, callbacks, close readiness, native admission and resource observation. |
| VI: proportional verification | Each public seam has native/header/lifecycle oracles; no implementation success claimed. |
| VII: generated output | Only authored planning/ADR files are written. Future outputs remain under ignored roots. |
| Two-consumer rule | Concrete project-owned mover/target prototypes precede extraction into reusable Framework; no generic component/provider machinery. |

No unjustified constitution exception is proposed. Existing accepted decisions are not semantically rewritten.

### After Phase 1

Pass for the design package: [research](research.md), [data model](data-model.md), [public API](contracts/gameplay-api.md), [integration](contracts/runtime-integration.md), [validation](contracts/validation-contract.md) and [ADR-0024](../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md) resolve all design questions. The arena has an explicit application-root lifetime and no RC/global resolver. Callback and native ownership paths are distinct. Readiness is based on actual rendering completion, with feedback qualified by scope/device/surface.

**Execution gate:** ADR-0024 is Accepted, with explicit owner approval `ok, duyệt ADR-0024` recorded on 2026-11-02 after the review fixes. T001 (clean review) and T002 (approval/index/lineage) are complete; do not request approval again for this scope. Baseline/prototypes remain T003–T006, and authoritative ownership/lifecycle/module synchronization remains T007 before generic Engine/Framework source changes. Existing task dependencies and verification obligations remain binding.

## Project Structure

### Documentation (this feature)

```text
specs/011-playobject-lifecycle/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── tasks.md
├── checklists/requirements.md
└── contracts/
    ├── gameplay-api.md
    ├── runtime-integration.md
    └── validation-contract.md

Docs/Architecture/Decisions/
└── 0024-playobject-and-playworld-gameplay-layer.md
```

tasks.md was generated by the subsequent speckit-tasks phase and contains 111 implementation/verification tasks; T001/T002 are complete and the remaining 109 are unchecked.

### Source Code (repository root; implemented)

```text
Framework/Source/GameFramework/
├── Public/
│   ├── PlayObject.h
│   ├── PlayWorld.h
│   ├── PlayGame.h
│   ├── PlayTypes.h
│   ├── PlayInput.h
│   ├── PlayObjectBorrow.h
│   ├── PlayTypeRegistry.h
│   └── Host/PlayApplication.h
├── Private/
│   ├── PlayApplication.h / PlayApplication.cpp
│   ├── PlaySessionAdapter.h / PlaySessionAdapter.cpp
│   ├── PlayWorldState.h / PlayWorldState.cpp
│   ├── PlayDispatcher.h / PlayDispatcher.cpp
│   ├── PlayAdmission.h / PlayAdmission.cpp
│   └── PlayVisuals.h / PlayVisuals.cpp
├── Tests/
│   ├── PlayLifecycleTests.cpp
│   ├── PlayWorldAccessTests.cpp
│   ├── PlayObjectAdmissionTests.cpp
│   ├── PlayLookupInputTests.cpp
│   ├── PlayCloseFailureTests.cpp
│   ├── PlayVisualStatusTests.cpp
│   └── GameFrameworkPublicContractCompile.cpp
└── README.md

Engine/Source/Runtime/ObjectRuntime/
├── Public/Object.h
├── Public/ObjectTable.h
├── Public/ClassInfo.h
├── Private/ObjectTable.cpp
└── Tests/ObjectAdmissionTests.cpp

Engine/Source/Runtime/EngineRuntime/
├── Public/IGameInstance.h
├── Public/IGameInstanceSource.h
├── Public/GameContentStatus.h
├── Public/EngineRuntime.h
├── Private/EngineRuntime.cpp
├── Private/WorldContext.h
├── Private/WorldContext.cpp
└── Tests/GameSourceAndCheckedCleanupTests.cpp

Engine/Source/Runtime/RenderCore/Public/RenderContentObservation.h
Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp
Engine/Source/Runtime/Renderer/Public/SceneRenderer.h
Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp

Engine/Source/Programs/Launcher/Private/
├── LauncherProjectBootstrap.h / LauncherProjectBootstrap.cpp
└── FoundationHost/JetEngineApp.cpp

Projects/Sandbox/
├── Project.psd1
└── Source/Sandbox/
    ├── Public/SandboxPlayGame.h
    ├── Public/SandboxPlayApplication.h
    ├── Private/SandboxPlayGame.cpp
    ├── Private/SandboxPlayApplication.cpp
    └── Tests/SandboxPlayGameTests.cpp

Projects/ContentValidation/
├── Project.psd1
└── Source/ContentValidation/
    ├── Public/ContentValidationPlayGame.h
    ├── Public/ContentValidationPlayApplication.h
    ├── Private/ContentValidationPlayGame.cpp
    ├── Private/ContentValidationPlayApplication.cpp
    └── Tests/ContentValidationPlayGameTests.cpp

# Existing legacy project types and tests remain at their current paths.

Scripts/Build/
├── JetEngineModules.psd1
├── ResolveJetEngineBuildGraph.ps1
├── GenerateProjectComposition.ps1
├── Windows/GenerateJetEngineSolution.ps1
├── Windows/StageFoundationRuntime.ps1
├── Android/GenerateJetEngineAndroidProject.ps1
├── Android/BuildJetEngineAndroid.ps1
├── Android/StageAndroidRuntime.ps1
└── Android/JetEngineAndroidBuild.psd1

Tests/
├── Validation/JetEngineValidation.psd1
├── Validation/run-validation.ps1
├── Validation/ValidationEvidence.ps1
├── Architecture/verify-module-dependencies.ps1
├── Architecture/verify-object-access-contracts.ps1
├── Integration/playobject-production-windows.ps1
└── Integration/playobject-production-android.ps1
```

**Structure Decision:** Extend the reserved GameFramework module, not World or a second simulation container. Framework-owned tests may use existing Engine test support under the catalog's test exception. Ordinary authoring headers compile without World.h, ObjectTable.h, EngineRuntime.h, RHI or private paths; Host/PlayApplication.h is an explicitly separate integration surface. This is checked, not inferred from transitive include availability.

## Phase 0 Result

Ten research decisions resolve placement, access expiry, root injection, checked lifecycle integration, native admission backdoors, error/API shapes, dispatch cohorts, visual feedback, legacy compatibility and limits. See [research.md](research.md). No unresolved clarification placeholder remains.

## Phase 1 Result

- [data-model.md](data-model.md): records, identity associations, arena/epoch rules, states, memory ownership and limits.
- [contracts/gameplay-api.md](contracts/gameplay-api.md): concrete signatures, callbacks, world/manager entry, lookup/input borrows, transform/visual/viewpoint behavior and errors.
- [contracts/runtime-integration.md](contracts/runtime-integration.md): Engine seats, ObjectRuntime guards, safe close/retry, root ownership and display-status feedback.
- [contracts/validation-contract.md](contracts/validation-contract.md): requirement/outcome traceability, test targets, managed production evidence, caps and compatibility.
- [quickstart.md](quickstart.md): runnable prerequisites, native/profile/production commands, fixture prerequisites and observed evidence limits.
- Accepted ADR-0024: the full cross-module decision, alternatives, migration and recorded affected-owner approval.

## Implementation Sequence for Later Task Generation

| Stage | Deliverable and completion oracle | Dependency |
|---|---|---|
| S0 | Record accepted ADR-0024 authority/index/lineage (T001/T002 complete); track authoritative ownership/lifecycle synchronization at T007 before generic source changes. | Reviewed package and explicit owner approval |
| S1 | Implement project-owned input mover/time target prototypes using existing public contracts; prove their shared lifetime needs in both projects before extracting generic support. | S0 |
| S2 | Generic ObjectRuntime initialized admission and request guards, legacy defaults, raw-create/register/destroy negative tests, unchanged identity/ClassInfo layouts. | S1 |
| S3 | IGameInstanceSource, read-only context fields, OnWorldReady and checked World/session cleanup propagation; fake source/ready/close/shutdown tests, candidate retention and safe failed-tick behavior; host ownership gating. | S2 |
| S4 | App arena, public values and private session adapter; explicit registration, typed/named creation, fixed cohorts, five hooks, manager invocation, safe borrows/input and two-pass cleanup. | S3 |
| S5 | Placement/viewpoint/visual selection, minimal Renderer/RenderCore status feedback and engine query; real-completion observation tests, no per-object asset fan-out or cache-eviction change. | S4 |
| S6 | Legacy/PlayObjects profile plumbing, two real managed consumers with preserved scene populations, receipt/output isolation, generic managed-production probes. | S5 |
| S7 | Complete all declared native configurations, headers/guards, 55 scenario coverage, scale/reset/surface/failure workloads and independent visual/device evidence; reconcile docs and archives. | S6 |

Every stage leaves Windows buildable; changed public contracts also compile/run their applicable Android native tests. Do not combine World storage, extraction and GPU-backend rewrites; none is needed. Keep normal gameplay owner-thread-only and the existing default worker count/publication policy.

## Verification Strategy

Use the exact command matrix in [quickstart.md](quickstart.md) and oracles in [validation-contract.md](contracts/validation-contract.md). Legacy regression and managed adoption are independent. Old Feature010 bundles remain historical and cannot sign off this feature. Test receipts include composition profile, source/catalog/toolchain/configuration/artifact/fixture identities. Managed targets/profiles and their native/production commands are implemented and exercised; closure.md records actual evidence and observability limits.

## Review Resolutions Before Implementation

- **I1 — Admission failure paths:** CreateInitialized catches factory/constructor exceptions; the allocation-free private ObjectBinder remains noexcept and rejects by returning false. Both paths unwind unpublished native/Framework reservations, burn the candidate generation and leave output unchanged. T011/T013/T031 verify this distinction; a throwing binder is not a recoverable exception test.
- **U1 — Lookup results:** The [API matrix](contracts/gameplay-api.md#inspection-and-typed-lookup-result-matrix) is authoritative. Inspect/Find return successful Pending/Ending/Expired states without a borrow for well-formed same-World targets; compatible Ready Find returns a checked borrow. Invalid/foreign references, incompatible live types, closed views and unsupported scopes return errors with no usable state/borrow. Validate scope before target access and type-check live records before returning typed lookup results. T032/T080/T081/T087 cover the exact matrix and storage reuse.
- **C1 — Ending cause and failure:** Accepted RequestDestroy followed by a returned/throwing OnUpdate failure keeps Removed, records the update failure independently, attempts required Stop/Release once and still updates unrelated eligible peers. Without a prior ending cause the failure selects UpdateFailed. T069/T071/T072/T078 carry this explicit oracle.

The I1/U1/C1 corrections alone conferred no approval. The owner subsequently accepted ADR-0024 explicitly on 2026-11-02; that recorded acceptance does not claim source implementation or a native/device test pass.

## Material Risks and Mitigations

| Risk | Required mitigation |
|---|---|
| Post-session use through a dangling owner | Application-owned no-RC arena; validate scope before provider; distinguish application-root borrow boundary explicitly. |
| Native ObjectAccess bypass | Generic admission/request guards and initialized binding; no lifecycle dispatch in destructors. |
| Cleanup error loses candidate/old World | Checked close result with releaseReady, retained close state, no Tick/extraction/replacement while incomplete. |
| Cleanup callbacks replay on retry | Attempt flags committed before call; retry internal drain only; completed errors remain reported. |
| Fake visual Ready | Query real cache/pipeline state, scope/device/surface stamps and fixed failure feedback. |
| Existing validations silently run old consumer | Explicit profile provenance and isolated outputs; managed harness refuses legacy receipts. |
| “Bounded memory” overclaims | Separate requested metadata/object bytes, native pools and game allocations; unchanged process/resource budgets. |

## Planning Verification Record

This planning-phase record originally validated document structure, references, requirement traceability and feature-path resolution only. Subsequent implementation and executed native/production/capture gates are recorded separately in closure.md and executed-evidence.md; the planning checks themselves are not runtime evidence.

Planning verification on 2026-11-02 passed: all generated design artifacts and the ADR index have valid local links and balanced Markdown fences; the validation matrix covers all36 requirements/nine outcomes and55 scenario ranges; all seven PowerShell guide blocks parse without execution; Spec Kit resolves this feature and its complete Phase1 document set. At that original planning checkpoint ADR-0024 remained Proposed and tasks.md was absent as required for that phase. The subsequent task generation and review-resolution synchronization do not change ADR acceptance or claim runtime results. Subsequently, the owner explicitly accepted ADR-0024; the current acceptance record and status above govern.
