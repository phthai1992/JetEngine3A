# Tasks: Forge Math Foundation

**Input**: Design documents from `/specs/003-forge-math-foundation/`

**Prerequisites**: `plan.md`, `spec.md`, `research.md`, `data-model.md`,
`contracts/`, and `quickstart.md`

**Tests**: The specification requires architecture, public-contract, Windows,
and Android validation. Test/fixture tasks are placed before the implementation
they constrain whenever practical.

**Organization**: Tasks are grouped by user story. The stories are deliberately
sequential because the accepted governance exception must precede the gateway,
and the gateway must precede cross-platform behavior validation.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel after its declared prerequisites are complete.
- **[Story]**: Maps the task to a user story from `spec.md`.
- Every task names the authored file or validation path it changes or executes.

## Phase 1: Setup and Baseline

**Purpose**: Confirm the pinned foundation and capture a clean pre-change
validation baseline.

- [X] T001 Verify commit `7443530ef7e888771f307de74b7872becfd64450` in `Engine/Foundation/TheForge`, `Scripts/Build/Windows/JetEngineBuild.psd1`, and `Scripts/Build/Android/JetEngineAndroidBuild.psd1`; stop if any value differs
- [X] T002 [P] Run the existing boundary baseline with `Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` and record any pre-existing failure before edits
- [X] T003 [P] Run the existing generated-output baseline with `Tests/Architecture/verify-generated-output.ps1` and record any pre-existing failure before edits

---

## Phase 2: Foundational Governance Guard

**Purpose**: Confirm the repository is still in the state assumed by the plan.

**CRITICAL**: Production gateway or build-manifest changes must not begin while
Constitution 2.0.0 remains authoritative.

- [X] T004 Confirm `.specify/memory/constitution.md` is version `2.0.0` and `Docs/Architecture/Decisions/README.md` has no accepted ADR-0006; reconcile unexpected governance state before User Story 1

**Checkpoint**: The starting governance state and ADR sequence are known.

---

## Phase 3: User Story 1 - Approve a Controlled Forge Math Boundary (Priority: P1) MVP

**Goal**: Authorize one exact Core math gateway while preserving all non-math
Forge containment rules.

**Independent Test**: Run
`Tests/Architecture/verify-forge-math-governance.ps1` and
`Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests`.
The first must verify recorded owner approval and cross-document consistency;
the second must reject direct math, raw/non-allowlisted consumer, graphics, host,
platform, and Android-native leakage.

### Tests and fixtures for User Story 1

- [X] T005 [P] [US1] Add the virtual exact-gateway positive fixture with all eight supported aliases in `Tests/Architecture/fixtures/foundation-boundary/valid-math-gateway/Engine/Source/Runtime/Core/Public/Math.h` (FR-019, SC-004)
- [X] T006 [P] [US1] Add a direct `Common_3/Utilities/Math/MathTypes.h` violation outside the gateway in `Tests/Architecture/fixtures/foundation-boundary/invalid-direct-math-include/Engine/Source/Runtime/Application/Public/DirectMathLeak.h` (FR-008, SC-004)
- [X] T007 [P] [US1] Add a public consumer that includes `Math.h` but exposes a raw or non-allowlisted upstream spelling in `Tests/Architecture/fixtures/foundation-boundary/invalid-raw-math-consumer/Framework/Public/RawMathLeak.h` (FR-009, FR-019, SC-004)

### Governance implementation for User Story 1

- [X] T008 [US1] Use `Docs/Architecture/Templates/adr-template.md` to draft ADR-0006 as `Proposed` with motivation, affected owners, dependency direction/lifetime, considered alternatives, consequences, exact gateway/header/eight aliases, convention profile, verification, revision compatibility, and migration/removal strategy in `Docs/Architecture/Decisions/0006-public-forge-math-gateway.md` (FR-001, FR-002, SC-001)
- [X] T009 [US1] After T008, prepare the complete proposed Constitution 3.0.0 diff in `.specify/memory/constitution.md`, amending Principle II, Principle III, review gate 2, Sync Impact Report, version, and Last Amended date and stating the motivation, affected principles, compatibility impact, migration plan, and required authoritative-architecture updates; keep this unapproved diff non-authoritative and unmergeable until T010 (FR-003, SC-001)
- [X] T010 [US1] After T009, present the actual proposed `.specify/memory/constitution.md` diff and `Docs/Architecture/Decisions/0006-public-forge-math-gateway.md` to every affected module or product-area owner, record approvers/date and governance-gate evidence in both changes, then change ADR-0006 from `Proposed` to `Accepted` and make the approved Constitution 3.0.0 amendment authoritative (FR-002, FR-003, SC-001)
- [X] T011 [P] [US1] Add ADR-0006 lineage metadata without rewriting the accepted decision body in `Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md` (FR-002)
- [X] T012 [P] [US1] Add ADR-0006 lineage metadata without changing host/lifecycle ownership in `Docs/Architecture/Decisions/0004-use-foundation-application-host.md` (FR-002)
- [X] T013 [P] [US1] Add ADR-0006 lineage metadata without changing Android host ownership in `Docs/Architecture/Decisions/0005-foundation-android-host.md` (FR-002)
- [X] T014 [US1] Add ADR-0006 status and partial-supersession links to `Docs/Architecture/Decisions/README.md` (FR-002, SC-001)
- [X] T015 [P] [US1] Document the Core-owned math exception and continuing non-math containment in `Docs/Architecture/01-architecture-overview.md` (FR-004, SC-001)
- [X] T016 [P] [US1] Add the Core-to-pinned-math dependency and keep graphics/host adapters private in `Docs/Architecture/02-module-map.md` (FR-004, FR-010, SC-001)
- [X] T017 [P] [US1] Define the exact gateway include rule, alias-only consumer rule, and forbidden surfaces in `Docs/Architecture/03-dependency-rules.md` (FR-004, FR-008, FR-009, SC-001)
- [X] T018 [P] [US1] Document Core ownership and the exact public math exception in `Engine/Source/Runtime/Core/README.md` (FR-004, FR-010)
- [X] T019 [P] [US1] Document the pinned math capability and upstream-update revalidation obligation in `Engine/Foundation/README.md` (FR-001, FR-004)
- [X] T020 [P] [US1] Document that Framework consumes only the Core gateway and never Forge headers directly in `Framework/README.md` (FR-004, FR-008)
- [X] T021 [P] [US1] Add the public-math dependency rule to the runtime module index in `Engine/Source/Runtime/README.md` (FR-004)
- [X] T022 [P] [US1] Mark Sequence 1 governance decisions and exact scope in `Docs/Architecture/07-core-engine-roadmap.md` (FR-004, SC-001)
- [X] T023 [P] [US1] Document the new repository-level positive and negative boundary fixtures in `Tests/README.md` (FR-004, FR-019)
- [X] T024 [US1] Expand include detection and canonical exact-file allowances for `TheForge`, every `Common_3/**` include, and bare `MathTypes.h` in `Tests/Architecture/verify-foundation-boundary.ps1` (FR-008, FR-019, SC-004)
- [X] T025 [US1] Extend fixture orchestration, exact eight-alias checks, and raw/non-allowlisted public-consumer rejection in `Tests/Architecture/verify-foundation-boundary.ps1` using the fixtures from T005-T007 (FR-009, FR-019, SC-004)
- [X] T026 [US1] Implement and run `Tests/Architecture/verify-forge-math-governance.ps1` to audit recorded owner approval; the constitution amendment's motivation, affected principles, compatibility impact, migration plan, required authoritative-architecture updates, Sync Impact Report, version, and Last Amended date; ADR-0006 plus lineage-only, semantically preserved ADR-0002, ADR-0004, and ADR-0005; and `Docs/Architecture/Decisions/README.md`, `Docs/Architecture/01-architecture-overview.md`, `Docs/Architecture/02-module-map.md`, `Docs/Architecture/03-dependency-rules.md`, `Docs/Architecture/07-core-engine-roadmap.md`, `Engine/Foundation/README.md`, `Engine/Source/Runtime/Core/README.md`, `Engine/Source/Runtime/README.md`, `Framework/README.md`, and `Tests/README.md` for the same gateway/header/allowlist/prohibitions; also run `Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` before proceeding (FR-002, FR-003, SC-001, SC-004)

**Checkpoint**: ADR-0006 records affected-owner approval and is accepted,
Constitution 3.0.0 is authoritative, the governance audit confirms all affected
architecture sources agree, and the automated boundary policy passes. Only now
may gateway implementation begin.

---

## Phase 4: User Story 2 - Use Existing Forge Math Without Duplicate Types (Priority: P2)

**Goal**: Provide one header-only Core gateway whose eight JetEngine names are
type-identical aliases of the pinned foundation types on both build paths.

**Independent Test**: Compile every alias and its corresponding inline
foundation operation through the JetEngine header in Windows
`SandboxPublicContractCompile` and Android `JetEngineCoreMathTests`. Neither
target may link or initialize FoundationRenderer, FoundationOS, ForgeBackend,
the application host, or a game project.

### Tests for User Story 2

- [X] T027 [P] [US2] Add compile-time identity checks, explicit initialization, inline-operation smoke coverage for all eight aliases, and a named compile-proven identity/TRS/tolerant-comparison quickstart consumer in `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp` (FR-006, FR-007, FR-011, FR-021, SC-002, SC-005, SC-007)
- [X] T028 [P] [US2] Add failing generated-graph expectations for the math include capability, Windows contract sources, Android `JetEngineCoreMathTests` containing both `Engine/Tests/TestMain.cpp` and `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp`, stable ignored test output, and APK exclusion in `Tests/Architecture/verify-generated-output.ps1` (FR-012, FR-022, SC-002, SC-008)

### Gateway and build implementation for User Story 2

- [X] T029 [US2] Create `JetEngine::Math` aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform` over the pinned global types in `Engine/Source/Runtime/Core/Public/Math.h` (FR-005, FR-006, FR-007)
- [X] T030 [P] [US2] Add one foundation math include-root capability and attach `MathPublicContractCompile.cpp` only to the required Core/test/public-contract consumers in `Scripts/Build/Windows/JetEngineBuild.psd1` (FR-010, FR-011, FR-012)
- [X] T031 [P] [US2] Teach `Scripts/Build/Windows/GenerateJetEngineSolution.ps1` to resolve the authored math include capability only for marked projects without changing generated `.vcxproj` files manually (FR-012, FR-022)
- [X] T032 [P] [US2] Add the authored math include-root capability, `JetEngineCoreMathTests` native executable metadata using `Engine/Tests/TestMain.cpp` plus `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp`, and stable binary path in `Scripts/Build/Android/JetEngineAndroidBuild.psd1` (FR-010, FR-011, FR-012)
- [X] T033 [P] [US2] Generate `JetEngineCoreMathTests` as a Core-only native executable excluded from `ForgeGame` and APK lifecycle in `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` (FR-011, FR-012, FR-022)
- [X] T034 [US2] Build and copy `JetEngineCoreMathTests` to its manifest-defined ignored configuration path in `Scripts/Build/Android/BuildJetEngineAndroid.ps1` (FR-012, FR-022)
- [X] T035 [US2] Validate the real gateway and reject all direct consumers with `Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` (FR-005, FR-008, FR-009, FR-019)
- [X] T036 [US2] Generate `Build/Windows/JetEngine.sln`, build `JetEngineTests` and `SandboxPublicContractCompile` in Debug, Release, and Automation, and run `Binaries/Win64/Debug/JetEngineSandboxTests.exe` (FR-011, FR-012, SC-002, SC-005)
- [X] T037 [US2] Generate/build Android Debug and Release through `Scripts/Build/Android/BuildJetEngineAndroid.ps1` and confirm `Binaries/Android/arm64-v8a/Debug/JetEngineCoreMathTests` plus `Binaries/Android/arm64-v8a/Release/JetEngineCoreMathTests` are outside both APKs (FR-011, FR-012, SC-002)
- [X] T038 [P] [US2] Add concise include, alias, explicit-initialization, unsupported-surface, and pinned-revision guidance to `Engine/Source/Runtime/Core/README.md` (FR-016, FR-021, SC-007)
- [X] T039 [US2] Run `Tests/Architecture/verify-generated-output.ps1` and confirm only authored manifests/generators, never `Build/`, `Binaries/`, or `Intermediate/`, define the public math dependency (FR-022, SC-008)

**Checkpoint**: The eight aliases compile and interoperate on Windows and
Android without duplicate storage, conversion, graphics, host, or project
dependencies.

---

## Phase 5: User Story 3 - Consistent Math Behavior on Windows and Android (Priority: P3)

**Goal**: Prove one documented convention profile on Windows/SSE and
Android/NEON with deterministic bounded cases.

**Independent Test**: Run the shared convention tests on Windows and through
`Tests/Integration/android-core-math.ps1` on an API-31-or-newer ARM64 device.
Identity, translation, quaternion rotation, TRS, inverse, and parent-child cases
must pass with per-scalar absolute epsilon `1e-5f`.

### Tests for User Story 3

- [X] T040 [P] [US3] Register six bounded `JET_TEST` convention cases that compare both platform modes against one shared expected-scalar table, explicitly initialize every value, and signal failure through the existing test framework in `Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp`; inspect it together with `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp` and require zero exact `sizeof`, `alignof`, packing, or compact-SIMD-layout assertions (FR-013, FR-014, FR-015, FR-016, FR-017, SC-003)
- [X] T041 [P] [US3] Add an ADB runner with required `-DeviceSerial` and `-Configuration` parameters that validates device API/ABI, pushes the test binary and `libc++_shared.so`, applies `chmod 755`, executes with `LD_LIBRARY_PATH` set to the unique `/data/local/tmp` directory, captures named results/exit code, and cleans the directory in a success-or-failure path in `Tests/Integration/android-core-math.ps1` (FR-012, FR-015, SC-003)
- [X] T042 [P] [US3] Add generated-output assertions for the shared convention source, Android executable linkage, NEON definition, stable test binary, and APK exclusion in `Tests/Architecture/verify-generated-output.ps1` (FR-012, FR-014, FR-022)

### Cross-platform implementation for User Story 3

- [X] T043 [P] [US3] Add `ForgeMathConventionTests.cpp` to the existing Windows `JetEngineTests` project in `Scripts/Build/Windows/JetEngineBuild.psd1` (FR-012, FR-014)
- [X] T044 [P] [US3] Add `ForgeMathConventionTests.cpp` to the Android `JetEngineCoreMathTests` source list in `Scripts/Build/Android/JetEngineAndroidBuild.psd1` (FR-012, FR-014)
- [X] T045 [US3] Generate/build Debug, Release, and Automation Windows tests and run the Debug executable from `Binaries/Win64/Debug/JetEngineSandboxTests.exe` (FR-014, FR-015, SC-003)
- [X] T046 [US3] Build Android Debug and Release convention binaries through `Scripts/Build/Android/BuildJetEngineAndroid.ps1` and verify NEON-targeted outputs with `Tests/Architecture/verify-generated-output.ps1` (FR-012, FR-014, SC-003)
- [ ] T047 [US3] Select one authorized serial from `adb devices`, assign it to `$deviceSerial`, then run `Tests/Integration/android-core-math.ps1 -Configuration Debug -DeviceSerial $deviceSerial` on an API-31-or-newer ARM64 device and require all six named cases plus exit code zero (FR-014, FR-015, SC-003)
- [ ] T048 [P] [US3] Document radians, column vectors, `T * R * S`, `parentWorld * childLocal`, epsilon `1e-5f`, explicit initialization, scalar-field persistence, and the absence of any stable `sizeof`, alignment, packing, or compact-SIMD-layout guarantee in `Engine/Source/Runtime/Core/README.md` (FR-013, FR-015, FR-016, FR-017, FR-018, FR-021)
- [ ] T049 [P] [US3] Document repository-level Windows and Android math test commands, expected named cases, and failure interpretation in `Tests/README.md` (FR-014, FR-021)
- [ ] T050 [P] [US3] Document Android math-test prerequisites, stable binary, ADB execution, and cleanup behavior in `Docs/Build/Android.md` (FR-012, FR-021)
- [ ] T051 [P] [US3] Reconcile every command in `specs/003-forge-math-foundation/quickstart.md`, separating Android package-only and authorized-device modes, and add the compile-proven identity/TRS/tolerant-comparison snippet from T027 with exact generate/build/run commands plus a timer start/stop definition (FR-021, SC-007)

**Checkpoint**: The shared convention suite passes on both optimized platform
implementations and the initialization/layout/persistence caveats are explicit.

---

## Phase 6: Polish and Cross-Cutting Regression

**Purpose**: Prove the new exception did not weaken existing lifecycle,
graphics-boundary, package, or generated-output guarantees.

- [ ] T052 [P] Run the Android-prerequisite-isolated complete Windows matrix with `Tests/Integration/windows-without-android-prerequisites.ps1 -TimeoutSeconds 180` and resolve every Debug, Release, Automation, C++, lifecycle, architecture, or generated-output regression (FR-020, SC-006)
- [ ] T053 [P] Run Android prerequisite fixture self-tests with `Tests/Integration/android-prerequisite-validation.ps1` and resolve every regression (FR-020, SC-006)
- [ ] T054 [P] Run package-validator fixture self-tests with `Tests/Integration/android-package-validation.ps1 -RunSelfTests` and resolve every regression (FR-020, SC-006)
- [ ] T055 Run real Android package-only validation through `Tests/Integration/run-android-sandbox-validation.ps1 -Mode PackageOnly` after T053-T054 and resolve every architecture/build/package regression (FR-020, SC-006)
- [ ] T056 Select one authorized serial from `adb devices`, assign it to `$deviceSerial`, then run `Tests/Integration/run-android-sandbox-validation.ps1 -Mode Device -DeviceSerial $deviceSerial -LaunchVisualResult Prompt -ResumeVisualResult Prompt` after T055 and require all launch/surface-resume observations to pass while confirming math testing did not enter production lifecycle (FR-020)
- [ ] T057 Re-run `Tests/Architecture/verify-forge-math-governance.ps1` after T038 and T048-T051 and resolve every final cross-document contradiction (FR-004, SC-001)
- [ ] T058 Start a timer when opening the consumer section in `specs/003-forge-math-foundation/quickstart.md`, stop when its named `Forge Math Quickstart Consumer` reports success, require elapsed time under five minutes, then correct and rerun the guide if it fails (FR-021, SC-007)
- [ ] T059 Run `Tests/Architecture/verify-generated-output.ps1`, then inspect `git status --short` to confirm `Build/`, `Binaries/`, and `Intermediate/` contain no authored feature files after every validation/documentation task (FR-022, SC-008)

---

## Dependencies and Execution Order

### Phase dependencies

- **Phase 1 (Setup)**: Starts immediately; T002 and T003 may run in parallel.
- **Phase 2 (Governance guard)**: Depends on T001 and blocks all feature edits if the assumed state differs.
- **User Story 1**: Depends on Phase 2. T008 drafts the proposed ADR, T009 drafts the actual non-authoritative constitution amendment, and T010 approves both documents and makes them authoritative before T011-T026 or any User Story 2 production change.
- **User Story 2**: Depends on the full User Story 1 checkpoint. T027-T028 must finish with the expected failing evidence before T029-T034 begin; T029 then precedes both platform wiring chains, and each manifest precedes its generator/build task.
- **User Story 3**: Depends on the full User Story 2 checkpoint. T040-T042 are tests first; T043-T044 wire the shared source into platform graphs before execution.
- **Phase 6 (Polish)**: Depends on all three user-story checkpoints.

### User story dependency graph

```text
Setup -> Governance Guard -> US1 (authorized boundary)
                              -> US2 (public alias gateway)
                                  -> US3 (cross-platform behavior)
                                      -> Full regression
```

### Detailed task dependencies

- T005-T007 can run together; T024 depends on them and T010.
- T009 depends on proposed ADR task T008; approval/activation T010 depends on both proposed documents. T011-T013 depend on T010 and can run together; T014 depends on T010 and their lineage result.
- T015-T023 depend on T010 and can run in parallel because they edit different files.
- T025 depends on T005-T007 and T024; T026 depends on T008-T025.
- T027-T028 run together after T026 and must first record the expected failure caused by the absent gateway/build graph; T029 depends on both tests-first tasks.
- T030 depends on T027 and T029, then T031 depends on T030; T032 depends on T027 and T029, then T033-T034 follow T032 in order. The two platform chains may run in parallel after T029.
- T035 depends on T029; T036 depends on T030-T031; T037 depends on T032-T034; T039 depends on both platform chains.
- T040-T042 can run together after T039; T043 and T044 can then run in parallel.
- T045 depends on T040 and T043. T046 depends on T040, T042, and T044. T047 depends on T041 and T046.
- T048-T051 may run in parallel after the convention results are known.
- T052-T054 and final documentation audit T057 may run in parallel after the user-story checkpoints; T055 depends on T037 and T053-T054; T056 follows T055; T058 depends on T051-T052; T059 runs last after T052-T058.

## Parallel Execution Examples

### User Story 1

```text
Parallel fixture batch: T005, T006, T007
Parallel ADR lineage batch after T009: T011, T012, T013
Parallel document-sync batch after T010: T015, T016, T017, T018, T019, T020, T021, T022, T023
```

### User Story 2

```text
Tests-first batch: T027, T028
After T027-T029:
  Windows chain: T030 -> T031 -> T036
  Android chain: T032 -> T033 -> T034 -> T037
```

### User Story 3

```text
Tests-first batch: T040, T041, T042
Platform wiring batch: T043, T044
Documentation batch after validation: T048, T049, T050, T051
```

## Implementation Strategy

### Governance MVP: User Story 1

1. Complete Setup and the governance guard.
2. Complete T005-T026.
3. Stop and verify recorded owner approval, Constitution 3.0.0, accepted ADR-0006, synchronized docs, the governance audit, and boundary fixtures.
4. Merge this checkpoint independently if a documentation/policy-only change is desired.

### Functional math MVP: User Stories 1 and 2

1. Start only from the accepted User Story 1 checkpoint.
2. Write the public-contract and generated-graph tests first.
3. Add the one alias gateway and the two authored platform build chains.
4. Stop after T039 and verify header-only, zero-conversion consumption on both platforms.

### Full delivery

1. Add the shared convention suite and Android device runner.
2. Validate Windows/SSE and Android/NEON behavior.
3. Finish all regression and generated-output checks.
4. Re-run this same validation set whenever the pinned foundation revision changes.

## Notes

- `[P]` tasks edit different files or platform trees after their prerequisites.
- Tests and fixtures precede the implementation they constrain.
- Generated Visual Studio, CMake, Gradle, Ninja, binary, and intermediate outputs are never edited manually.
- No task adds World entities, transform components, scene persistence, Renderer features, or another public Forge subsystem.
- Commit after each task or small dependency-complete batch so the governance gate and platform changes remain reviewable.
