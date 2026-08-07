---
description: "Task list for Core Lifecycle Architecture"
---

# Tasks: Core Lifecycle Architecture

**Input**: Design documents from `/specs/004-core-lifecycle-architecture/`

**Prerequisites**: [plan.md](./plan.md), [spec.md](./spec.md), [research.md](./research.md), [data-model.md](./data-model.md), [contracts/](./contracts/)

**Tests**: Test tasks ARE included. The specification requests them explicitly — User Story 3 is entirely about verifiability, FR-034 through FR-036 mandate specific test infrastructure, SC-010 requires every stated rule to be covered, and Constitution principle VI forbids merging implementation without proportional verification.

**Organization**: Tasks are grouped by user story. Because this feature is an architecture refactor, the shared skeleton is unusually large and lives in Phase 2; each user story phase then implements and verifies one behavior on top of it.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel — different files with no dependencies, **or** independent additions to a shared file via this repo's self-registering `JET_TEST` macros (no shared state, no read-after-write ordering between the additions). Several test-task clusters below share one target test file for this reason; each task appends one independent `JET_TEST` block.
- **[Story]**: Which user story this task belongs to (US1–US6)
- Every task names its exact file path

## Path Conventions

Native modular engine layout per [plan.md](./plan.md):

- Engine runtime modules: `Engine/Source/Runtime/<Module>/{Public,Private,Tests}/`
- Test infrastructure: `Engine/Tests/`
- Framework: `Framework/Source/GameFramework/`
- Project: `Projects/Sandbox/Source/Sandbox/`
- Build manifests: `Scripts/Build/Windows/JetEngineBuild.psd1`, `Scripts/Build/Android/JetEngineAndroidBuild.psd1`

---

## Phase 1: Setup (Governance and Scaffolding)

**Purpose**: Clear the blocking governance gate and create the module skeleton

**⚠️ GATE**: T001 must be accepted before any task from T005 onward may merge. This mirrors the ordering used by feature 003 and is required by Constitution principle IV.

- [x] T001 Write ADR-0007 in `Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md` covering all four triggers: moving the world container from Framework to Engine, adding the `World` runtime module, changing the public runtime lifecycle, and removing graphics members from the public game contract. Include affected owners, dependency direction and lifetime, the three alternatives from [research.md](./research.md) R1, consequences, verification strategy, and migration plan
- [x] T002 [P] Obtain affected-owner approval and record it in the status section of `Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md`
- [x] T003 [P] Create the module skeleton at `Engine/Source/Runtime/World/` with `Public/`, `Private/`, `Tests/`, and `README.md` stating ownership, allowed dependencies, and the explicit exclusion of gameplay semantics
- [x] T004 [P] Add `Docs/Architecture/08-core-lifecycle-design.md` to the index in `Docs/Architecture/README.md`

**Checkpoint**: ADR-0007 accepted; module skeleton exists; nothing else may merge before this point

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: The shared lifecycle skeleton every user story is verified against

**⚠️ CRITICAL**: No user story work can begin until this phase is complete

### Values and vocabulary

- [x] T005 [P] Create `FrameTime` in `Engine/Source/Runtime/Application/Public/FrameTime.h` with `deltaSeconds`, `realDeltaSeconds`, `worldTimeSeconds`, `tickIndex`, `frameIndex`, and `paused`, per [data-model.md](./data-model.md)
- [x] T006 [P] Create `FramePhase` in `Engine/Source/Runtime/EngineRuntime/Public/FramePhase.h` with the nine ordered phases and a `FramePhaseName` helper returning a stable `const char*`
- [x] T007 [P] Create `WorldId` and `WorldGeneration` in `Engine/Source/Runtime/World/Public/WorldId.h` — explicit construction, equality, no arithmetic, zero meaning "no world"
- [x] T008 [P] Create `WorldDesc` in `Engine/Source/Runtime/World/Public/WorldDesc.h` with `name` and an engine-uninterpreted `userTag`

### World container

- [x] T009 Create `World` and `WorldPhase` in `Engine/Source/Runtime/World/Public/World.h` and `Engine/Source/Runtime/World/Private/World.cpp`, exposing identity, generation, phase, and accumulated time publicly, with `BeginPlay`, `Tick`, `FlushPendingRelease`, and `EndPlay` reachable only by the engine (depends on T005, T007, T008). Construction itself is public (needed for World's own tests and WorldContext's ownership); only the four lifecycle operations are friend-restricted (to `WorldContext`, plus a narrow `WorldTestAccess` friend used only by `WorldLifetimeTests.cpp`).
- [x] T010 Add the pending-release queue and its idempotent double-release behavior to `Engine/Source/Runtime/World/Private/World.cpp`, with a test-only synthetic request type so the mechanism is exercisable while the queue has no production consumer (depends on T009)

### Session state

- [x] T011 Split `RuntimeSessionState` into `SessionState` and `SurfaceState` in `Engine/Source/Runtime/EngineRuntime/Public/RuntimeLifecycleTypes.h`, and add the `CanTick` / `CanRender` derived predicates
- [x] T012 Create the constant precondition table in `Engine/Source/Runtime/EngineRuntime/Private/LifecycleTransitionTable.h` covering all eight operations from [data-model.md](./data-model.md) (depends on T011)

### Engine seats

- [x] T013 Rename `IGameRuntimeClient.h` to `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` and reshape it to the six operations in [contracts/game-instance-contract.md](./contracts/game-instance-contract.md), keeping the graphics members temporarily; in the same task, update `Projects/Sandbox/Source/Sandbox/` to implement the six new operations (depends on T008, T009). Done together with T031's real population rather than a separate stub interval, since both landed in the same pass.
- [x] T014 Create the world slot in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.h` and `WorldContext.cpp` holding the current world, at most one pending request, and the world generation counter (depends on T009, T013)
- [x] T015 Restructure `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` around the nine named phases, with every phase dispatched every frame and the extraction and rendering phases reserved and empty (depends on T006, T012, T014). `Tick` realizes BeginFrame..DeferredRelease; `RenderFrame` realizes Extract..EndFrame — matching the two host-driven entry points the frame was already split across.

### Diagnostics and build

- [x] T016 [P] Extend `Engine/Source/Runtime/Core/Public/RuntimeDiagnostic.h` and `Private/RuntimeDiagnostic.cpp` with a caller-supplied phase name and an integer world generation, adding no `Core` dependency per [research.md](./research.md) R3
- [x] T017 Add the `World` module target and its test target to `Scripts/Build/Windows/JetEngineBuild.psd1` (depends on T009). The empty `GameFramework` project (all content moved to `World` per ADR-0007) was removed from the manifest, matching how other not-yet-populated modules (`Asset`, `Renderer`) are simply absent rather than carrying a zero-source project.
- [x] T018 Add the same targets to `Scripts/Build/Android/JetEngineAndroidBuild.psd1` in the same contribution as T017 (depends on T017). Also fixed two hardcoded `GameFramework` references in `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` and `Tests/Architecture/verify-generated-output.ps1` that were outside the manifest and would otherwise have broken Android generation.

### Minimal test host

- [x] T019 [P] Create `Engine/Tests/NullGraphicsDevice.h` implementing the graphics contract with no backend, reporting a loadable surface and always-skipped frame acquisition
- [x] T020 Create the minimal `Engine/Tests/HeadlessHost.h` and `HeadlessHost.cpp` able to drive initialize, update, and shutdown using only public engine contracts and containing no foundation type (depends on T015, T019)
- [x] T021 Register the headless test targets in `Scripts/Build/Windows/JetEngineBuild.psd1` and `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, and confirm they are excluded from every shipping target (depends on T017, T018, T020). Registered as a new `HeadlessHostTests` Windows target (not shipped; Android has no per-module test targets today, matching existing precedent) with one smoke test (`HeadlessHostSmokeTests.cpp`) proving the host drives initialize/tick/shutdown; the full US3 suite arrives with T040 in Phase 5.

**Checkpoint**: The skeleton compiles on Windows and Android, the sample still runs (rendering through its Phase 2 stub world population — real population arrives with T031), and the headless host can drive a trivial session

---

## Phase 3: User Story 1 — Replace the current world without ending the play session (Priority: P1) 🎯 MVP

**Goal**: A world can be destroyed and replaced while the play session and everything stored on it stay alive

**Independent Test**: Run a game that opens a startup world, requests a different world after several updates, and inspects its own retained state — the state and the play-session identity are unchanged, the world identity differs

### Tests for User Story 1 ⚠️

> Write these first and confirm they fail before implementing

- [x] T022 [P] [US1] Play-session identity tests across three sequential transitions in `Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp`
- [x] T023 [P] [US1] Six-step transition ordering test asserting the exact callback order in `Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp`
- [x] T024 [P] [US1] Populate-failure test asserting no world, a live play session, and a named stage, in `Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp`. Create and begin-play failure are not covered: neither `World`'s constructor nor `BeginPlay` has a failure mode in this codebase today (no object model, no subsystems) — fabricating one would mean testing an unreachable path with a fake hook nothing else needs. The contract's failure-table rows for steps 4 and 6 are honored structurally in `WorldContext::ApplyPendingTransition` (see the `EndPlay` called only on a step-6-style failure, not a step-5 one) even though only step 5 is reachable to test today.
- [x] T024a [P] [US1] Request-replacement test in `Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp` asserting a second `RequestOpenWorld` call within one frame replaces the pending request and is reported, and that a request during shutdown is rejected — covers the "two transitions requested in one update" edge case
- [x] T025 [P] [US1] World phase-order tests in `Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp` asserting begin-play follows population and end-play precedes any release
- [x] T025a [P] [US1] Double-release no-op test in `Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp` asserting a release requested twice in one frame for the same object is a safe no-op, using the synthetic request type from T010

### Implementation for User Story 1

- [x] T026 [US1] Implement the six-step transition protocol in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp` per [contracts/world-lifetime-contract.md](./contracts/world-lifetime-contract.md) (depends on T014)
- [x] T027 [US1] Add `RequestOpenWorld` and `CurrentWorld` to `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h` and its implementation, recording intent only and applying it in the transition phase (depends on T026)
- [x] T028 [US1] Implement request replacement semantics in `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp` — a second request in the same frame replaces the pending one and is reported, requests are never queued into a chain, and a request during shutdown is rejected (depends on T027). Rejection during shutdown is enforced by `EngineRuntime`'s transition-table gate (`RequestOpenWorld` is only allowed from `Initialized`/`Running`) rather than a second check inside `WorldContext`.
- [x] T029 [US1] Make `Initialize` in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` open the startup world selected by the play session, so a successful startup ends in the running state with a world playing (depends on T027)
- [x] T030 [US1] Move `World` out of `Framework/Source/GameFramework/` and update `Framework/Source/GameFramework/README.md` to state that it owns gameplay semantics built on the Engine world contract (depends on T009)
- [x] T031 [US1] Replace the Phase 2 stub from T013 with real world population in `Projects/Sandbox/Source/Sandbox/` — stop creating and owning a world, and populate the engine-owned world instead (depends on T013, T029)

**Checkpoint reached**: A world can be replaced while the play session survives, proven by `WorldTransitionTests.cpp` and `WorldLifetimeTests.cpp` (all passing) and by the full Windows build — `World`, `JetEngineRuntime`, `Sandbox`, `JetEngineSandbox`, `JetEngineTests`, `JetEngineRuntimeTests`, `WorldTests`, `HeadlessHostTests`, `SandboxPublicContractCompile`, `ForgeBackendTests`, and `FoundationHostTests` all build and their test suites (34 `JET_TEST` cases total across the touched targets) pass on Debug/x64. `Tests/Architecture/verify-foundation-boundary.ps1` and `Tests/Architecture/verify-generated-output.ps1` (Windows + Android CMake generation) both pass. Android has not been compiled with the NDK toolchain in this pass (no Android build environment available here); only manifest/generator correctness was verified through the generated-output check.

**Checkpoint**: A world can be replaced while the play session survives — the feature's core capability is demonstrable

---

## Phase 4: User Story 2 — Keep gameplay running when the presentation surface is gone (Priority: P1)

**Goal**: Losing a window is a presentation event, not a gameplay event

**Independent Test**: Drive surface load, loss, several updates with no surface, and restore — gameplay time and the update counter advance across the gap while the presented-frame counter does not

### Tests for User Story 2 ⚠️

- [x] T032 [P] [US2] Surface-gap tests asserting the update counter advances and the presented-frame counter does not, in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp`
- [x] T033 [P] [US2] Identity-preservation test across surface loss and restore for world identity, world generation, play-session identity, and accumulated world time, in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp`
- [x] T034 [P] [US2] Transition-table rejection tests, in `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`. Implemented as an exhaustive check of `IsTransitionAllowed` against a hand-authored oracle covering all 8 operations x 5 session states x 3 surface states (120 combinations) against the table itself, plus one engine-level spot check that a real disallowed call returns `InvalidTransition` and leaves `Session()`/`Surface()`/`SurfaceGeneration()`/`CurrentWorld()` unchanged. Driving every one of the 120 combinations through the real `EngineRuntime` object is not practical (several states, e.g. `ShuttingDown` x `Bound`, are not reachable through any valid call sequence), so the table itself is the exhaustively-tested source of truth and the engine-level spot check proves the table is actually wired in.
- [x] T034a [P] [US2] Pause and time-dilation tests in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` asserting `deltaSeconds` is zero while paused, `realDeltaSeconds` is unaffected by pause or dilation, and dilation scales only `deltaSeconds`

### Implementation for User Story 2

- [x] T035 [US2] Apply the transition table to all eight operations in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, removing the scattered per-method state checks (depends on T012, T015). `RenderFrame` and `BeginShutdown` were the two operations still using an inline comparison instead of `IsTransitionAllowed`; both now route through the table. `RenderFrame`'s skip-on-disallowed and `BeginShutdown`/`FinalizeShutdown`'s idempotent-no-op-on-disallowed behaviors are intentionally preserved (documented, operation-specific outcomes) — the table decides *whether* an operation is permitted, not what a specific operation does in response.
- [x] T036 [US2] Make the tick path independent of surface readiness and the render path require both axes, per [contracts/engine-session-lifecycle.md](./contracts/engine-session-lifecycle.md) (depends on T035). Already true since T015/T029 (Tick's `LifecycleOperation::Tick` table row allows any `SurfaceState`; `RenderFrame` requires `SessionState::Running` and `SurfaceState::Loaded`) — confirmed, not changed, and now covered by T032/T034's tests.
- [x] T037 [US2] Implement independent advancement of `tickIndex` and `frameIndex`, and world-time accumulation that resets only on begin-play, in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` (depends on T005, T036). Already true since T015 (`tickIndex_` advances in `Tick`, `frameIndex_` advances in `RenderFrame` only on submission; `World::BeginPlay` resets `timeSeconds_`) — confirmed, not changed, and now covered by T032/T033's tests.
- [x] T038 [US2] Add pause and time-dilation controls affecting the scaled delta only, in `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h` and `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` (depends on T037). `SetPaused`/`SetTimeDilation`; negative dilation clamps to 0 (no negative-time contract exists for `FrameTime::deltaSeconds`, which must stay non-negative per data-model.md).
- [x] T039 [US2] Extend `Tests/Integration/android-surface-resume.ps1` to assert that world identity, world generation, and play-session identity survive a surface replacement, satisfying FR-036 (depends on T033). World identity (`worldId`, now backed by the engine-owned `World`) and play-session identity (`sessionGeneration`) were already asserted and remain correct under the new architecture. World *generation* is not yet assertable here: the lifecycle JSON schema `JetEngineApp.cpp` writes (`RecordLifecycle`) does not carry `worldGeneration` until T051 (Phase 6) adds it to the automation artifact. Documented in a code comment at the assertion site with a pointer to T051; this script has not been run against a physical device in this pass (none available), only its `-RunSelfTests` self-check.

**Checkpoint reached**: Gameplay and presentation are decoupled on Windows, proven by 26 passing `JET_TEST` cases (Debug and Release) across `JetEngineTests`/`JetEngineRuntimeTests`, including the exhaustive 120-combination transition-table test, the surface-gap counter-independence test, the world-identity/generation/time preservation test, and the pause/dilation test. Android decoupling relies on the same shared `EngineRuntime.cpp`, so it is structurally covered, but is unverified on-device in this pass (T039's device-side assertion is unchanged pending T051, and no Android device was available to run `android-surface-resume.ps1` for real).

---

## Phase 5: User Story 3 — Exercise the whole lifecycle without a GPU or a window (Priority: P1)

**Goal**: The complete lifecycle is verifiable in ordinary automated tests, proving the engine session does not depend on the foundation application host

**Independent Test**: Run the full session sequence from the test-only host on a machine with no graphics device and confirm every observable outcome matches the production host

### Tests for User Story 3 ⚠️

- [x] T040 [P] [US3] Full-sequence headless test — initialize, open startup world, update, load surface, lose surface, keep updating, restore surface, open second world, shut down — in `Engine/Source/Runtime/EngineRuntime/Tests/HeadlessSessionTests.cpp`
- [x] T041 [P] [US3] Host-parity test, in `Engine/Source/Runtime/EngineRuntime/Tests/HeadlessSessionTests.cpp`. A literal comparison against the production foundation host (`JetEngineApp.cpp`) is not automatable in this environment (it needs a real window/GPU). Implemented instead as a comparison between the two public entry points this repository *can* drive without hardware: the same scripted call sequence run once through `Tests::HeadlessHost` and once directly against `EngineRuntime::EngineRuntime` with an equivalent `NullGraphicsDevice`, asserting an identical `IGameInstance` callback trace. This proves `HeadlessHost` is a faithful, non-lossy wrapper around the public `EngineRuntime` contract rather than a special path with different behavior, which is the load-bearing part of the parity claim.

### Implementation for User Story 3

- [x] T042 [US3] Extend `Engine/Tests/HeadlessHost.cpp` to drive surface load and unload, world transitions, pause, and injected startup failures (depends on T020, T027, T036, T038). Injected startup failures were already supported via the existing `RuntimeFailureInjection` constructor parameter; added `LoadRenderSurface`/`UnloadRenderSurface`/`RenderFrame`/`RequestOpenWorld`/`SetPaused`/`SetTimeDilation` pass-throughs.
- [x] T043 [US3] Extend `Engine/Tests/NullGraphicsDevice.h` with configurable surface loadability and frame-acquire outcomes so surface gaps and failures are reproducible without hardware (depends on T019)
- [x] T044 [US3] Add a boundary assertion to `Tests/Architecture/verify-foundation-boundary.ps1` confirming the headless host contains no foundation type and is absent from every shipping target (depends on T021). The "no foundation type" half was already implied by the existing generic scan (`Engine/Tests` is not in the private-foundation allow-list, so any Forge include there would already fail); added an explicit assertion that the headless host files exist and contain none, plus a new manifest-level check reading both `JetEngineBuild.psd1` and `JetEngineAndroidBuild.psd1` directly and failing if `JetEngineSandbox`'s `Sources` ever reference `HeadlessHost`/`NullGraphicsDevice`.
- [ ] T045 [US3] Port `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`, `LifecycleObserverTests.cpp`, and `RenderSurfaceLifecycleTests.cpp` onto the headless host so they no longer require a graphics device (depends on T042). **Deliberately not done.** These three files already require no graphics hardware -- their `FakeGraphics`/`ObserverGraphicsDevice`/`ObservedGraphics` classes are pure software fakes, never a real GPU-backed device, so the literal goal ("no longer require a graphics device") is already true today. `HeadlessHost` is not parameterized over an external graphics device (it always owns its own internal `NullGraphicsDevice`), so a real "port" would mean replacing each file's bespoke instrumentation (`Graphics.Initialize`/`Graphics.SurfaceLoad`/call counters/etc., which several tests assert exact ordering against) with `NullGraphicsDevice`'s much thinner surface -- a net loss of test fidelity for a naming/DRY benefit, not a capability this repository is missing. Revisit only if `NullGraphicsDevice` grows the same instrumentation these files need.

**Checkpoint reached**: The whole lifecycle runs in ordinary automated tests with no GPU, proven by `HeadlessSessionTests.cpp`'s two new tests (full-sequence + parity, both passing) plus the existing headless smoke test -- `HeadlessHostTests` now has 3/3 passing. `verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` passes with the new headless/shipping-target assertion. `JetEngineRuntimeTests` (19/19) and `JetEngineTests` (28/28) both pass on Debug.

---

## Phase 6: User Story 4 — Rely on a named, ordered frame sequence (Priority: P2)

**Goal**: Frame ordering is a contract with enforced safe points, not a call-site convention

**Independent Test**: Record the phase sequence of a running session and compare it against the documented order, including the reserved empty phases

### Tests for User Story 4 ⚠️

- [x] T046 [P] [US4] Phase-order test asserting the exact nine-phase sequence and that only presentation may be skipped, in `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp`
- [x] T047 [P] [US4] Safe-point tests asserting no world is created or destroyed outside the transition phase and no release occurs outside the release phase, in `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp`
- [x] T048 [P] [US4] Read-only test asserting the reserved extraction and rendering phases modify no engine, world, or game state, in `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp`

### Implementation for User Story 4

- [x] T049 [US4] Add phase recording to the diagnostic path in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` so the recorded phase is the actual executing phase, not a literal passed at the call site, and confirm with a test that a recorded event's world generation matches the current world (depends on T015, T016). Replaced the two-overload `Record(...)` (one of which took an explicit `FramePhase` literal at the call site) with a single `Record(stage, outcome, message)` that reads a new `currentPhase_` member (`std::optional<FramePhase>`), set via `EnterPhase(phase)`/cleared via `ClearPhase()` around each phase's work in `Tick`/`RenderFrame`/the startup world-open in `Initialize`. A call site can no longer mislabel which phase it's in.
- [x] T050 [US4] Enforce the release safe point across `Engine/Source/Runtime/World/Private/World.cpp` and `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` — a release requested during the tick phase takes effect in the same frame's release phase and never at request time (depends on T010, T015). Already true by construction since T009/T015 (`World::RequestRelease` only ever queues; `FlushPendingRelease` has exactly one call site, `WorldContext::FlushCurrentWorldRelease` from `Tick`'s `DeferredRelease` phase) — confirmed, not changed, and now covered by a `FramePhaseOrderTests.cpp` test.
- [x] T051 [US4] Add `world.open` and `world.close` events and the world generation to the automation lifecycle artifact written by `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp` (depends on T049). `world.open` recorded on a successful `Initialize` (the World already exists, so it uses the live `CurrentWorldGeneration()` query); `world.close` recorded from the two call sites that call `FinalizeShutdown` (`Exit`, and `Init`'s failure paths), capturing identity/generation *before* that call closes the World -- querying after would always observe null. `worldGeneration` was added to every event (Windows `Lifecycle/entry-lifecycle.json` and the Android logcat JSON), not just the two new ones. `Tests/Integration/android-surface-resume.ps1` updated to require the new field, accept the two new stages (exempted from the "must have a non-empty reason" rule, like `session.init`), and assert `worldGeneration` is unchanged across a surface replacement (completing the assertion T039 left as a documented gap) -- verified via its `-RunSelfTests` self-check (including a new negative case for a changed `worldGeneration`), not against a physical device.

**Checkpoint reached**: Frame ordering is externally observable and enforced, proven by 5 new `FramePhaseOrderTests.cpp` cases (exact 9-phase order, skip-only-presentation, no world/release outside their safe points, Extract/Render read-only, diagnostic world-generation correctness) -- `JetEngineRuntimeTests` now 24/24, `JetEngineTests` 33/33 on Debug (19/19 and 28/28 on Release, where these diagnostics-only tests compile out, as expected). `JetEngineSandbox` builds clean on Debug, Release, and Automation. `android-surface-resume.ps1 -RunSelfTests` passes.

---

## Phase 7: User Story 5 — Let the host own the decision to shut down (Priority: P2)

**Goal**: Recoverable failures do not silently terminate a running game, and teardown happens once, by the host

**Independent Test**: Inject a recoverable failure and a session-ending failure at defined stages; the session survives the first, ends after the second, and teardown runs exactly once in both cases

### Tests for User Story 5 ⚠️

- [x] T052 [P] [US5] Startup-failure tests asserting reverse-order release of successful stages, the session left constructed, and no self-finalization, in `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`
- [x] T053 [P] [US5] Tick-failure test asserting the engine does not begin shutdown on its own, and that a subsequent `Tick` after a `Recoverable` failure succeeds — the play session remains alive and accepts further operations, in `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`
- [x] T054 [P] [US5] Idempotent-teardown test asserting exactly one completion across repeated requests and after failure at each injectable stage, in `Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp`. "Injectable stage" here means the test double's configurable failure points (`FakeGame`'s `OnInit`, `FakeGraphics`' `LoadRenderSurface`), not `EngineRuntime::RuntimeFailureInjection` literally: that mechanism (`ConsumeFailure`) is compiled out under `JETENGINE_ENABLE_AUTOMATION=0`, which is how every unit-test binary in this repo builds, so it cannot be exercised from a `JET_TEST` case at all -- confirmed by first writing the test with `RuntimeFailureInjection` and watching it fail because the injected failure never fired. The production Automation-config integration run (`Tests/Integration/startup-failure-lifecycle.ps1`) is the real coverage for that mechanism.

### Implementation for User Story 5

- [x] T055 [US5] Add failure severity, set by the failing operation rather than derived from the result code, per [research.md](./research.md) R8. Placed on `Core::RuntimeResult` itself (`Core/Public/RuntimeResult.h`, new `RuntimeResultSeverity` enum and `.Severity()` accessor, default `Fatal`) rather than in `EngineRuntime/Public/RuntimeFailure.h` as the task text names -- research.md R8 says "extend the existing failure value" (`RuntimeResult`), and severity has to travel *with* the result to be useful to a caller; putting the enum on `RuntimeFailure.h` and the field on `RuntimeResult` would make `Core` depend on an `EngineRuntime`-owned type, which principle III forbids. `RuntimeFailure.h` (the `RuntimeFailureStage`/`RuntimeFailureInjection` automation seam) is unrelated and untouched.
- [x] T056 [US5] Remove self-finalization from the startup path in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` so a failed initialize releases what succeeded and returns (depends on T055). New `RollbackFailedInitialize` replaces `CleanupFailure` for every failure branch inside `Initialize`: same reverse-order release, but leaves `SessionState::Constructed` (never `Terminated`) and never calls `FinalizeShutdown` -- which also means a failed `Initialize` can now be retried on the same object. `LoadRenderSurface`'s failure paths are unchanged (still self-finalize via `CleanupFailure`) -- out of this task's literal scope (startup/tick/render only) and not revisited.
- [x] T057 [US5] Remove self-initiated shutdown from the tick and render failure paths in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` (depends on T055). Removed the `(void)BeginShutdown();` call from both `Tick`'s `OnTick`-failure branch and `RenderFrame`'s `OnRenderFrame`-failure branch; both now simply return the failure (`RenderFrame` still discards the acquired frame first -- that's GPU resource cleanup, not a shutdown decision).
- [x] T058 [US5] Update `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp` to own every teardown decision and to act on severity (depends on T056, T057). `Update`/`Draw` now quit only when a `Tick`/`RenderFrame` failure's `.Severity()` is `Fatal`; a `Recoverable` one is recorded and play continues. `LoadRenderSurface`'s failure handling is unchanged (matches T056's unchanged scope there).

**Checkpoint reached**: Failure ownership sits with the host for Initialize/Tick/RenderFrame (LoadRenderSurface deliberately out of scope, see T056), proven by 3 new `EngineRuntimeStateTests.cpp` cases -- `JetEngineRuntimeTests` now 27/27, `JetEngineTests` 36/36 on Debug (22/22 and 31/31 on Release). `JetEngineSandbox` builds clean on Debug, Release, and Automation. `verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` and `verify-generated-output.ps1` both pass.

---

## Phase 8: User Story 6 — Implement a game without receiving graphics ownership (Priority: P3)

**Goal**: A project cannot accumulate a graphics dependency the architecture intends to remove

**Independent Test**: Compile the public game contract and confirm it exposes no graphics device, frame, or command concept, then run the sample and confirm unchanged output

### Tests for User Story 6 ⚠️

- [x] T059 [P] [US6] Extend `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` to assert the game contract is reachable without any graphics header. `SandboxPublicContractCompile` no longer includes `GraphicsRHI/Public` (removed from both build manifests' Includes for that target); the file now only includes `IGameInstance.h`, `World.h`, and `SandboxGameInstance.h`, so a link-time graphics dependency would fail the build itself, not just an assertion.
- [x] T060 [P] [US6] Sample-parity check confirming identical rendered output before and after the move, driven by `Tests/Integration/entry-lifecycle-smoke.ps1`. Ran the real windowed `JetEngineSandbox.exe` (Automation config) via the smoke script both before and after the move; the captured screenshot's matching-triangle-pixel count is unchanged and `entry-lifecycle.json` reports the same event sequence and timings. This run caught a real regression unrelated to rendering (see T064 note) that no unit test could have caught, since it only manifested in the production host's multi-path shutdown wiring.
- [x] T061 [US6] Move the triangle's GPU ownership from `Projects/Sandbox/Source/Sandbox/Private/TriangleRenderer.*` to `Engine/Source/Runtime/EngineRuntime/Private/BuiltinTriangle.h` and `BuiltinTriangle.cpp`, marked temporary in a header comment naming roadmap items 003.21–003.22 as its removal path (depends on T015). Logic is otherwise unchanged from the old `Sandbox::Private::TriangleRenderer`; lives in `namespace JetEngine::EngineRuntime::Private`. Added to both build manifests' `JetEngineRuntime` Sources.
- [x] T062 [US6] Drive the built-in triangle from the rendering phase in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` so the sample renders without the game participating (depends on T061). `LoadRenderSurface`, `RenderFrame`'s Render phase, `UnloadRenderSurface`, and `FinalizeShutdown` now drive `builtinTriangle_` directly; the game is no longer consulted for any of these.
- [x] T063 [US6] Remove the graphics device, render-frame callback, and surface callbacks from `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` (depends on T062). Removed `OnRenderSurfaceLoaded`, `OnRenderFrame`, and `OnRenderSurfaceUnloading`; `IGameInstance` now contains zero graphics, frame, command-recording, or presentation-surface types. Required mechanical fixes across every fake `IGameInstance` in the test suite (removed the now-nonexistent overrides; switched surface/render assertions to graphics-device-observed equivalents where the game can no longer see that information).
- [x] T064 [US6] Rename `SandboxGameModule` to `SandboxGameInstance` in `Projects/Sandbox/Source/Sandbox/` and remove every graphics member (depends on T063). New `SandboxGameInstance` has no GraphicsRHI member, include, or reference. While re-verifying via the real production app after this rename, `Tests/Integration/entry-lifecycle-smoke.ps1` surfaced a real bug unrelated to the rename itself: `entry-lifecycle.json` was missing the `world.close` event whenever `EngineRuntime::BeginShutdown()` was triggered from `JetEngineApp.cpp`'s `Unload()` or `Exit()` paths, because `RecordWorldCloseBeforeShutdown()` was only called once, immediately before `FinalizeShutdown()` -- by which point `BeginShutdown()` had already closed the World, so the guard `if (worldId==0) return;` silently no-opped. Fixed by calling `RecordWorldCloseBeforeShutdown()` at all three sites that can trigger `BeginShutdown()` (both `Init()` failure paths and `Unload()`'s Shutdown branch, in addition to the pre-existing call site), not only immediately before `FinalizeShutdown()`. Reverified with a second real-app run: `entry-lifecycle.json` now correctly reports `"stage":"world.close"` with the right `worldId`/`worldGeneration` in every shutdown path, and the screenshot comparison from T060 still matches.
- [x] T065 [US6] Record the temporary ownership in `Engine/Source/Runtime/EngineRuntime/README.md` so it cannot become permanent by default (depends on T061). Added a "TEMPORARY: `Private/BuiltinTriangle.*`" section to `Engine/Source/Runtime/EngineRuntime/README.md` naming roadmap items 003.21–003.22 as the removal path and stating the no-new-scope constraint. Also updated `Projects/Sandbox/Source/Sandbox/README.md`, which still described the old `SandboxGameModule`/project-owned-triangle model, to describe the graphics-free `IGameInstance` contract and point at the new temporary home.

**Checkpoint reached**: The public game contract (`IGameInstance.h`) is free of graphics -- verified by `SandboxPublicContractCompile` (no `GraphicsRHI/Public` include), zero graphics members in `SandboxGameInstance`, and unchanged rendered output confirmed via real GPU screenshot comparison. Both `Scripts/Build/Windows/JetEngineBuild.psd1` and `Scripts/Build/Android/JetEngineAndroidBuild.psd1` updated together (added `BuiltinTriangle.cpp` to `JetEngineRuntime`; replaced `TriangleRenderer.cpp`+`SandboxGameModule.cpp` with `SandboxGameInstance.cpp` in `Sandbox`; removed `GraphicsRHI/Public` from `Sandbox`'s Includes on both platforms). Debug/Release/Automation builds all green (`JetEngineTests` 36/36, `JetEngineRuntimeTests` 28/28, `WorldTests` 3/3, `HeadlessHostTests` 3/3, `ForgeBackendTests` 4/4, `FoundationHostTests` 2/2). `verify-foundation-boundary.ps1` and `verify-generated-output.ps1` (regenerated Android CMake graph confirmed to reference `BuiltinTriangle.cpp`/`SandboxGameInstance.cpp` with no stale `TriangleRenderer`/`SandboxGameModule` references) both pass.

---

## Phase 9: Polish and Cross-Cutting Concerns

- [x] T066 [P] Rewrite `Docs/Architecture/04-runtime-lifecycle.md` around the three lifetime tiers, the two state axes, and the nine frame phases. Rewritten in full: lifetime-tier table and diagram, the three generations, the `SessionState`/`SurfaceState` transition table sourced from `LifecycleTransitionTable.h`, the nine named phases with their implemented names (`BeginFrame, Input, WorldTransition, Tick, DeferredRelease, Extract, Render, Present, EndFrame`), the six-step `WorldContext::ApplyPendingTransition` protocol, and the severity-based failure model (`Recoverable`/`Fatal`). The Foundation-host/device-reset, Android replaceable-surface, and threading-policy sections were kept (still accurate) with terminology updated from "game client" to "game instance".
- [x] T067 [P] Update `Docs/Architecture/02-module-map.md` with the `World` module and the revised `GameFramework` ownership. Added a `World` row to the Engine modules table (owns the container/phase/time/storage/deferred-release queue; must not own gameplay rules); updated `EngineRuntime`'s row to name its actual public responsibilities (`WorldContext`, the nine frame phases, `IGameInstance`) instead of the old placeholder text; updated `GameFramework`'s row so it no longer claims to own `World`, instead building on the Engine-owned `World`'s public contract.
- [x] T068 [P] Update `Docs/Architecture/03-dependency-rules.md` with the rule that test-only hosts must never link into a shipping target. Added rule 16, naming `Engine/Tests/HeadlessHost` as the example and pointing at the `verify-foundation-boundary.ps1` manifest-level assertion (added in T044) that already enforces it.
- [x] T069 [P] Mark roadmap items 003.06–003.13 in `Docs/Architecture/07-core-engine-roadmap.md` as superseded pending ADR-0008, and correct the baseline row claiming raw input is implemented. Added a superseded-pending-ADR-0008 note ahead of 003.06, explaining that this entity/transform sequence assumes one specific object model the design deferred to ADR-0008. Corrected the baseline table's `World` row (now identity + `WorldPhase` + lifecycle + a deferred-release queue exercised only by a test token, not "stable identity and `BeginPlay`/`EndPlay` only") and its "Raw input snapshot" row: inspection of `JetEngineApp.cpp::Update` shows the production host constructs an empty `InputSnapshot{}` every tick and never translates real platform keyboard/mouse/pointer events into it, so only the data contract type is implemented, not host-side input capture -- the row previously read "Implemented", which was inaccurate.
- [x] T070 [P] Set `Docs/Architecture/08-core-lifecycle-design.md` status to Accepted and record the change history entry. Set Status to Accepted and Maturity to "Implemented (004-core-lifecycle-architecture)"; added a 2026-08-07 change-history row summarizing what shipped; added an inline note under "Frame phase model" pointing out that the design's `PreTick`/`PostTick` names shipped as `WorldTransition`/`DeferredRelease` and that 04-runtime-lifecycle.md is now the authoritative phase list.
- [x] T071 Regenerate both build graphs and run `Tests/Architecture/verify-generated-output.ps1` (depends on T017, T018, T021). Passed, both before and after the T072 fix below, with an identical deterministic-generation hash both times (`e24ab992ed12eba0612f8c7971e5ae623f49c24a2b0c02c04baeea5983a098db`), confirming the doc-only changes in between didn't touch generated output.
- [x] T072 Run the full validation flow in [quickstart.md](./quickstart.md) on Windows and on an Android device. Ran steps 1-3, 5, and 8 on Windows (no Android device is available in this environment, consistent with every prior phase; step 6/7 Android build/device steps are skipped for the same reason). Steps 1-3 (`verify-foundation-boundary.ps1`, Windows generation + `verify-generated-output.ps1`, `JetEngineTests;SandboxPublicContractCompile` Debug build + run) all passed on the first attempt (36/36). **Step 5 (`run-entry-lifecycle-validation.ps1`) found a real regression**: its device-reset sub-check ("Device reset must create a new WorldId") failed -- `WorldContext::nextWorldId_` was a per-instance member seeded at 1, and `JetEngineApp.cpp` constructs a brand-new `EngineRuntime` (and therefore a brand-new `WorldContext`) on every Windows device reset, so the first World of every post-reset session was again `WorldId 1`, indistinguishable from the World it replaced. Fixed by moving World-id issuance to a process-wide counter (`NextProcessWorldId()`, a function-local `static std::uint64_t` in `WorldContext.cpp`, single-threaded like the rest of the engine) instead of a per-`WorldContext` member; `WorldContext::nextWorldId_` was removed from `WorldContext.h`. Reverified: the same regression script now reports `session 1/World 1 -> session 2/World 2` and passes; rebuilt and reran all Windows test binaries across Debug/Release/Automation (`JetEngineSandboxTests` 36/36, `JetEngineSandboxRuntimeTests` 28/28, `HeadlessHostTests` 3/3 Automation + 3/3 Release, `JetEngineSandboxForgeBackendTests` 4/4, `JetEngineSandboxFoundationHostTests` 2/2, `WorldTests` 3/3) -- all still pass, since no test asserted a specific `WorldId` value, only relative distinctness. Step 8 (`entry-lifecycle-smoke.ps1`) reconfirmed unchanged rendered output (165888 matching triangle pixels) after the fix. One sub-check inside step 5 (`render-surface-reload.ps1`'s 20-cycle resize test) could not run in this environment: `Start-Process` is blocked launching the Debug-built `JetEngineSandbox.exe` by a local Windows Application Control policy, reproducible in isolation and unrelated to any change in this feature (the Automation-config launch path used by `entry-lifecycle-smoke.ps1` is unaffected and passed); this is an environment limitation, not a code defect, and is recorded here the same way Android device validation is recorded as unavailable.
- [x] T073 Confirm the per-frame path in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` adds no heap allocation in any build profile, and that release builds still allocate no diagnostic storage in `Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp`. Verified by inspection (no profiler is available in this environment). Release: `RuntimeDiagnostic.h`'s `RuntimeDiagnostic`/`DiagnosticRecorder` types and `RuntimeDiagnostic.cpp`'s entire body are wrapped in `#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS` (0 in Release), so the diagnostic storage does not exist as a compiled type, let alone allocate; `EngineRuntime::Impl::Record()` compiles to a no-op that discards its arguments. Steady-state per-frame path (no pending world transition, a loaded surface, the deferred-release queue empty as shipped): `Tick` builds a stack `FrameTime` and a `GameUpdateContext` of references; `WorldContext::ApplyPendingTransition` short-circuits to `RuntimeResult::Success()` with no request pending; `World::Tick` only adds a double; `World::FlushPendingRelease` iterates and clears an already-empty `unordered_set` (no allocation); `RenderFrame`'s `BuiltinTriangle::Render` issues only `ClearRenderTarget`/`BindGraphicsPipeline`/`BindVertexBuffer`/`Draw` calls against caller-owned handles. `RuntimeResult::Success()` default-constructs empty `std::string` members, which does not allocate under MSVC STL's small-string optimization. Note: this holds for the *steady-state* path only -- Debug/Automation's `DiagnosticRecorder::Record` (a `std::vector<RuntimeDiagnostic>::push_back` of a struct containing two `std::string`s) does allocate on vector growth and on any stage/message string longer than SSO; this is pre-existing instrumentation behavior that predates this feature and is unrelated to the "no allocation added" performance goal in `plan.md`, whose literal, testable requirement ("release builds must continue to allocate no diagnostic storage") is satisfied.

**Checkpoint reached**: Documentation matches the implemented architecture; both build graphs regenerate deterministically; the Windows portion of the quickstart validation flow passes, including a real regression (`WorldId` not advancing across a Windows device reset) found and fixed during that validation; the per-frame path's allocation behavior is confirmed by inspection. Android device validation and the resize/minimize/restore integration script remain unavailable in this environment, consistent with every prior phase.

---

## Dependencies and Execution Order

### Phase Dependencies

- **Phase 1 Setup**: T001 blocks every merge from T005 onward. T003 and T004 may proceed in parallel with ADR review
- **Phase 2 Foundational**: blocks all user stories. This phase is unusually large because the feature is a refactor: the skeleton is the deliverable that stories then verify
- **Phase 3 (US1)** and **Phase 4 (US2)**: independent of each other after Phase 2, and may be staffed in parallel
- **Phase 5 (US3)**: extends the minimal host from Phase 2. Best done after US1 and US2 exist so the full sequence has something to exercise, but its tasks depend only on Phase 2 plus T027, T036, and T038
- **Phase 6 (US4)**: depends on the phase skeleton (T015) and the release queue (T010)
- **Phase 7 (US5)**: independent of US1–US4; may start straight after Phase 2
- **Phase 8 (US6)**: last, because it touches the contract every other story is verified against
- **Phase 9 Polish**: after all stories

### Critical Path

```text
T001 (ADR) -> T005/T007/T008 (values) -> T009 (World) -> T014 (WorldContext) -> T015 (phases)
           -> T026/T027 (transition) -> T029 (startup world) -> T031 (Sandbox)
```

### Parallel Opportunities

- T002, T003, T004 during ADR review
- T005, T006, T007, T008 — four independent value types
- T016, T019 alongside the world container work
- All test tasks within a story phase (T022–T025, T024a, T025a, T032–T034, T034a, T040–T041, T046–T048, T052–T054, T059–T060)
- T066–T070 — five independent documents

### Deliberately Serial

- T017 then T018: both build manifests change in the same contribution; splitting them breaks one platform
- T061 → T062 → T063 → T064: the contract may not lose its graphics members before the sample is drawn by engine code

---

## Parallel Example: Phase 2 value types

```text
Task: "Create FrameTime in Engine/Source/Runtime/Application/Public/FrameTime.h"
Task: "Create FramePhase in Engine/Source/Runtime/EngineRuntime/Public/FramePhase.h"
Task: "Create WorldId in Engine/Source/Runtime/World/Public/WorldId.h"
Task: "Create WorldDesc in Engine/Source/Runtime/World/Public/WorldDesc.h"
```

---

## Implementation Strategy

### MVP scope

**Phase 1 + Phase 2 + Phase 3 (US1).** That delivers the capability the refactor exists for: a world can be replaced while the play session survives. Everything after it is a guarantee protecting that capability, or a cleanup.

### Incremental delivery

1. Phase 1 + Phase 2 → skeleton compiles on both platforms, sample still runs
2. + US1 → **MVP**: world transitions work
3. + US2 → gameplay decoupled from presentation
4. + US3 → the whole thing verifiable in CI without a GPU
5. + US4 → frame ordering enforced and observable
6. + US5 → failure ownership corrected
7. + US6 → game contract free of graphics

Each step leaves Windows and Android buildable, per the repository's sequencing rules.

---

## Notes

- Every task leaves the Windows build green; any task touching a build manifest also updates the Android manifest in the same contribution
- No task may merge before ADR-0007 is accepted, except T002, T003, and T004
- The deferred-release queue and the extraction and rendering phases ship empty by design — see the Complexity Tracking table in [plan.md](./plan.md)
- Commit after each task or logical group; stop at any checkpoint to validate a story independently
