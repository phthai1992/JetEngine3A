# Tasks: Engine Entry Lifecycle

**Input**: Design documents from `/specs/001-engine-entry-lifecycle/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts](contracts/), [quickstart.md](quickstart.md)

**Tests**: Required. The feature specification and constitution require lifecycle ordering, failure, resize/minimize, screenshot, and dependency-boundary coverage.

**Organization**: Tasks are grouped by user story so each delivered slice has a demonstrable outcome.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel once its listed dependencies are complete and it edits different files.
- **[Story]**: Maps a task to a user story in [spec.md](spec.md).
- Every task gives the exact target file path.

## Phase 1: Architecture Approval and Setup

**Purpose**: Satisfy the documented architecture gate and establish the reproducible Windows build foundation. No production source task may start until this phase completes.

- [x] T001 Draft ADR-0004 in `Docs/Architecture/Decisions/0004-use-foundation-application-host.md`, partially superseding ADR-0002 only for the private FoundationHost application-entry exception.
- [x] T002 Record decision-owner approval and `Accepted` status in `Docs/Architecture/Decisions/0004-use-foundation-application-host.md`, then record ADR-0002's narrow partial supersession in `Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md`.
- [x] T003 Amend the permitted foundation boundary, version/sync report, and governance date in `.specify/memory/constitution.md` after T002 acceptance.
- [x] T004 Update lifecycle ownership, dependency rules, module maps, and repository guidance in `Docs/Architecture/01-architecture-overview.md`, `Docs/Architecture/02-module-map.md`, `Docs/Architecture/03-dependency-rules.md`, `Docs/Architecture/04-runtime-lifecycle.md`, and `README.md`; module READMEs will be created with their source modules.
- [X] T005 [P] Create a Windows foundation-toolchain and runtime preflight in `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1` that checks the initialized submodule, v142 toolset, Windows SDK, Direct3D 12 capability, and required Foundation runtime binaries without depending on The Forge sample Art bundle or modifying source directories.
- [X] T006 [P] Keep generated output ignored while ensuring authored `Scripts/Build/Windows/**` remains versioned; cover Debug/Release/Automation binaries, intermediates, compiled shaders, captures, and staged foundation runtime files in `.gitignore`.

**Checkpoint**: ADR 0004 is accepted, architecture documents identify `Launcher/Private/FoundationHost` as the sole private host exception, and the Windows prerequisite check is reproducible.

---

## Phase 2: Foundational Engine Contracts and Build Graph

**Purpose**: Establish the public contracts and private backend foundations required by every user story.

**⚠️ CRITICAL**: No user-story implementation starts before this phase is complete.

- [X] T007 Create the authored Debug/Release/Automation x64 build manifest, solution generator, and staging logic in `Scripts/Build/Windows/JetEngineBuild.psd1`, `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, and `Scripts/Build/Windows/StageFoundationRuntime.ps1`; make Automation test-only and consistently define `AUTOMATED_TESTING` for Launcher and all applicable The Forge App/OS/graphics/resource-loader units; generate the foundation libraries, FSL targets, and staged runtime project graph beneath ignored `Build/Windows/`.
- [X] T008 Create lifecycle-result and build-gated diagnostic types in `Engine/Source/Runtime/Core/Public/RuntimeResult.h`, `Engine/Source/Runtime/Core/Public/BuildConfig.h`, `Engine/Source/Runtime/Core/Public/RuntimeDiagnostic.h`, and `Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp`; compile diagnostics out of Release.
- [X] T009 [P] Define engine-owned launch, input, reload, and render-surface value types in `Engine/Source/Runtime/Application/Public/ApplicationLaunchDesc.h`, `Engine/Source/Runtime/Application/Public/InputSnapshot.h`, and `Engine/Source/Runtime/Application/Public/ReloadReason.h`.
- [X] T010 [P] Define engine-owned graphics handles, surface descriptors, frame contexts, and command-list interfaces in `Engine/Source/Runtime/GraphicsRHI/Public/GraphicsTypes.h`, `Engine/Source/Runtime/GraphicsRHI/Public/RenderSurfaceDesc.h`, `Engine/Source/Runtime/GraphicsRHI/Public/FrameContext.h`, `Engine/Source/Runtime/GraphicsRHI/Public/IGraphicsDevice.h`, and `Engine/Source/Runtime/GraphicsRHI/Public/ICommandList.h`.
- [X] T011 [P] Define game-facing runtime lifecycle callbacks and ownership expectations in `Engine/Source/Runtime/EngineRuntime/Public/IGameRuntimeClient.h` and `Engine/Source/Runtime/EngineRuntime/Public/RuntimeLifecycleTypes.h`; define the minimal game-owned `WorldId`, `World::BeginPlay`, `World::EndPlay`, and `World::IsPlaying` contract in `Framework/Source/GameFramework/Public/World.h` and `Framework/Source/GameFramework/Private/World.cpp` without a Runtime dependency on that header.
- [X] T012 Implement the compact runtime state machine, `BeginShutdown`/`FinalizeShutdown` split, ownership-flag partial-startup cleanup, optional lifecycle-event recording, and development-only main-thread validation directly in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`.
- [X] T013 Implement the public EngineRuntime orchestration contract and private subsystem ownership using only engine-owned types in `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h` and `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`.
- [X] T014 Implement private GraphicsRHI-to-foundation renderer/device, queue, frame, command-list, and resource-registry translation in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp`, `Engine/Source/Runtime/ForgeBackend/Private/ForgeCommandList.cpp`, and `Engine/Source/Runtime/ForgeBackend/Private/ForgeResourceRegistry.cpp`.
- [X] T015 Add a repository boundary checker that permits foundation includes only in ForgeBackend private files and `Launcher/Private/FoundationHost`, rejects public leakage, and detects duplicate entry points in `Tests/Architecture/verify-foundation-boundary.ps1`.
- [X] T016 Add unit coverage for runtime-state transitions, invalid-transition rejection, cleanup idempotence, optional lifecycle event order, and game-stop-before-surface-release on full shutdown in `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`.

**Checkpoint**: The project builds an engine library graph, public headers have no foundation types, EngineRuntime can be tested with a fake GraphicsRHI, and forbidden includes are detectable.

---

## Phase 3: User Story 1 - Launch a Project Through One Engine Entry (Priority: P1) 🎯 MVP

**Goal**: Launch Sandbox through the sole engine entry, open a window, and present an untextured triangle.

**Independent Test**: Build `JetEngineSandbox`, run it in finite-frame automation mode, and verify one window/session reaches a captured triangle frame then completes ordered shutdown.

### Tests for User Story 1

- [X] T017 [P] [US1] Create a finite-frame `Automation|x64` launch/screenshot smoke harness with expected lifecycle assertions and a PNG evaluator: decode RGBA8 and require the 1280x720 capture's rectangle from 12.5% to 87.5% of both dimensions to contain at least 1,024 saturated-red triangle pixels (`R >= 180`, `G <= 130`, `B <= 130`) in `Tests/Integration/entry-lifecycle-smoke.ps1`.
- [X] T018 [P] [US1] Add a Sandbox triangle renderer unit test using a fake `ICommandList` to assert clear, bind, and three-vertex draw order in `Projects/Sandbox/Source/Sandbox/Tests/TriangleRendererTests.cpp`.

### Implementation for User Story 1

- [X] T019 [P] [US1] Add Sandbox-owned FSL triangle shader sources and shader list in `Projects/Sandbox/Content/Shaders/Triangle/`.
- [X] T020 [US1] Implement a Sandbox-private triangle proof that creates its vertex buffer/pipeline and emits `Draw(3)` only through public GraphicsRHI contracts in `Projects/Sandbox/Source/Sandbox/Private/TriangleRenderer.cpp`.
- [X] T021 [US1] Implement the Sandbox game module/factory that participates only through public JetEngine lifecycle and renderer contracts, owns one minimal `GameFramework::World`, and calls its play lifecycle at engine start/stop in `Projects/Sandbox/Source/Sandbox/Public/SandboxGameModule.h` and `Projects/Sandbox/Source/Sandbox/Private/SandboxGameModule.cpp`.
- [X] T022 [US1] Implement the private default-constructible `JetEngineApp : IApp`, including long-lived ApplicationRun/current-session ownership and session-generation increments, set only window defaults in its constructor, delegate lifecycle calls to EngineRuntime, convert private host values, and invoke the sole application-main macro in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`.
- [X] T023 [US1] Wire the Launcher project selection, Sandbox factory, FSL inputs, runtime staging, Debug/Release/Automation executable configuration, a fixed 1280x720 automation client surface, saturated-red triangle/contrasting clear-color inputs, and no-second-main link checks in `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp` and `Scripts/Build/Windows/JetEngineBuild.psd1`.
- [X] T024 [US1] Implement private immutable `AutomationOptions` and persistent `AutomationRunState` in `Engine/Source/Programs/Launcher/Private/FoundationHost/AutomationOptions.h`; accept automation flags only in the `Automation|x64` build, parse `--automation`, `--capture-triangle`, `--fail-stage=initialize|load-surface`, and `--inject-device-reset` in `Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp`; mark the reset consumed before its one post-present injection, require a post-reset frame before final capture/ordinary exit, and retain progress across host `Exit -> Init` in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`.
- [X] T025 [US1] Execute and make the finite-frame Automation triangle launch/capture harness, including its foreground-pixel assertion, pass in `Tests/Integration/entry-lifecycle-smoke.ps1`.

**Checkpoint**: `JetEngineSandbox` is launchable through one entry, shows/captures a triangle, and closes normally without Sandbox inheriting a foundation type.

---

## Phase 4: User Story 2 - Run Predictable Engine and Game Stages (Priority: P1)

**Goal**: Make lifecycle order, startup failures, and shutdown behavior observable and safe.

**Independent Test**: Run a lifecycle-observer game client through normal launch/close, injected `Initialize` and `LoadRenderSurface` failures, and an injected The Forge device reset; verify order, diagnostics, startup-failure cleanup, then complete old-session shutdown and fresh-session initialization after reset.

### Tests for User Story 2

- [X] T026 [P] [US2] Create a lifecycle-observer game client and ordering assertions for normal launch, tick/render, close, and full unload; assert game EndPlay/World end precedes render-surface release in `Engine/Source/Runtime/EngineRuntime/Tests/LifecycleObserverTests.cpp`.
- [X] T027 [P] [US2] Create failure-injection integration cases for initialization and render-surface load, plus a one-shot post-present The Forge device-reset case; assert old game/World shutdown precedes surface release, then old-session `Exit`, new-session `Init/Load`, a new `WorldId`, exactly one reset, and resumed rendering in `Tests/Integration/startup-failure-lifecycle.ps1`.

### Implementation for User Story 2

- [X] T028 [US2] Extend EngineRuntime with named-stage diagnostics, failure injection seams, and reinitialization-safe session cleanup so The Forge `DeviceReset` ends the old session through `Unload/Exit` and permits the following host `Init/Load` to create a new World/session in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` and `Engine/Source/Runtime/EngineRuntime/Public/RuntimeFailure.h`.
- [X] T029 [US2] Make private host `Init` and `Load` invoke EngineRuntime partial cleanup before returning failure; on every full `Unload`, call `BeginShutdown` before `UnloadRenderSurface(Shutdown)`; call `FinalizeShutdown` from `Exit`; during The Forge `DeviceReset`, allow the upstream `Unload -> Exit -> Init -> Load` sequence and make each old-session cleanup/new-session initialization idempotent in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`.
- [X] T030 [US2] Optionally record host-to-runtime lifecycle events and enforce input → tick → render extraction → submission/presentation ordering, plus `BeginShutdown -> UnloadRenderSurface(Shutdown) -> FinalizeShutdown` ordering for full shutdown, directly in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`.
- [X] T031 [US2] Execute and make the lifecycle observer and injected-failure checks pass in `Engine/Source/Runtime/EngineRuntime/Tests/LifecycleObserverTests.cpp` and `Tests/Integration/startup-failure-lifecycle.ps1`.

**Checkpoint**: Normal and startup-failed sessions produce a named, verifiable lifecycle sequence and leave no active frame/render work after failure; a The Forge device reset ends the old session and creates a new one.

---

## Phase 5: User Story 3 - Recover From a Render-Surface Change (Priority: P2)

**Goal**: Resize, minimize, and restore the window without recreating the active game session or world.

**Independent Test**: Script twenty resize/minimize-restore cycles against Sandbox and verify a new surface generation renders the triangle while the same game-session identifier remains active.

### Tests for User Story 3

- [X] T032 [P] [US3] Create scripted resize/minimize/restore integration coverage with surface-generation and game-session assertions in `Tests/Integration/render-surface-reload.ps1`.
- [X] T033 [P] [US3] Add runtime and Sandbox tests proving `UnloadRenderSurface(Resize)` preserves game-session identity and the same `WorldId`/play state, while suppressing frames for zero-sized surfaces, in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` and `Projects/Sandbox/Source/Sandbox/Tests/WorldLifecycleTests.cpp`.

### Implementation for User Story 3

- [X] T034 [US3] Implement surface generation, resize/restore transition validation, and render suppression for unusable surfaces in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` and `Engine/Source/Runtime/GraphicsRHI/Public/RenderSurfaceDesc.h`.
- [X] T035 [US3] Implement swapchain acquisition/recreation, graphics-idle synchronization, and engine-owned reload-reason translation in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp` and `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`.
- [X] T036 [US3] Recreate only Sandbox triangle pipeline/render-target resources for the new surface generation while retaining the same Sandbox `World` instance and play state in `Projects/Sandbox/Source/Sandbox/Private/TriangleRenderer.cpp` and `Projects/Sandbox/Source/Sandbox/Private/SandboxGameModule.cpp`.
- [X] T037 [US3] Execute and make the twenty-cycle resize/minimize/restore check pass in `Tests/Integration/render-surface-reload.ps1`.

**Checkpoint**: The same Sandbox session renders after every supported surface reload, and no presentation occurs while minimized.

---

## Phase 6: User Story 4 - Keep Game Projects Independent of the Foundation (Priority: P2)

**Goal**: Prove Sandbox and Framework use only JetEngine public contracts while the foundation stays inside the approved private implementation paths.

**Independent Test**: Run the static boundary checker and compile Sandbox against public headers only; both succeed with zero foundation application/native graphics references outside permitted paths.

### Tests for User Story 4

- [X] T038 [P] [US4] Add project/framework public-header include and forbidden-symbol fixtures to `Tests/Architecture/fixtures/foundation-boundary/` and assertions to `Tests/Architecture/verify-foundation-boundary.ps1`.
- [X] T039 [P] [US4] Add a public-contract-only Sandbox compile target that excludes all private engine and foundation include roots in `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` and `Scripts/Build/Windows/JetEngineBuild.psd1`.

### Implementation for User Story 4

- [X] T040 [US4] Remove or prevent all foundation/native graphics references from project/framework-facing declarations and document approved handle ownership in `Projects/Sandbox/Source/Sandbox/Public/SandboxGameModule.h`, `Framework/Source/GameFramework/README.md`, and `Engine/Source/Runtime/GraphicsRHI/README.md`.
- [X] T041 [US4] Enforce the approved private host path and exactly-one-entry invariant during the Debug and Release build in `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1` and `Tests/Architecture/verify-foundation-boundary.ps1`.
- [X] T042 [US4] Execute and make the public-contract compile and foundation-boundary validation pass in `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` and `Tests/Architecture/verify-foundation-boundary.ps1`.

**Checkpoint**: Sandbox and Framework are verified consumers of public Engine contracts, while only approved private implementation paths touch the foundation.

---

## Phase 7: Polish and Cross-Cutting Validation

**Purpose**: Finalize documentation, repeatability, quality gates, and end-to-end evidence.

- [X] T043 [P] Update the entry/lifecycle, ownership, failure, thread-affinity, and FoundationHost rationale in `Docs/Architecture/04-runtime-lifecycle.md`, `Docs/Architecture/03-dependency-rules.md`, and `Engine/Source/Programs/Launcher/README.md` to match the implemented behavior.
- [X] T044 [P] Update reproducible build, runtime staging, manual smoke, Automation profile, visual capture predicate, and failure-path commands in `specs/001-engine-entry-lifecycle/quickstart.md`.
- [X] T045 Add Automation-only startup timing directly to the private host: begin a monotonic timer when the foundation-generated `main` constructs static `JetEngineApp`, record elapsed time at presentation of the first triangle frame, and make `Tests/Integration/entry-lifecycle-smoke.ps1` run three clean staged launches; every result must be `<= 5,000 ms` and pass the same-run foreground-pixel assertion.
- [X] T046 Run the complete Debug/Release/Automation validation matrix and record results for launch/close, startup failures, The Forge device-reset/reinitialization, twenty reload cycles, screenshot foreground-pixel assertion, public-header boundary, and generated-output checks in `Tests/Integration/run-entry-lifecycle-validation.ps1`.
- [X] T047 Verify generated solution/projects, JetEngine-owned runtime resource maps/content directories, compiled shaders, captures, binaries, intermediates, derived data, and saved output remain untracked after validation using `.gitignore` and `Tests/Architecture/verify-generated-output.ps1`; preserve only the authored `Scripts/Build/Windows/**` inputs.

**Checkpoint**: Every success criterion in [spec.md](spec.md) has repeatable evidence and the code/documentation boundary matches the accepted ADR.

---

## Dependencies and Execution Order

### Phase Dependencies

- **Phase 1**: Starts immediately. T002 is an external approval gate; T003–T047 are blocked until it is accepted.
- **Phase 2**: Starts after Phase 1 and blocks all user stories.
- **US1 (Phase 3)**: Starts after Phase 2; delivers the MVP triangle proof.
- **US2 (Phase 4)**: Uses the host/runtime delivered by Phase 2 and can start alongside US1 after foundational work, but its final integration check depends on a launchable executable from US1.
- **US3 (Phase 5)**: Depends on US1's working renderer and surface resources; may share only test preparation with US2.
- **US4 (Phase 6)**: Test fixtures can start after Phase 2; final public-contract compile needs the Sandbox module from US1.
- **Phase 7**: Depends on the desired user stories being complete.

### User Story Dependencies

```text
Phase 1 approval → Phase 2 foundations
Phase 2 foundations → US1 (MVP)
Phase 2 foundations → US2 test preparation
US1 launchable executable → US2 integration verification
US1 renderer → US3
US1 Sandbox public module → US4 final compile validation
US1 + US2 + US3 + US4 → Polish
```

### Parallel Opportunities

- T005 and T006 can run in parallel after ADR acceptance.
- T009, T010, and T011 can run in parallel after the build graph exists.
- T017/T018 and T019 can run in parallel after Phase 2.
- T026/T027 can prepare their distinct lifecycle test fixtures in parallel after Phase 2.
- T032/T033 can prepare their distinct resize/minimize test coverage in parallel after the US1 renderer exists.
- T038/T039 can prepare their distinct public-boundary fixtures/compile target in parallel after Phase 2.
- T043 and T044 can update architecture and quickstart documentation in parallel after implementation behavior stabilizes.

## Parallel Example: User Story 1

```text
Task: "Create finite-frame launch/screenshot smoke harness in Tests/Integration/entry-lifecycle-smoke.ps1"
Task: "Add Sandbox TriangleRenderer fake-command-list test in Projects/Sandbox/Source/Sandbox/Tests/TriangleRendererTests.cpp"
Task: "Add Sandbox FSL triangle source in Projects/Sandbox/Content/Shaders/Triangle"
```

## Implementation Strategy

### MVP First

1. Complete Phase 1, including accepted ADR and constitution/documentation update.
2. Complete the build graph, public contracts, EngineRuntime state machine, and private Forge backend in Phase 2.
3. Complete US1 through T025.
4. Stop and validate: one entry, one Sandbox session, visible/captured triangle, clean close.

### Incremental Delivery

1. Deliver US1 as the launchable triangle MVP.
2. Add US2 to make lifecycle order and failure cleanup observable.
3. Add US3 to make surface reload safe without recreating the game session.
4. Add US4 to enforce the long-term public boundary.
5. Run Phase 7 only after every selected story passes its independent test.

## Notes

- `[P]` tasks touch distinct files and can be delegated once their prerequisites are complete.
- `JetEngineApp` remains private to `Launcher/Private/FoundationHost`; no game or public module header may inherit the foundation application type.
- Do not begin T007 or later until the remaining unchecked Phase 1 tasks, T005 and T006, are complete.
