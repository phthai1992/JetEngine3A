# Tasks: Minimal Android Sandbox Build

**Input**: Design documents from `/specs/002-android-build-support/`

**Prerequisites**: `plan.md`, `spec.md`, `research.md`, `data-model.md`, `contracts/`, `quickstart.md`

**Tests**: Tests are required because FR-015, the implementation plan, and Constitution Principle VI require proportional lifecycle, build/package, architecture, device, and Windows-regression verification. Test tasks appear before the implementation they constrain.

**Organization**: Tasks are grouped by user story. Shared lifecycle/API work that every Android story needs is isolated in the Foundational phase. Generated files beneath `Build/`, `Intermediate/`, and `Binaries/` are never implementation targets.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel after its declared prerequisites because it touches different files and does not depend on another incomplete task in the parallel set.
- **[Story]**: Maps the task to User Story 1, 2, or 3 from `spec.md`.
- Every task names the authored file or validation entry it changes or executes.

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: Establish one source-controlled Android configuration surface while preserving generated-output policy.

- [X] T001 [P] Add explicit authored allow-rules for `Scripts/Build/Android/**` and Android generated-output ignore probes for `Build/Android/**`, `Intermediate/Android/**`, and `Binaries/Android/**` in `.gitignore`
- [X] T002 [P] Replace the AGDE/MSBuild target metadata with the canonical Gradle `externalNativeBuild` manifest: pinned foundation commit, Debug configuration, `arm64-v8a`, API 31, NDK `21.4.7075529`, SDK CMake `3.22.1`/Ninja, application/native-library identities, module sources, triangle shaders, and stable output paths in `Scripts/Build/Android/JetEngineAndroidBuild.psd1`

**Checkpoint**: Android metadata has one authored owner, and no generated Android file is treated as source.

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: Approve the cross-module architecture and implement/test the platform-neutral lifecycle and late-bound surface contracts required by every user story.

**CRITICAL**: T003 is a governance gate. Do not begin T004-T016 until ADR-0005 is reviewed and accepted.

- [X] T003 Author ADR-0005 covering `JetEngineApp` entry ownership, `ForgeBaseActivity` reuse, late-bound window ownership, `SurfaceRecreated`, failure cleanup, thread affinity, alternatives, migration, and verification; record `Accepted` only after architecture approval in `Docs/Architecture/Decisions/0005-foundation-android-host.md`, then add the existing ADR-0004 and new ADR-0005 with accurate statuses to `Docs/Architecture/Decisions/README.md`
- [X] T004 [P] Document `SurfaceRecreated` state transitions, world/session preservation, final-shutdown behavior, and Android callback mapping in `Docs/Architecture/04-runtime-lifecycle.md` after T003
- [X] T005 [P] Document the new Application, ForgeBackend, and private Launcher ownership/lifetime boundaries in `Engine/Source/Runtime/Application/README.md`, `Engine/Source/Runtime/ForgeBackend/README.md`, and `Engine/Source/Programs/Launcher/README.md` after T003
- [X] T006 [P] Add failing tests proving `SurfaceRecreated` unload returns Runtime to `Initialized`, preserves game/world identity, reloads to `Running`, and still permits idempotent final shutdown in `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` after T003
- [X] T007 [P] Add failing state-machine and public-adapter tests for zero bind, double bind, load while unbound, bind-load-unload-clear order, clear while loaded, repeated clear, non-Forge backend mismatch, wrong-thread access, and unchanged state after every failure in `Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingStateTests.cpp` and `Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingContractTests.cpp` after T003
- [X] T008 [P] Add failing host-policy tests for first-load classification, Android full-unload classification, draw guards, surface generation, stable session generation, and final exit in `Engine/Source/Programs/Launcher/Tests/FoundationHostLifecyclePolicyTests.cpp` after T003
- [X] T009 Register T006-T008 in explicit JetEngine runtime/host and foundation-linked ForgeBackend test targets with required private include paths in `Scripts/Build/Windows/JetEngineBuild.psd1`, generate/build those targets, and preserve the expected red evidence caused only by the missing `SurfaceRecreated`, binding, and host-policy behavior before starting T010
- [X] T010 Add `Application::ReloadReason::SurfaceRecreated`, make reason handling exhaustive, and preserve the existing non-shutdown runtime session path in `Engine/Source/Runtime/Application/Public/ReloadReason.h` and `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp` to satisfy T006
- [X] T011 Implement the foundation-neutral `Unbound → Bound → SurfaceLoaded → Bound → Unbound` transition guard used by production and T007 in `Engine/Source/Runtime/ForgeBackend/Private/ForgeSurfaceBindingState.h`
- [X] T012 Replace the window-taking factory with window-independent creation and add `Core::RuntimeResult` bind/clear functions using only `IGraphicsDevice&` and `std::uintptr_t` in `Engine/Source/Runtime/ForgeBackend/Public/ForgeGraphicsDevice.h`
- [X] T013 Implement backend type checks, owner-thread validation, bind/clear failures, platform-neutral renderer initialization, Win32 handle construction, Android `WINDOW_HANDLE_TYPE_ANDROID`/`ANativeWindow*` construction, and platform-appropriate diagnostics in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp` using T011-T012
- [X] T014 Implement the testable first-load/surface-recreation/shutdown classification and drawable-state policy required by T008 in `Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationHostLifecyclePolicy.h`
- [X] T015 Refactor `JetEngineApp::Init/Load/Unload/Update/Draw/Exit` to create graphics without a window, bind only in `Load`, unload then clear, preserve world/session on Android `RELOAD_TYPE_ALL`, retain Windows shutdown/reset semantics, and guard invalid-surface work; emit one-line UTF-8 messages with exact prefix `JetEngineLifecycle ` followed by compact JSON containing `schema:1`, `stage`, `reason`, `outcome`, `sessionGeneration`, `surfaceGeneration`, and `worldId`, independently of `JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS`; use only the closed vocabulary and canonical initial-load/recreation/shutdown sequences in `specs/002-android-build-support/contracts/android-foundation-host-lifecycle.md`, advancing `surfaceGeneration` exactly once on `surface.load success`, in `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`
- [X] T016 Rebuild the red-gated targets from T009, require all T006-T008 tests to pass, and run the existing Windows lifecycle suite through `Tests/Integration/run-entry-lifecycle-validation.ps1`; fix only failures attributable to T010-T015 before opening any user-story phase

**Checkpoint**: ADR accepted; Windows compiles; surface lifetime is explicit, tested, foundation-neutral, and safe before Android build generation starts.

---

## Phase 3: User Story 1 - Build a Minimal Android Sandbox Package (Priority: P1) — Build MVP

**Goal**: From a clean checkout on a supported Windows host, generate and build one minimal Debug ARM64 APK containing the existing Sandbox native application and Android Vulkan triangle shaders, with actionable prerequisite failures and no manual generated-file edits.

**Independent Test**: Run prerequisite checks, generate the CMake/Gradle workspace twice, build Debug target `ForgeGame` for `arm64-v8a` through the generated Gradle wrapper, and inspect `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk` for API 31, the upstream Activity, `libForgeGame.so`, required runtime data, and triangle shaders while proving excluded sample/reload content is absent.

### Tests for User Story 1

- [X] T017 [P] [US1] Replace AGDE/Visual Studio prerequisite cases with failing positive/negative coverage for missing submodule, wrong commit, wrong JDK/NDK, missing SDK 31/build tools/adb/aapt, missing or wrong SDK CMake `3.22.1`, missing Ninja, missing FSL/shader inputs, a valid environment with no Visual Studio/AGDE, and a repository path containing spaces and non-ASCII characters in `Tests/Integration/android-prerequisite-validation.ps1`
- [X] T018 [P] [US1] Add failing Gradle/CMake/package contract coverage requiring one generated top-level `CMakeLists.txt`, dependency-ordered foundation/JetEngine targets, only shared target `ForgeGame`, `arm64-v8a`, CMake/NDK pins, no Android `.sln`/`.vcxproj`, API/activity/native-library/assets assertions, and all example/Art/ReloadServer/automation/unsupported-ABI/credential exclusions in `Tests/Architecture/verify-generated-output.ps1` and `Tests/Integration/android-package-validation.ps1`

### Implementation for User Story 1

- [X] T019 [US1] Implement read-only, pre-compilation prerequisite checks with injectable roots, exact JDK/SDK/NDK/CMake/Ninja observations, no Visual Studio/AGDE probe, stage-tagged actionable remediation, lossless/quote-safe paths, and no connected-device requirement in `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1` to satisfy T017
- [X] T020 [P] [US1] Author the generated-package Gradle overlay with compile/target/min SDK 31, NDK `21.4.7075529`, `externalNativeBuild.cmake` path/version `3.22.1`, target `ForgeGame`, `arm64-v8a` only, application id `com.jetengine.sandbox.debug`, Debug signing, generated assets, required foundation Java dependencies, and no production build types in `Scripts/Build/Android/Packaging/app/build.gradle`
- [X] T021 [P] [US1] Author the minimal manifest overlay with fully qualified `com.forge.unittest.ForgeBaseActivity`, `android:exported="true"`, `android.app.lib_name=ForgeGame`, landscape configuration, launcher intent, and no ReloadServer-only network/cleartext permissions in `Scripts/Build/Android/Packaging/app/src/main/AndroidManifest.xml`
- [X] T022 [P] [US1] Adapt staging to CMake/Gradle native outputs: prove the target is below `Intermediate/Android`, clean-recreate it, stage only `arm64-v8a` runtime libraries, Android GPU data, JetEngine `PathStatement.txt`, and non-empty triangle Vulkan shader outputs, and reject sample Art/reload/automation content in `Scripts/Build/Android/StageAndroidRuntime.ps1`
- [X] T023 [US1] Replace the AGDE solution generator with a root-relative/idempotent CMake/Gradle generator that clean-recreates `Build/Android` and `Intermediate/Android/Packaging`, copies the pinned foundation packaging scaffold, applies T020-T021 overlays, and derives foundation OS/Renderer/Ozz source selection from pinned upstream project definitions without submodule edits in `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1`
- [X] T024 [US1] Emit one generated top-level `Build/Android/CMakeLists.txt` plus deterministic fragments defining dependency-ordered FoundationOzzBase, FoundationOzzAnimation, FoundationOS, FoundationRenderer, JetEngineCore, GameFramework, EngineRuntime, ForgeBackend, Sandbox, and shared `ForgeGame`; include existing `JetEngineApp`, exclude `FoundationGuidCompatibility.cpp`, examples/Art/automation/ReloadServer, and encode Debug/thread-validation, include/definition/link/AGDK contracts in `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1`
- [X] T025 [US1] Add authored `ANDROID_VULKAN` triangle compilation and a Gradle build orchestrator that binds pre-build shader/staging dependencies, configures `android_native_app_glue.c`, forced `ANativeActivity_onCreate`, `c++_shared`, and required Android/Vulkan libraries, runs generated Gradle `externalNativeBuild`/Debug packaging, suppresses ReloadServer, and copies the APK to `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk` in `Scripts/Build/Android/CompileAndroidShaders.ps1` and `Scripts/Build/Android/BuildJetEngineAndroid.ps1`
- [X] T026 [US1] Run every positive and negative case in `Tests/Integration/android-prerequisite-validation.ps1` and correct CMake/Ninja/SDK stage names/remediation in `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1` until all cases pass before native compilation
- [X] T027 [US1] Satisfy T018 and complete deterministic generated-output validation: seed/remove a stale sentinel, fingerprint normalized generated CMake/Gradle/manifest/Activity/`PathStatement.txt` text and sorted packaging/staging/shader lists while excluding `.cxx`, caches, logs, binaries/APKs/tool metadata, run `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` twice, reject any Android `.sln`/`.vcxproj`, require matching fingerprints, foundation cleanliness, and zero authored-file mutation in `Tests/Architecture/verify-generated-output.ps1`
- [X] T028 [US1] Run `Scripts/Build/Android/BuildJetEngineAndroid.ps1` to build Debug `ForgeGame` for `arm64-v8a` through Gradle/CMake/Ninja/NDK, then run every positive/negative assertion in `Tests/Integration/android-package-validation.ps1` against `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk`
- [X] T029 [US1] Replace Visual Studio/AGDE/MSBuild instructions with exact JDK/SDK31/NDK/CMake/Ninja prerequisites, generation, Gradle build entry, stable APK path, package inspection, generated cleanup, and troubleshooting in `Docs/Build/Android.md`
- [X] T030 [US1] Validate and remove only `Build/Android`, `Intermediate/Android`, and `Binaries/Android`, keep external dependency caches warm, then time the complete prerequisite-check → generation → Debug build → staging → APK flow against the 10-minute target and record host/tool versions, duration, artifact path, and limitations in `Docs/Build/Android.md`

**Checkpoint**: User Story 1 is independently complete when the minimal API-31 ARM64 APK is reproducible and passes package validation without a connected device.

---

## Phase 4: User Story 2 - Launch Sandbox and See the Triangle (Priority: P1) — Functional MVP

**Goal**: Install the US1 APK on an Android 12+ ARM64 Vulkan 1.1 physical device, display the existing triangle, avoid invalid-surface work, and resume it in the same process after basic background/surface recreation.

**Independent Test**: Given a contract-conformant APK from US1, qualify one explicit device, perform three clean install/launch attempts with triangle visible within 8 seconds, then background/resume with the same PID/world identity and triangle visible within 5 seconds, with no fatal or invalid-surface log.

### Tests for User Story 2

- [X] T031 [P] [US2] Create a failing device smoke validator for explicit/ambiguous serial selection, offline/unauthorized/disconnected states, API ≥31, `arm64-v8a`, packed Vulkan feature decoding with an Unknown fallback, out-of-storage/install failures, three clean install/launch attempts, startup timing, process state, and fatal logcat patterns in `Tests/Integration/android-device-smoke.ps1`
- [X] T032 [P] [US2] Create a failing lifecycle validator that parses exact `JetEngineLifecycle ` + schema-1 single-line JSON records from T015, rejects values outside the contract's closed `stage`/`reason`/`outcome` vocabulary, and compares pre/post PID, `sessionGeneration`, `surfaceGeneration`, and `worldId`; assert the canonical `surface.unload → surface.clear → surface.bind → surface.load → presentation.first` success sequence for `SurfaceRecreated`, no presentation between unload and load, stable session/world, exactly-one surface-generation advance, no `session.shutdown` during recreation, resume timing, and one effective safe final shutdown in `Tests/Integration/android-surface-resume.ps1`

### Implementation for User Story 2

- [X] T033 [US2] Implement packed `android.hardware.vulkan.version` decoding that rejects only a known version below 1.1 and defers Unknown to named renderer-init/presentation logs; add deterministic device selection, distinct `Device.Selection`/`Device.Connection`/`Device.Storage`/`Device.Install` stages, clean uninstall/install/start, three-attempt timing, and failure log preservation in `Tests/Integration/android-device-smoke.ps1`
- [X] T034 [P] [US2] Implement a bounded same-process surface-recreation sequence—short Home/resume, longer Home/resume, then foreground Android Settings before returning to Sandbox—with lifecycle ordering assertions, stable PID/session/world, required later surface generation, 5-second presentation timing, and preserved diagnostics; map the pinned foundation's exact logcat tag/message `the-forge-app` / `term window` to semantic `APP_CMD_TERM_WINDOW`, correlate it with the subsequent canonical `SurfaceRecreated` records in the same PID/captured slice, never require a nonexistent literal `APP_CMD_TERM_WINDOW` message, and return `Inconclusive` rather than success when no attempt observes the mapped callback-to-recreation sequence in `Tests/Integration/android-surface-resume.ps1`
- [X] T035 [US2] Create the end-to-end orchestrator with `-DeviceSerial`, `-ApkPath`, package-only/device modes, package inspection, device smoke, surface resume, manual visual confirmation prompt, and concise failure handoff; treat surface result `Inconclusive` as non-passing acceptance in `Tests/Integration/run-android-sandbox-validation.ps1`
- [ ] T036 [US2] Execute three clean installation/launch attempts through `Tests/Integration/run-android-sandbox-validation.ps1`, manually confirm the existing triangle within 8 seconds each time, and record device/API/ABI/Vulkan/log evidence in `Docs/Build/Android.md`
- [ ] T037 [US2] Execute the bounded same-process scenario through `Tests/Integration/android-surface-resume.ps1` and pass only after the exact foundation logcat marker `the-forge-app` / `term window` proves semantic `APP_CMD_TERM_WINDOW` before the correlated `SurfaceRecreated` sequence, with triangle restoration within 5 seconds, stable PID/session generation/world id, and a later surface generation; otherwise record `Inconclusive` in `Docs/Build/Android.md` and leave FR-008/SC-003 acceptance open

**Checkpoint**: User Story 2 is complete when the triangle proof and session-preserving surface lifecycle pass on a qualifying physical device. US1 + US2 together are the functional Android MVP requested by the feature.

---

## Phase 5: User Story 3 - Preserve the Existing Engine Composition (Priority: P2)

**Goal**: Prove Android remains an additive private host/backend integration: one `JetEngineApp` entry, no JetEngine Activity/Java game logic, no native/foundation public-type leakage, disposable generated output, and unchanged Windows support without Android prerequisites.

**Independent Test**: Run architecture/source/package scans and a Windows lifecycle build in an environment with Android/JDK/NDK variables absent; require exactly one production entry, no forbidden public types or custom Activity, clean generated/submodule state, and a passing existing Windows matrix.

### Tests for User Story 3

- [X] T038 [P] [US3] Add a fixture that must be rejected for exposing `ANativeWindow`, `ANativeActivity`, or `android_app` from a public contract in `Tests/Architecture/fixtures/foundation-boundary/invalid-android-native/Public/AndroidNativeLeak.h`
- [X] T039 [P] [US3] Re-run and adapt the T027 Android checks for generated CMake/Gradle output while preserving source-control hardening for production credentials/keys, unsupported native binaries/ABIs, and generated artifact leakage outside approved roots in `Tests/Architecture/verify-generated-output.ps1`

### Implementation for User Story 3

- [X] T040 [US3] Extend forbidden public symbols and fixture execution for Android native types while preserving the approved private FoundationHost/ForgeBackend exceptions and exactly-one-entry rule in `Tests/Architecture/verify-foundation-boundary.ps1` to satisfy T038
- [X] T041 [P] [US3] Reconcile generated-CMake source/package assertions for exactly one `DEFINE_APPLICATION_MAIN`, no Android-specific engine application, no JetEngine-authored Java/Kotlin Activity/game logic, fully qualified upstream Activity, and no example source inclusion in `Tests/Integration/android-package-validation.ps1`
- [X] T042 [P] [US3] Extend the Windows-isolation validator to remove Android/JDK/NDK/CMake/Ninja/Gradle variables and inject fail-fast sentinels for Java, Gradle, CMake, Ninja, adb, SDK, and NDK tools before invoking the existing Windows generation/build/lifecycle matrix in `Tests/Integration/windows-without-android-prerequisites.ps1`
- [X] T043 [US3] Run `Tests/Architecture/verify-foundation-boundary.ps1`, `Tests/Architecture/verify-generated-output.ps1`, and `Tests/Integration/android-package-validation.ps1`; fix production code or authored generator/source selection first, and modify an assertion only when it demonstrably contradicts the accepted contracts—never weaken a required boundary or negative check
- [X] T044 [US3] Run `Tests/Integration/windows-without-android-prerequisites.ps1` after the CMake/Gradle migration and fix platform guards or source selection regressions only in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp`, `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`, `Scripts/Build/Windows/JetEngineBuild.psd1`, and `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`
- [X] T045 [US3] Update the authoritative module/dependency maps with the Android host flow and approved private integration edges, without adding Android/The Forge dependencies to Core, Framework, Projects, or public Runtime contracts, in `Docs/Architecture/02-module-map.md` and `Docs/Architecture/03-dependency-rules.md`

**Checkpoint**: User Story 3 is independently complete when static/package boundaries and the full Android-free Windows validation pass with exactly one production entry.

---

## Phase 6: Polish & Cross-Cutting Concerns

**Purpose**: Synchronize contributor documentation and run final end-to-end, constitution, and source-control gates across all stories.

- [X] T046 [P] Update Android package-only, generated CMake/Gradle, physical-device, manual visual, architecture, and Windows-isolation test entry points and expected generated evidence in `Tests/README.md`
- [X] T047 [P] Reconcile implemented script parameters, generated CMake project command, Gradle build entry, APK inspection, three clean installations, same-PID resume, troubleshooting, and expected outcomes with `specs/002-android-build-support/quickstart.md`
- [X] T048 Parse every authored Android/validation PowerShell file for syntax errors and run prerequisite/generated-output/package tests through `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1`, `Tests/Integration/android-prerequisite-validation.ps1`, `Tests/Architecture/verify-generated-output.ps1`, and `Tests/Integration/android-package-validation.ps1`
- [ ] T049 Execute the complete documented flow in `specs/002-android-build-support/quickstart.md`: deterministic generation, Debug APK build/inspection, three device install/launch checks, surface resume, architecture checks, and Windows isolation
- [X] T050 Confirm `git status --short`, submodule status, and `Tests/Architecture/verify-generated-output.ps1` report zero generated CMake/Gradle projects, APKs, native libraries, shader outputs, staged data, captures, or credentials as source changes
- [X] T051 Perform the final Constitution v2.0.0 compliance review against accepted ADR-0005; add only an implementation note for the Gradle/CMake migration and update any inconsistent ownership, lifetime, threading, verification, or generated-output statements in `Docs/Architecture/Decisions/0005-foundation-android-host.md` without changing the accepted architectural decision

**Checkpoint**: All acceptance criteria, documentation, governance, and source-control gates pass; only authored implementation/test/documentation files remain as changes.

---

## Phase 7: Android Release Package and Debug-Only Diagnostics

**Purpose**: Extend the generated Android package workflow with an optimized, locally installable Release APK while ensuring investigation-only instrumentation and structured debug logging are compiled and linked only in Debug. Production signing, AAB, store publishing, new ABIs, and Automation remain excluded.

- [X] T052 Update the feature scope, implementation plan, research decision, data model, build/package contract, and lifecycle diagnostics contract for the `Debug` + `Release` Android matrix; define Debug package id `com.jetengine.sandbox.debug`, Release package id `com.jetengine.sandbox`, local debug-key signing for both installable developer APKs, and the exclusion of production signing/AAB/store delivery in `specs/002-android-build-support/spec.md`, `plan.md`, `research.md`, `data-model.md`, and `contracts/*.md`
- [X] T053 Add failing configuration-matrix coverage requiring Gradle Debug/Release variants, configuration-aware APK identity/output validation, Debug-only `AndroidVulkanPresentDiagnostics.cpp`, Debug-only Swappy linker wrappers, Debug-only `JetEngineLifecycle`/present-diagnostic strings, Release optimization/thread-validation definitions, and continued Profile/Automation/AAB/credential exclusions in `Tests/Architecture/verify-generated-output.ps1`, `Tests/Integration/android-prerequisite-validation.ps1`, and `Tests/Integration/android-package-validation.ps1`; preserve the expected red evidence before T054-T056
- [X] T054 Extend `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, `VerifyAndroidPrerequisites.ps1`, and `Packaging/app/build.gradle` with authored Debug/Release metadata and variants while keeping API 31, ARM64, Vulkan, upstream `ForgeBaseActivity`, generated roots, local debug-key signing, and all existing exclusions unchanged
- [X] T055 Make `GenerateJetEngineAndroidProject.ps1` emit configuration-specific definitions/source/link options and make `BuildJetEngineAndroid.ps1 -Configuration Debug|Release` run the matching Gradle task and copy to `Binaries/Android/arm64-v8a/<Configuration>/JetEngineSandbox.apk`; reject every other configuration before mutation
- [X] T056 Hard-gate Android Vulkan present instrumentation, the raw-present debug property, Swappy wrappers, and structured `JetEngineLifecycle` debug records behind Android Debug compilation in `Engine/Source/Runtime/ForgeBackend/Private/AndroidVulkanPresentDiagnostics.cpp`, `ForgeGraphicsDevice.cpp`, and `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`
- [X] T057 Run the prerequisite negative suite and package self-tests, then build and inspect both Debug and Release APKs; require Debug instrumentation evidence to be present, Release evidence absent, installable signatures/package identities correct, package contents identical to the minimal allow-list, and generated output deterministic
- [X] T058 Update contributor commands, package identities, stable Debug/Release paths, local-signing limitation, debug-only diagnostics/property behavior, package inspection, and generated cleanup in `Docs/Build/Android.md`, `Tests/README.md`, and `specs/002-android-build-support/quickstart.md`
- [X] T059 Run final foundation-boundary, generated-output, Debug/Release package inspection, source-control/generated-output, foundation-submodule cleanliness, and Windows-without-Android-prerequisites regression gates; leave physical-device-only T036, T037, and T049 open until qualifying evidence exists

**Checkpoint**: Both Android APK configurations are reproducible and package-valid, Release contains no investigation instrumentation/debug lifecycle records, and the Windows workflow remains Android-independent.

**Closure status (2026-08-05)**: Authored implementation and every host-side automated gate are closed. T036, T037, and the device-dependent portion of T049 remain intentionally unchecked because no qualifying physical API-31+ ARM64 Vulkan 1.1 device/manual observation was available. They are deferred acceptance evidence, not implementation failures, and must not be represented as passed until their recorded procedures succeed.

---

## Dependencies & Execution Order

### Phase dependencies

- **Phase 1 — Setup**: No dependencies. T001 and T002 can run in parallel.
- **Phase 2 — Foundational**: Depends on Phase 1. T003 must be accepted before any later foundational task. T004-T008 can then start in parallel; T009 registers and executes the expected red tests before T010-T015 implement behavior; T016 requires the same targets green and closes the phase.
- **Phase 3 — US1**: Depends on completed Phase 2 and migrated manifest T002. Red test contracts T017-T018 precede verifier/CMake/Gradle implementation. US1 produces the APK consumed by US2 and package-aware portions of US3.
- **Phase 4 — US2**: Depends on Phase 2 and a contract-conformant US1 APK. T031-T032 are written first; T033-T034 can then proceed in parallel; T035 orchestrates them; T036-T037 require a physical device.
- **Phase 5 — US3**: Depends on Phase 2; T039/T041/T043 also require the US1 generated-output/package validators. Its boundary fixture and Windows-isolation work may start while US1 finishes or US2 device validation is in progress.
- **Phase 6 — Polish**: Depends on all selected stories. T046-T047 can run in parallel; T048-T051 are final sequential gates.
- **Phase 7 — Release + diagnostics isolation**: Depends on the generated Gradle/CMake and package-validation work from US1/US3. T052 updates the authoritative scope first; T053 records red configuration/isolation evidence; T054-T056 implement the matrix in dependency order; T057 verifies both APKs; T058 documents only verified behavior; T059 reruns cross-platform final gates. It does not depend on physical-device-only T036-T037.

### User story dependency graph

```text
Setup
  ↓
Foundational architecture/lifecycle
  ├──────────────→ US1 Build APK ──────────────→ US2 Run Triangle
  │                       │                           │
  │                       └────────→ US3 Package/Entry checks
  └────────────────────────────────→ US3 Static/Windows checks
                                                      │
                         US1 + US2 + US3 ──────────────┘
                                      ↓
                                    Polish
```

### Within-story order

- Write the story's failing tests before its implementation.
- For US1: prerequisite/CMake/Gradle/package contracts → verifier/overlays/staging → generated foundation/JetEngine CMake graph → FSL/Gradle externalNativeBuild/APK → deterministic build/package evidence.
- For US2: device/lifecycle assertions → device capability/install/launch implementation → resume implementation → orchestrator → physical manual evidence.
- For US3: failing boundary fixture → scanners/isolation wrapper → static/package gates → Windows regression → architecture documentation.

---

## Parallel Execution Examples

### User Story 1

After Phase 2:

```text
Parallel set A:
  T017  Tests/Integration/android-prerequisite-validation.ps1
  T018  Tests/Architecture/verify-generated-output.ps1 + Tests/Integration/android-package-validation.ps1

After T017-T018 are written:
Parallel set B:
  T020  Scripts/Build/Android/Packaging/app/build.gradle
  T021  Scripts/Build/Android/Packaging/app/src/main/AndroidManifest.xml
  T022  Scripts/Build/Android/StageAndroidRuntime.ps1
```

T023-T025 remain sequential because they establish the generated CMake graph before wiring shader/staging/Gradle packaging around it.

### User Story 2

After a US1 APK exists:

```text
Parallel set A:
  T031  Tests/Integration/android-device-smoke.ps1
  T032  Tests/Integration/android-surface-resume.ps1

After both test contracts are written:
Parallel set B:
  T033  Implement device qualification/install/launch assertions
  T034  Implement background/resume lifecycle assertions
```

T035 waits for both validators; T036-T037 use one selected physical device sequentially.

### User Story 3

After Phase 2, and while US2 physical validation runs:

```text
Parallel set:
  T038  Android native public-leak fixture
  T042  Windows-without-Android isolation validator
```

After T027 establishes Android generated-output assertions and US1 package validation exists, T039 and T041 can join that parallel work. T040 waits for T038; T043-T045 consolidate the results.

---

## Implementation Strategy

### Build MVP first

1. Complete Setup.
2. Complete and pass the Foundational architecture/lifecycle gate.
3. Complete US1.
4. Stop and validate the APK independently without a device.

US1 is the build MVP because it proves a reproducible, minimal Android package. It is not yet the full user-requested renderer proof.

### Functional MVP

1. Start from the validated US1 APK.
2. Complete US2.
3. Stop and validate three clean installs plus one same-process resume on a physical device.

US1 + US2 are the minimum functional delivery requested: the current Sandbox renders its existing triangle on Android 12+ through `JetEngineApp`.

### Complete delivery

1. Complete US3 static/package boundary and Windows-isolation gates; its non-package tasks may overlap late US1/US2 work.
2. Complete Polish and cross-cutting validation.
3. Do not merge if ADR-0005 is not accepted, any generated artifact is tracked, the foundation submodule is dirty, or Windows requires Android prerequisites.

---

## Notes

- `[P]` means parallelizable only after earlier named prerequisites are complete.
- Android build/device tools are opt-in; Windows paths must not probe them.
- The Forge/Android native types are permitted only in ForgeBackend private implementation and private FoundationHost code.
- Generated CMake/Gradle projects, `.cxx` intermediates, shaders, native libraries, and APKs are validation products, not files to edit.
- Manual triangle observation is intentional; unattended screenshot/pixel automation remains out of scope.
- Each task should be committed alone or with its directly coupled failing test/implementation pair so regressions remain attributable.
