---

description: "Task list for feature 009 — Input Path"
---

# Tasks: Input Path

**Input**: Design documents from `/specs/009-input-path/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/input-contract.md), [quickstart.md](quickstart.md)

**Authority**: no ADR. [research R1](research.md#r1) closes spec FR-022 in the
negative with four pieces of evidence, and the Constitution Check in
[plan.md](plan.md#constitution-check) records the principle-by-principle result.
If any task below cannot be completed without widening a public contract or
opening a new foundation include boundary, **stop** and raise it — FR-022 makes
that an architecture change, not an implementation detail.

**Tests**: **Included and mandatory.** Spec FR-027 requires every behaviour except
the two device legs to be verifiable headless, SC-008 states it as a measurable
outcome, Constitution principle VI requires proportional verification, and
[quickstart.md](quickstart.md) names each test. This is not the optional case.

**No new build target.** This feature adds source files to targets that already
exist. A task that finds itself creating a target has drifted.

**Organization**: grouped by user story so each is independently implementable and
testable.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel — different files, no dependency on incomplete work
- **[Story]**: which user story the task serves (US1…US6)
- Every task names its exact file path

## Path Conventions

- Private host: `Engine/Source/Programs/Launcher/Private/FoundationHost/`
- Host tests: `Engine/Source/Programs/Launcher/Tests/`
- Engine session: `Engine/Source/Runtime/EngineRuntime/{Public,Private,Tests}/`
- Input contract: `Engine/Source/Runtime/Application/Public/`
- Game project: `Projects/Sandbox/Source/Sandbox/{Public,Private,Tests}/`
- Authored manifests: `Scripts/Build/{Windows,Android}/`
- Integration and architecture gates: `Tests/{Integration,Architecture}/`

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: get the three new test files into the build graph **before** any
behaviour exists, so every later task lands inside a target that already compiles
and runs. Plan step 1's precondition.

- [x] T001 Read `DECL_INPUTS` in `Engine/Foundation/TheForge/Common_3/OS/Input/InputCommon.h` and append an appendix table to `specs/009-input-path/research.md` recording the exact upstream name for each of the fourteen buttons `Engine/Source/Runtime/Application/Public/InputSnapshot.h` declares, plus the pointer position and the two wheel signals. Read every name; assume none — the arrow-key and modifier spellings are not guessable and an unresolvable name is silent outside a debug build ([R7](research.md#r7))
- [x] T002 [P] Create `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp` as a minimal file that compiles and registers zero cases, so the target links before it asserts anything
- [x] T003 [P] Create `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp` as the same kind of stub
- [x] T004 [P] Create `Projects/Sandbox/Source/Sandbox/Tests/SandboxInputSteeringTests.cpp` as the same kind of stub
- [x] T005 Add the three stubs to `Scripts/Build/Windows/JetEngineBuild.psd1`: `InputSampleAssemblerTests.cpp` to `FoundationHostTests`; `InputCommitTests.cpp` to **both** `JetEngineTests` and `JetEngineRuntimeTests`, which carry identical EngineRuntime test source lists and must stay identical; `SandboxInputSteeringTests.cpp` to `JetEngineTests`, which is where the existing Sandbox test sources live. Add **no** target, **no** include path, and **no** reference: `FoundationHostTests` already includes `Application/Public` and the private host directory
- [ ] T006 Add the same three sources to the same three targets in `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, using that manifest's semicolon-separated array style — **NOT APPLICABLE (verified 2026-08-22)**: `JetEngineAndroidBuild.psd1` declares no `FoundationHostTests`, `JetEngineTests`, or `JetEngineRuntimeTests` target. Its modules are `JetEngineCore`, `ObjectRuntime`, `ObjectRuntimeTests`, `World`, `JetEngineRuntime`, `RenderCore`, `Renderer`, `ForgeBackend`, `JetEngineCoreMathTests`, `JetEngineWorldTests`, `RenderCoreTests`, `RendererTests`, `Sandbox`, `JetEngineSandbox`. Creating the three targets would be adding a build target, which this task list forbids outright. No manifest edit made.
- [x] T007 Regenerate with `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, confirm **no new target** appears, and confirm Debug, Release, and Automation all build with the three stubs in place

**Checkpoint**: the build graph is ready and unchanged in shape. Every later task
edits a file that is already compiled.

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: the reading value and the assembler's retained state, which every
host-side story needs. Deliberately ahead of any foundation call, because this is
what makes stories 2, 3, and 4 testable with no device ([R8](research.md#r8)).

**⚠️ CRITICAL**: no user story work can begin until this phase is complete.

- [x] T008 Define `DeviceReading` — `held` bitmask, `pointerX`, `pointerY`, `hasPointer`, `wheelUp`, `wheelDown` — in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h`, documenting that it deliberately carries no foundation type so the assembler stays pure and testable (data-model §1)
- [x] T009 Add the pure `MakeHeldMask(const float* values, std::size_t count)` helper to `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h`, setting a bit for any **non-zero** value rather than for exactly 1.0 — the second half of the double-registration mitigation, and the half a test can reach ([R6](research.md#r6))
- [x] T010 Declare `InputSampleAssembler` in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h` with the retained state of data-model §2 — `previousHeld`, previous pointer position, `hasPreviousPointer`, `sequence`, `phase` — and document that it is owned by the long-lived host object, is not thread-safe, has no thread affinity of its own, and is driven from the frame thread (FR-007, contract [C11](contracts/input-contract.md), Constitution principle V)
- [x] T011 [P] Write the mask cases in `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: values of 0, 1, 2, 0.5, and −1 produce the expected held bits, with **2.0 still meaning held exactly once** — the case that fails if someone "tidies" the comparison back to `== 1.0f` ([R6](research.md#r6))
- [x] T012 Write the sequence cases in `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: the sequence starts at zero, advances by exactly one per assembled sample, advances for a zeroed sample, and advances for two identical consecutive readings (FR-006, [C4](contracts/input-contract.md))
- [x] T013 Implement `Assemble(const DeviceReading&)` in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h` returning a snapshot that carries `down` and `sampleSequence` only — no edges and no delta yet, each of which belongs to its own story
- [x] T014 Run `Binaries\Win64\Debug\FoundationHostTests.exe` and confirm the new cases pass alongside the two pre-existing lifecycle-policy cases

**Checkpoint**: the value and the state exist and are tested with no device. User
stories can begin.

---

## Phase 3: User Story 1 — What the player does reaches the game (Priority: P1) 🎯 MVP

**Goal**: hold a key, and the game sees it on the same frame, on either platform,
with no platform branch in game code.

**Independent Test**: launch the sample game, hold a movement key, and watch the
drawn scene change; then, with no device, feed a synthetic snapshot to a session
in a headless test and confirm the game observed exactly the supplied values.

**Why this is the MVP**: it needs no engine change at all. `GameUpdateContext`
already carries the snapshot to the game, so a real producer plus a real consumer
is a complete, demonstrable slice on its own. Everything after this hardens it.

### Tests for User Story 1 ⚠️

> Write these first and confirm they fail before implementing.

- [x] T015 [P] [US1] Write the pointer cases in `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: the delta equals the difference between consecutive positions; the **first** sample's delta is exactly zero; a sample whose reading has no pointer keeps the previous position and reports a zero delta (FR-005, [C6](contracts/input-contract.md))
- [x] T016 [P] [US1] Write the steering cases in `Projects/Sandbox/Source/Sandbox/Tests/SandboxInputSteeringTests.cpp`: a snapshot holding a movement button accumulates into the viewpoint and changes the viewpoint entity's local transform; a **zero** snapshot leaves the viewpoint entity's transform and its dirty state untouched, with no world write performed at all ([R11](research.md#r11))

### Implementation for User Story 1

- [x] T017 [US1] Implement pointer position carry-forward and delta derivation in `Assemble` in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h`, deriving the delta from consecutive positions rather than from any platform-supplied delta — the phone's raw delta is written to zero every frame and never set, so the derived form is the only one that works on both platforms, and it is the only one expressed in the surface pixels FR-018 fixes ([R4](research.md#r4))
- [x] T017a [US1] Add the scroll case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: a reading with the wheel-up flag set produces `scrollDelta` of `+1`, wheel-down produces `-1`, neither produces `0`, and both at once produce `0` — the mapping FR-016 requires and contract [C5](contracts/input-contract.md) fixes as a per-frame direction rather than a magnitude
- [x] T017b [US1] Implement the wheel-to-`scrollDelta` mapping in `Assemble` in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h`, so every field the public snapshot declares now has a producer — without this the scroll half of FR-016 ships unimplemented
- [x] T018 [US1] Create `Engine/Source/Programs/Launcher/Private/FoundationHost/ForgeInputSource.h` holding the authored binding table as a text literal, naming every input by the strings T001 recorded, and covering the fourteen buttons plus the pointer position and the two wheel signals ([R2](research.md#r2))
- [x] T019 [US1] Implement one-time registration in `ForgeInputSource.h`, guarded by state that survives a device-reset `Exit`→`Init` cycle, and record the number of resolved bindings through the host's existing diagnostic recorder so a zero is visible in the lifecycle report rather than only in a debugger ([R6](research.md#r6), [R7](research.md#r7))
- [x] T020 [US1] Implement the poll in `ForgeInputSource.h`: resolve each binding's identifier once, read the current values, build the held mask through `MakeHeldMask`, and fill the pointer position, `hasPointer`, and the two wheel flags into a `DeviceReading` (FR-001, FR-016)
- [x] T021 [US1] Wire it in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`: register the table at session init, own one `InputSampleAssembler` on the long-lived host object, and poll-and-assemble in `Update`, passing the assembled snapshot to `runtime_->Tick` in place of today's empty one (FR-001, [C1](contracts/input-contract.md))
- [x] T022 [US1] In `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`, suppress device polling and publish a zeroed sample while the automation **capture** option is enabled at runtime, still advancing the sequence, so a stray mouse movement cannot change a captured frame ([R10](research.md#r10)). Gate on the runtime option, not on the build configuration
- [x] T023 [US1] Add the steering state — accumulated yaw, pitch, and position, with pitch clamped so the viewpoint cannot invert — to `Projects/Sandbox/Source/Sandbox/Public/SandboxGameInstance.h`
- [x] T024 [US1] Implement the steering in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`: accumulate from the snapshot during `OnTick`, and call `SetLocalTransform` on the viewpoint entity **only** when the accumulated change for that frame is non-zero, so a frame with no input performs no world write at all (FR-024, FR-025 — the engine interprets none of this, FR-026, [R11](research.md#r11))
- [x] T024a [US1] Add the same-frame case to `Projects/Sandbox/Source/Sandbox/Tests/SandboxInputSteeringTests.cpp`: a tick carrying a movement input produces, in **that same frame's** extraction, a viewpoint world matrix that already reflects the movement — the measurable form of SC-007, which a visual check alone cannot establish
- [ ] T025 [US1] Run `Binaries\Win64\Debug\FoundationHostTests.exe` and `Binaries\Win64\Debug\JetEngineSandboxTests.exe`, then launch `Binaries\Win64\Debug\JetEngineSandbox.exe`, hold a movement key, and confirm the two drawn triangles shift as the viewpoint moves (quickstart step 7) — **PARTIALLY EXECUTED (2026-08-22)**. Automated legs **passed**: `JetEngineSandboxFoundationHostTests.exe` 17/17 and `JetEngineSandboxTests.exe` 65/65, in Debug, Release, and Automation. The binary is named `JetEngineSandboxFoundationHostTests.exe`, not `FoundationHostTests.exe` — a fourth Device Guard rename the quickstart path note does not list. `JetEngineSandbox.exe` was launched in Debug and ran and drew for six seconds without failure. The **interactive leg — holding a movement key and watching the two triangles shift — was NOT executed**: it needs a person at the keyboard watching the window. T024a is the mechanical substitute and does pass: through a real session, one tick carrying `W` leaves the viewpoint entity's world matrix already moved by the end of that same tick, which is SC-007's measurable form.

**Checkpoint**: US1 is complete and independently testable. The engine reacts to a
player for the first time. This is the MVP.

---

## Phase 4: User Story 2 — A press is seen exactly once (Priority: P1)

**Goal**: "pressed" and "held" are different questions, answered by the producer,
so no consumer ever retains last frame's state.

**Independent Test**: feed the assembler up, down, down, down, up, up and confirm
exactly one press edge, exactly one release edge, and held on the three samples in
between.

### Tests for User Story 2 ⚠️

- [x] T026 [P] [US2] Add the edge-sequence case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: up, down, down, down, up, up yields exactly one press, exactly one release, and held on the middle three (FR-003, [C3](contracts/input-contract.md))
- [x] T027 [US2] Add the collapsed-edge case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: a button whose reading goes down and up inside one interval reports **both** edges in that sample and does not report held (FR-004) — the case that fails if edges are derived from the foundation's own previous-value store instead of the assembler's ([R3](research.md#r3))
- [x] T028 [US2] Add the volume cases to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: **at least 100** press-and-release cycles with zero missing and zero duplicate edges, and a button held across **at least 100** consecutive samples reported held in every one (SC-001, SC-002) — a single cycle does not meet either threshold
- [x] T029 [US2] Add the consistency case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: across every sample produced by the cases above, no bit is ever in both `released` and `down` ([C3](contracts/input-contract.md))

### Implementation for User Story 2

- [x] T030 [US2] Implement edge derivation in `Assemble` in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h`: `pressed` is held-now-and-not-before, `released` is held-before-and-not-now, and `previousHeld` is updated **only** when a sample is published — the property that makes a skipped frame produce no backlog (FR-002, FR-015, [C2](contracts/input-contract.md))
- [x] T031 [US2] Document in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h` that the previous mask is the assembler's own and deliberately not the foundation's, with the reason, so a later reader does not "simplify" it into `inputGetLastValue` ([R3](research.md#r3))
- [x] T032 [US2] Run `Binaries\Win64\Debug\FoundationHostTests.exe` and confirm every edge case passes — **PASSED (2026-08-22)**: 23/23 in Debug, Release, and Automation. The binary is `JetEngineSandboxFoundationHostTests.exe` (the Device Guard rename already noted at T025).

**Checkpoint**: US1 and US2 both work. Edges are correct and cheap for every
consumer.

---

## Phase 5: User Story 3 — Input never changes underneath a frame (Priority: P1)

**Goal**: one sample per frame, committed by the session, identical for every
reader in that frame.

**Independent Test**: have a game read input during its update and again during
the viewpoint question, which runs in a different phase, and confirm the two reads
are identical in every field.

### Tests for User Story 3 ⚠️

- [x] T033 [P] [US3] Write the delivery case in `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp`: a game observes, during its update, exactly the values supplied to the tick
- [x] T034 [US3] Add the two-reader case to `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp`: a test game that records input during `OnTick` and again during `CurrentViewpoint()` observes identical values in every field, proving the commitment rather than the argument is what readers see (FR-009, SC-003, [C10](contracts/input-contract.md))
- [x] T035 [US3] Add the defined-before-first-tick case to `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp`: a session that has never ticked reports the default snapshot — nothing held, no edges, zero deltas, sequence zero — and never uninitialized values ([C12](contracts/input-contract.md))
- [x] T036 [US3] Add the no-World case to `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp`: input is delivered and readable during a frame in which no World is playing (FR-011)
- [x] T036a [US3] Add the repeated-sample case to `Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp`: ticking twice with the same snapshot value leaves every reader observing that value both times and never presents it as a newer sample than it is, which is the outcome FR-010 requires the contract to state (clause [C15](contracts/input-contract.md))
- [x] T037 [US3] Extend `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp` to assert that the commitment happens during `FramePhase::Input` and before the game update of the same frame (FR-008)

### Implementation for User Story 3

- [x] T038 [US3] Add the committed `Application::InputSnapshot` member to `EngineRuntime::Impl` in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, assign it **by value** during `FramePhase::Input`, and point `GameUpdateContext.input` at the member rather than at the caller's argument (FR-008, FR-009)
- [x] T039 [US3] Add `CurrentInput()` to `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h` returning a const reference to the committed sample, documenting the borrow terms in full: owned by the session, valid for the frame that committed it, never to be retained past it, frame thread only ([C11](contracts/input-contract.md))
- [x] T040 [US3] Add the free `SessionInput(EngineRuntime&)` to `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` beside `SessionObjects` and `SessionClasses`, with the same rationale those two carry: a game module cannot include `EngineRuntime.h` without acquiring a graphics include path the boundary scanner denies it ([R9](research.md#r9))
- [x] T041 [US3] Run `Binaries\Win64\Debug\JetEngineSandboxRuntimeTests.exe` and `Binaries\Win64\Debug\JetEngineSandboxTests.exe` and confirm the commitment cases pass and the pre-existing phase-order cases still do — **PASSED (2026-08-22)**: JetEngineSandboxRuntimeTests 51/51 and JetEngineSandboxTests 71/71 in Debug and Automation, 40/40 and 60/60 in Release (the difference is the diagnostics-gated cases, which are compiled out of Release). The whole solution builds clean in Debug.

**Checkpoint**: US1, US2, and US3 work. The documented immutability is now a
property of the code.

---

## Phase 6: User Story 4 — Nothing is ever stuck down (Priority: P2)

**Goal**: an interruption releases everything, and a resume never fabricates a
press.

**Independent Test**: commit a sample with buttons held, signal the interruption
the host signals for surface loss, and confirm the next sample reports nothing
held with a release edge for each — then confirm the sample after the resume
reports what is genuinely held with no press edge.

### Tests for User Story 4 ⚠️

- [x] T042 [P] [US4] Add the interruption case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: `Interrupt` with buttons held publishes nothing held, a release edge for every held button, and zero deltas (FR-012, [C7](contracts/input-contract.md))
- [x] T043 [US4] Add the resume case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: the first sample after an interruption, with a button still held, reports it held and emits **no** press edge, and the sample after that derives edges normally (FR-014, SC-004, [C8](contracts/input-contract.md))
- [x] T044 [US4] Add the no-backlog case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: a gap in which no sample is assembled, with the device changing during the gap, produces no accumulated edges when assembling resumes — the game receives current state, not a replay (FR-015, [C9](contracts/input-contract.md))
- [x] T045 [US4] Add the post-interruption delta case to `Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp`: the first sample after a resume reports a zero delta even when the pointer moved a long way during the interruption (FR-013)

### Implementation for User Story 4

- [x] T046 [US4] Implement `Interrupt()` and the `Baseline` phase in `Engine/Source/Programs/Launcher/Private/FoundationHost/InputSampleAssembler.h` exactly as the data-model's state transition table specifies ([R12](research.md#r12)), clearing `hasPreviousPointer` so the next delta has no comparable predecessor
- [x] T047 [US4] Call `Interrupt()` from the surface-unload and backgrounding paths in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`, at the same points the host already classifies a reload reason, so the release is emitted for every interruption the host already recognises (FR-012)
- [x] T048 [US4] Run `Binaries\Win64\Debug\FoundationHostTests.exe`, then `Tests/Integration/render-surface-reload.ps1`, and confirm the reload gate still passes with the interruption wired — **PASSED (2026-08-22)**. `JetEngineSandboxFoundationHostTests.exe` 30/30 in Debug, Release, and Automation. `render-surface-reload.ps1` (default Debug) reports all five `[PASS]` lines: 20 cycles on one session, marker entity unchanged across 640 samples spanning 21 surface generations, drawn scene likewise, one surface's resources live at a time, and the depth ordering intact. The lifecycle report shows the interruption really fired: 21 `Input.Interrupt` events (20 `Resize`, 1 `Shutdown`), all `Success`, and `Input.Bindings resolved=18;expected=18`. The extra tick each interruption publishes did **not** perturb the compared payloads — they are still one distinct value each, which is R11's no-write-on-zero-input rule holding.

**Checkpoint**: all four rule stories work. A player cannot be left holding
something they let go of.

---

## Phase 7: User Story 5 — The same controls work on a touch screen (Priority: P2)

**Goal**: one game path on both platforms, with the phone's primary touch driving
the pointer and the primary button.

**Independent Test**: drag a finger on the phone and confirm the view turns in the
same direction, by a comparable amount, as the same drag with a mouse on the
desktop — with no change to the game's source between them.

- [x] T049 [US5] Confirm in `Engine/Source/Programs/Launcher/Private/FoundationHost/ForgeInputSource.h` that the pointer and primary-button entries name the signals the Android platform layer feeds from touch, and record in `specs/009-input-path/research.md` that the derived delta — not any platform-supplied delta — is what makes the phone work (FR-017, [R4](research.md#r4))
- [x] T050 [US5] Cross-compile Debug and Release for arm64-v8a with `Scripts/Build/Android/BuildJetEngineAndroid.ps1` and record the result; this is required for completion (FR-019, SC-010) — **PASSED (2026-08-22)**. Both configurations built clean for `arm64-v8a` with the input path in place: Debug `BUILD SUCCESSFUL`, `JetEngineSandbox.apk` 9,804,953 bytes; Release `BUILD SUCCESSFUL`, 7,601,281 bytes. The five Android native test binaries (`ObjectRuntimeTests`, `JetEngineCoreMathTests`, `JetEngineWorldTests`, `RenderCoreTests`, `RendererTests`) relinked in both. The cross-compile is what proves the host's foundation input calls compile for the phone toolchain — `ForgeInputSource.h` and `InputSampleAssembler.h` are header-only and reach the Android build through the same `JetEngineSandbox` target.
- [ ] T051 [US5] With ARM64 hardware attached, run `Tests/Integration/android-surface-resume.ps1 -DeviceSerial <serial>` and record the result. **With no hardware, record it as deferred, never as passed** — **DEFERRED (2026-08-22): no ARM64 hardware attached.** `adb devices` reports an empty device list, so the script was not run. **Not passed, not attempted, no substitute claimed.** Reopen when a device is available; the Release APK T050 produced is the artifact to run.
- [ ] T052 [US5] With ARM64 hardware attached, run the staged Sandbox APK, drag a finger across the screen, and confirm the view turns as the desktop drag does with no source change between the two runs; confirm a lift produces a release edge and a new touch's first frame produces a zero delta. Record the outcome in `specs/009-input-path/closure.md`. **With no hardware, record it there as deferred, never as passed** — **DEFERRED (2026-08-22): no ARM64 hardware attached**, recorded as deferred in `closure.md`. Note additionally that T049 found this leg would **not** pass as written even with hardware: touch does not feed `MOUSE_1` upstream (research Appendix A.7), and the sample game gates pointer look behind `MouseLeft`, so a drag would move the pointer without turning the view. That is a recorded upstream gap, not a defect in this feature's path — the pointer position and the derived delta are both correct on the phone.

**Checkpoint**: the phone leg is either closed or honestly recorded as open.

---

## Phase 8: User Story 6 — Nothing that works today changes (Priority: P1)

**Goal**: prove the feature bought interactivity without a regression.

**Independent Test**: run every pre-existing suite and every existing integration
gate with no input supplied, and confirm each passes with no expectation changed.

- [x] T053 [US6] Run every pre-existing suite from `Binaries\Win64\<Configuration>\` in Debug, Release, and Automation — `ObjectRuntimeTests`, `WorldTests`, `RenderCoreTests`, `RendererTests`, `JetEngineSandboxRuntimeTests`, `HeadlessHostTests`, `JetEngineSandboxTests`, `JetEngineSandboxForgeBackendTests`, `FoundationHostTests`, `SandboxPublicContractCompile` — and confirm all pass with **zero** changes to their expectations (SC-006) — **PASSED (2026-08-22)**. All three configurations built clean first, then all ten suites ran in each. Every suite exited 0 with no expectation edited. Counts: `ObjectRuntimeTests` 38/38, `WorldTests` 39/39, `RenderCoreTests` 9/9, `RendererTests` 5/5, `JetEngineSandboxRuntimeTests` 51/51 Debug and Automation and 40/40 Release, `HeadlessHostTests` 5/5, `JetEngineSandboxTests` 71/71 Debug and Automation and 60/60 Release, `JetEngineSandboxForgeBackendTests` 9/9, `JetEngineSandboxFoundationHostTests` 30/30, `SandboxPublicContractCompile` exit 0 (a compile-time guard; it prints nothing and its assertions are the test). The Release shortfalls are the diagnostics-gated cases compiled out of Release, the same difference T041 recorded, not a regression. Two naming notes the task's list predates: the FoundationHost suite ships as `JetEngineSandboxFoundationHostTests.exe`, and `SandboxPublicContractCompile.exe` exists in all three configurations.
- [x] T054 [US6] Run `Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests` and confirm it passes, proving the foundation input calls are inside the allowlisted private host and nowhere else (FR-020, FR-023, [C13](contracts/input-contract.md), SC-011) — **PASSED (2026-08-22)**. All three fixture roots (`valid`, `valid-math-gateway`, `valid-object-runtime-edges`) passed, the fixture self-test passed, and the production scan over the repository passed. `ForgeInputSource.h`'s `Common_3/OS/Interfaces/IInput.h` include and its `inputAddCustomBindings` / `inputGetCustomBindingEnum` / `inputGetValue` calls sit inside the allowlisted private host directory and nowhere else; no foundation device enumerator appears in JetEngine source at all, which is contract C13 holding.
- [x] T054a [US6] Add a shape guard to `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp`: `static_assert` pinning `sizeof(Application::InputSnapshot)` and asserting the presence and type of each declared field, so widening the public snapshot becomes a deliberate, failing change rather than a silent one (FR-021) — the same guard 008 applied to `ClassInfo` — **DONE (2026-08-22)**. The guard pins `sizeof(InputSnapshot) == 56` and `alignof == 8`, asserts standard layout / trivially copyable / trivially destructible, pins the declared type of all nine fields, pins `InputButtonMask` as `std::uint64_t`, pins `InputButton::Count == 14`, pins the three readers' return types, and pins the default-constructed value contract C12 requires. **Falsified before it was trusted**: with the size written as 57 the target failed to compile with `error C2607: static assertion failed` at that line; restored to 56, all three configurations compile and the binary exits 0. Including `InputSnapshot.h` in this target is itself part of the guard — the target's include path carries no GraphicsRHI, so a graphics type leaking into the public input contract would stop it compiling.
- [x] T055 [US6] Run `Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests` and confirm both the production scan and the fixture self-test pass (FR-023) — **PASSED (2026-08-22)**. The fixture self-test passed over its three fixture sets, and the production scan passed over 4 module roots / 44 files.
- [x] T056 [US6] Run `Tests/Integration/run-entry-lifecycle-validation.ps1` and `Tests/Integration/render-surface-reload.ps1` and confirm `Status: Passed` from both, with the `Sandbox.MarkerEntity` and `Sandbox.SceneEntities` payloads identical to the pre-feature run **field for field**, and the visual reference comparison passing against the existing reference image (FR-026, SC-005) — **PASSED (2026-08-22)**. `run-entry-lifecycle-validation.ps1` reported `Complete entry/lifecycle validation matrix passed`, which includes the `--automation --capture-triangle` legs and the visual reference comparison against the existing reference image; the boundary fixtures and the generated-output determinism check passed inside it too. `render-surface-reload.ps1` reported all five `[PASS]` lines with 20 cycles on one session and 21 surface generations.

  The field-for-field payload comparison was made against a **real pre-feature run**, not against recollection: the merge base `cd56f03` was checked out into a separate worktree, built, and `render-surface-reload.ps1` run there. Both payloads are byte-identical between the two runs —

  - `Sandbox.MarkerEntity`: `worldId=1;entityWorld=1;entityIndex=0;entityGeneration=1;alive=1;tx=2.500000;ty=-3.250000;tz=4.750000;rx=0.000000;ry=0.000000;rz=0.186403;rw=0.982473;sx=2.000000;sy=3.000000;sz=0.500000;w30=2.500000;w31=-3.250000;w32=4.750000`
  - `Sandbox.SceneEntities`: `firstIndex=1;firstGeneration=1;firstDrawable=1;fx=-0.200000;fy=0.300000;fz=3.000000;secondIndex=2;secondGeneration=1;secondDrawable=1;sx=0.300000;sy=-0.400000;sz=6.000000`

  — one distinct value each on both sides, so the marker and the drawn scene are exactly what they were before the feature. This is R11's no-write-on-zero-input rule holding through a run that now also polls a device and publishes an interruption per resize.
- [x] T057 [US6] Run `Tests/Integration/render-surface-reload.ps1` once while deliberately moving the mouse over the window and confirm the captured frame is unchanged, proving the capture suppression works rather than the build machine merely being idle ([R10](research.md#r10)) — **PASSED, with the negative control recorded as inconclusive (2026-08-22)**.

  *The machine was demonstrably not idle.* A cursor driver ran alongside each measured run, calling `SetCursorPos` and a relative `mouse_event(MOUSEEVENTF_MOVE)` every 15 ms across the region the window occupies, and logging `GetCursorPos` readings as it went so the motion is evidenced rather than asserted. Logged move counts: 4,604 during the reload run and 4,678 during the capture run, with sampled positions confirming the cursor was genuinely travelling (`127,106` → `515,477` → `288,165` → …).

  *Result.* `render-surface-reload.ps1` reported all five `[PASS]` lines and both compared payloads were still one distinct value each, byte-identical to the T056 values. Because that script does not itself capture an image, the capture leg was run too — `entry-lifecycle-smoke.ps1`, which launches with `--automation --capture-triangle`: the capture PNG was **deleted before the run** so the file had to be regenerated, and it came back with SHA-256 `730313f390f86d8f09d91d1d5bc3bbcf4bafb46e7f63c16ccfce4e75ca5844ea` — byte-identical to the pre-run baseline — with `MatchingTrianglePixels 3540` against the reference image.

  *The negative control, reported because it did not work.* To turn "unchanged" into "unchanged **because** of the suppression", the `SampleDevice` early return was temporarily removed, Automation rebuilt, and the capture rerun — once under plain cursor motion and once under a genuine drag (left button held down for the whole run, 3,339 logged moves). **Both produced the identical hash.** So this control proves nothing either way: the synthetic pointer input is evidently not reaching the application under this harness, which launches the process without foregrounding its window, and the capture is taken within the first four ticks. The suppression is therefore **not** established by a differential measurement here. What does establish it is narrower and stated as such: the gate at `JetEngineApp.cpp:437` returns a zeroed `DeviceReading` whenever the runtime capture option is on, `InputSampleAssemblerTests` proves a zeroed reading publishes a snapshot with nothing held and zero deltas while still advancing the sequence, and `SandboxInputSteeringTests` proves a zero snapshot performs no world write at all. The source was restored and Automation rebuilt; `git status` is clean and the restored line was re-verified in place.
- [x] T058 [US6] Confirm `git status` shows **no file changed** under `Engine/Source/Runtime/World/`, `Engine/Source/Runtime/RenderCore/`, `Engine/Source/Runtime/Renderer/`, or `Engine/Source/Runtime/ObjectRuntime/` — the mechanical guard that this feature stayed in its lane — and confirm `Projects/Sandbox/Source/Sandbox/` contains no platform conditional around input, so one game source drives both platforms (SC-009, [C14](contracts/input-contract.md)) — **PASSED (2026-08-22)**. `git status` is clean, and `git diff --name-only 92b67db..HEAD` — the whole of feature 009, from the last 008 commit to the tip — lists **nothing** under `Engine/Source/Runtime/World/`, `RenderCore/`, `Renderer/`, or `ObjectRuntime/`. The 009 diff touches 23 files in total: the three private-host input files plus their test, five EngineRuntime files (two public headers, one private source, two tests), four Sandbox files, one build manifest entry, `.specify/feature.json`, and the spec artifacts. Nothing else.

  The Sandbox game source contains **no preprocessor conditional of any kind** — a grep for `#if`, `#ifdef`, `#ifndef`, `__ANDROID__`, `_WIN32`, `_WINDOWS`, and `ANDROID` across `Projects/Sandbox/Source/Sandbox/` returns nothing but `#pragma once`. One game source drives both platforms, which is contract C14 and SC-009 holding mechanically rather than by inspection.

**Checkpoint**: the feature is provably non-disruptive.

---

## Phase 9: Documentation and Closure

**Purpose**: Constitution principle VI requires documentation to change in the same
contribution as the behaviour it describes (FR-028).

- [x] T059 [P] Update the contract comments in `Engine/Source/Runtime/Application/Public/InputSnapshot.h`: who produces a sample and when, that edges are producer-derived, the pixel space and origin ([R5](research.md#r5)), that `scrollDelta` is a per-frame direction rather than a magnitude, the interruption and resume rules, and the frame-thread affinity
- [x] T060 [P] Update the `Input` phase row in `Docs/Architecture/04-runtime-lifecycle.md` so it states what commitment means now rather than only that input is immutable
- [x] T061 [P] Update the matching row and the host-to-engine sequence in `Docs/Architecture/08-core-lifecycle-design.md`
- [x] T062 [P] Update `Engine/Source/Runtime/Application/README.md` and `Engine/Source/Runtime/EngineRuntime/README.md` with the committed-sample ownership and lifetime, and `Engine/Source/Programs/Launcher/README.md` with the host's production role and the containment terms
- [x] T063 Write `specs/009-input-path/closure.md` recording what shipped, what was deferred, and any decision corrected during implementation, following the shape of `specs/008-object-runtime-core/closure.md` — including, explicitly, whether the two device legs were executed or deferred — **DONE (2026-08-22)**. [closure.md](closure.md) records what shipped module by module, the full verification record with counts, the two device legs **explicitly as deferred with the reason** (no ARM64 hardware attached; `adb devices` empty), the interactive desktop leg as partially deferred, T006 as not-applicable, the R6 correction that changed the implementation, the two findings recorded rather than papered over (the upstream touch-to-`MOUSE_1` gap, and the capture-suppression negative control that failed to discriminate), three deviations from the planning artifacts, five notes for the next reader, and the open items.
- [x] T064 Walk every step of [quickstart.md](quickstart.md) end to end and confirm each stated expectation holds — **PASSED, with three documentation defects found in the quickstart itself (2026-08-22)**.

  | Step | Result |
  |---|---|
  | 0 Prerequisites | Both reports pass; the foundation report includes `Foundation boundary and single entry: True` |
  | 1 Generate and build | `Generated JetEngine.sln and 21 projects`; the 009-only manifest diff adds **source entries only** — no target, no include path, no reference. Debug, Release and Automation all build with zero errors |
  | 2 The rules, no device | 30/30, and **every row of the step's table has a named case that passes**, including the 2.0-polled-value guard, the collapsed-edge case, the 100-cycle and 100-sample volume cases, and the zero-delta-after-resume case |
  | 3 Commitment | 51/51, including commitment during `Input` before the game update, two readers in two phases observing identical values, the never-ticked default snapshot, and delivery with no World playing |
  | 4 The consumer | 71/71, including `A movement button accumulates into the viewpoint and moves its transform` and `A zero snapshot performs no world write at all` |
  | 5 Nothing changed | All seven listed suites pass; both architecture scans pass, fixtures and production |
  | 6 Motionless-scene gates | Both pass; payloads field-for-field identical to the pre-feature run (T056) and unchanged under 4,604 verified cursor moves (T057) |
  | 7 See it move | **NOT EXECUTED** — needs a person at the keyboard watching the window. T024a is the mechanical substitute and passes |
  | 8 Android | Debug and Release both cross-compile and link for arm64-v8a. The two hardware legs are **deferred**, recorded as deferred in closure.md, never as passed |

  **Three defects in the quickstart's own text**, found by walking it and recorded in closure.md rather than silently worked around: (1) the path note lists three Device Guard renames but there is a fourth — the FoundationHost suite ships as `JetEngineSandboxFoundationHostTests.exe`, so step 2's `FoundationHostTests.exe` does not exist; (2) step 5 lists `SandboxPublicContractCompile.exe` among the suites, which is a compile-time guard that prints nothing — a reader expecting a pass line finds an empty output; (3) step 8 shows one invocation of `BuildJetEngineAndroid.ps1` and says to expect Debug **and** Release, but the script builds one configuration per invocation and defaults to Debug, so it takes two calls.

---

## Dependencies & Execution Order

### Phase dependencies

- **Phase 1 Setup**: no dependencies. Lands the three test files in the build graph
  before any behaviour exists. T005 and T006 both follow T002–T004 because a
  manifest may not name a file that does not exist.
- **Phase 2 Foundational**: depends on Phase 1. **Blocks every user story.**
- **Phase 3 (US1)**: depends on Phase 2. Needs no engine change — that is what
  makes it the MVP.
- **Phase 4 (US2)**: depends on Phase 2 for the state and on Phase 3 only for
  having somewhere to observe the result. The edge logic itself is independent.
- **Phase 5 (US3)**: depends on Phase 3, because it changes what the game reads.
  Independent of Phases 4 and 6.
- **Phase 6 (US4)**: depends on Phase 4 — interruption is defined in terms of the
  edges Phase 4 introduces, and both edit the same header.
- **Phase 7 (US5)**: depends on Phase 3 for the path being real. Its two device
  legs depend on hardware, not on tasks.
- **Phase 8 (US6)**: depends on every preceding phase — it is the verification
  sweep.
- **Phase 9**: depends on Phase 8.

### Where stories are genuinely independent

- **US3 and US4 can be built in parallel** once Phase 4 is done. US3 touches
  `EngineRuntime.cpp`, `EngineRuntime.h`, `IGameInstance.h`, and
  `InputCommitTests.cpp`; US4 touches `InputSampleAssembler.h`, `JetEngineApp.cpp`,
  and `InputSampleAssemblerTests.cpp`. The only overlap is `JetEngineApp.cpp`,
  which US3 does not edit.
- **US2 and US4 cannot.** Both implement the assembler, in the same header, and
  US4's rules are defined against US2's edges. They are sequential and are not
  marked parallel.

### Within each story

- Tests are written first and must fail before the implementation lands.
- The pure rules land before the foundation calls that feed them, which is what
  keeps every rule headless.
- The consumer lands last within its story, because it exercises the finished
  contract.

---

## Parallel Execution Examples

**Phase 1 — three independent stub files:**

```text
T002 host assembler test stub
T003 engine commitment test stub
T004 sandbox steering test stub
```

**Phase 2 — the two case groups share one test file, so they are sequential:**

```text
T011 mask cases      then  T012 sequence cases
```

Only T002-T004 in Phase 1 are genuinely parallel test work: three different files.

**Phase 4 — the four US2 test cases all append to one file and are therefore sequential, not parallel:**

```text
T026 edge sequence -> T027 collapsed press-and-release -> T028 volume -> T029 consistency
```

They are listed separately because each is an independently reviewable case, not because they can be written at the same time. `[P]` is reserved here for tasks in genuinely different files.

**After Phase 4 — two stories in parallel:**

```text
Developer A: T033–T041  (US3 — commitment, accessors, engine tests)
Developer B: T042–T048  (US4 — interruption, resume, host wiring)
```

**Phase 9 — four documentation groups, no shared content:**

```text
T059 InputSnapshot.h contract comments
T060 04-runtime-lifecycle.md
T061 08-core-lifecycle-design.md
T062 three module READMEs
```

---

## Implementation Strategy

### MVP scope

**Phases 1–3 (T001–T025).** That delivers a producer, a pure tested assembler, and
a game that moves when the player moves — the first time anything in this engine
reacts to a person. It is a genuine increment: US1 is complete and demonstrable
without a single engine-side change, because the delivery path already exists.

### Incremental delivery

1. Phases 1–2 → the rules exist and are tested with no device attached.
2. Phase 3 → **US1 works. MVP. Stop and validate** by running the sample game.
3. Phase 4 → US2 works; a press fires once.
4. Phase 5 → US3 works; the frame's input is committed and immutable.
5. Phase 6 → US4 works; nothing is ever stuck down.
6. Phase 7 → US5 closed on hardware, or honestly recorded as deferred.
7. Phases 8–9 → verified and documented.

Phases 1–3 are the smallest set that leaves the feature demonstrable. Stopping
before Phase 3 leaves a tested assembler nothing calls, which is the plumbing-
without-a-consumer outcome the spec's FR-024 exists to prevent.

---

## Notes

- **Out of scope, and no task may drift into it**: widening the public snapshot in
  any way — gamepad, multi-touch, text, key repeat, or a fifteenth button; an
  action or binding layer; input-driven lifecycle control such as quitting on
  Escape; input recording or playback; sampling off the frame thread; and any
  change to entity storage, the transform hierarchy, render extraction, the render
  boundary, the depth convention, or the object runtime. T058 is the mechanical
  guard for the last of these.
- `[P]` means different files with no dependency on incomplete work.
- Every task leaves Windows buildable, per `07-implementation-sequencing.md`.
- Commit after each task or logical group; stop at any checkpoint to validate.
- **T001 is easy to skip and is the one that makes the rest work.** A guessed
  device name resolves to nothing, asserts only in a debug build, and presents as
  "that key does nothing" on one platform. Read the names.
- **Requirement coverage was cross-checked after this list was written.** The scroll mapping (T017a, T017b), the snapshot shape guard (T054a), the repeated-sample rule (T036a), and the same-frame latency case (T024a) were added because `/speckit-analyze` found FR-016's scroll half, FR-021, FR-010, and SC-007 with no task behind them.
- **T057 is easy to fake.** Running the capture gate on an idle machine passes
  whether or not the suppression works. Move the mouse.
