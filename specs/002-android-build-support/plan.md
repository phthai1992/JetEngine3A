# Implementation Plan: Minimal Android Sandbox Build

**Branch**: `002-android-build-support` | **Date**: 2026-08-04 | **Spec**: [spec.md](./spec.md)
**Input**: Feature specification from `/specs/002-android-build-support/spec.md`

## Summary

Add one Android target with Debug and Release configurations that packages the existing Sandbox and renders its existing triangle on a physical Android 12-or-newer ARM64 device with Vulkan 1.1. The Android executable continues to use the existing `JetEngineApp`; the platform path reuses The Forge's `ForgeBaseActivity`, `NativeActivity`, native-app-glue entry point, Android OS layer, and Vulkan renderer without introducing a JetEngine Java/Kotlin activity. Release is an optimized, non-debuggable, locally debug-key-signed validation APK rather than a production/store artifact, and investigation-only present diagnostics and structured lifecycle logs are compiled only in Debug.

The design adds a late-bound native-window seam between the private Foundation host and `ForgeBackend`, because Android does not provide an `ANativeWindow` when `IApp::Init()` runs. It also distinguishes temporary Android surface destruction from application shutdown so that background/resume can unload and recreate graphics resources while preserving the engine runtime and Sandbox world. Gradle is the Android build entry point: Android Gradle Plugin `externalNativeBuild` invokes a generated CMake target graph through SDK CMake/Ninja and NDK r21e, then packages the native library and staged runtime data. The CMake graph, Gradle workspace, assets, shader binaries, APK, and other intermediate outputs are generated under ignored build roots; no upstream The Forge source or package template is edited.

## Technical Context

**Language/Version**: C++17 for JetEngine modules; The Forge pinned-source libraries retain their existing C++14/C99 settings; PowerShell 5.1-compatible build scripts; Java is limited to the copied upstream `ForgeBaseActivity`
**Primary Dependencies**: The Forge commit `7443530ef7e888771f307de74b7872becfd64450`; The Forge Android OS and Vulkan renderer sources; Android NDK r21e (`21.4.7075529`); Android SDK CMake `3.22.1` with bundled Ninja; JDK 17; Android SDK platform 31; Gradle wrapper 7.4 and Android Gradle Plugin 7.3.0 from the pinned foundation; `androidx.games:games-controller:2.0.1` for the Paddleboat Java bridge required by the upstream host, with Prefab disabled because native AGDK libraries are linked by generated CMake
**Storage**: No persistent product data. Authored source and scripts are repository inputs; generated CMake files, Gradle workspace, compiled shaders, native libraries, APK, logs, and captures stay under ignored build/output roots
**Testing**: Existing JetEngine C++ tests and architecture scripts; new host-side lifecycle and surface-binding contract tests including backend/thread failure paths; PowerShell build/package validation from paths containing spaces and non-ASCII text; `adb` install/launch/background/resume smoke validation with structured lifecycle log fields; manual visual confirmation of the triangle
**Target Platform**: Build host: Windows x64 with PowerShell, Git, JDK 17, and Android SDK command-line tools; Android native compilation uses SDK CMake/Ninja and NDK r21e and does not require Visual Studio or AGDE. Runtime: physical non-VR phone/tablet, Android 12/API 31 or newer, `arm64-v8a`, Vulkan 1.1-capable GPU
**Project Type**: Native modular C++ engine plus a generated Android application package
**Performance Goals**: Triangle visible within 8 seconds of launch for three consecutive clean Debug installation/launch attempts; triangle visible again within 5 seconds after one background/resume cycle; Debug build completes within 10 minutes after repository-generated Android roots are removed while external dependency caches remain warm; Release package inspection proves Debug instrumentation is absent
**Constraints**: Debug and Release Android configurations; API 31 minimum, target, and compile SDK baseline; ARM64 only; Vulkan only; no custom JetEngine Activity, no Java-side engine/game logic, no JNI namespace redesign, no The Forge sample application/Art bundle, no ReloadServer, no Automation/AAB/Play Store/production-signing work, and no Android prerequisite imposed on the Windows-only path
**Scale/Scope**: Existing Sandbox triangle and compile-time dependency flow (`Project → Framework → Engine`), with Core remaining foundational inside Engine; one native shared library (`libForgeGame.so`) per selected configuration, two stable APK handoff paths, one Activity from The Forge, one Debug physical-device smoke path, and a small platform-specific host/backend seam

## Constitution Check

### Pre-design gate

| Principle | Assessment | Planned evidence/control |
|---|---|---|
| I. Dependency Direction Is Non-Negotiable | PASS | Android adds no upward dependency. Sandbox still depends on Framework/Engine; `FoundationHost` privately composes the application and `ForgeBackend`. |
| II. Third-Party Foundation Isolation | PASS | The Forge, `ANativeWindow`, `NativeActivity`, and Vulkan-native details remain in `ForgeBackend` or `Engine/Source/Programs/Launcher/Private/FoundationHost/**`. Public contracts use engine-owned values and `std::uintptr_t` only at the private integration boundary. |
| III. Core Remains Foundational | PASS | No Android or The Forge dependency is introduced in Core. |
| IV. Cross-Module Architecture Requires an ADR | PASS | ADR-0005 is accepted and covers Android hosting, late-bound surfaces, and the non-shutdown surface-recreation lifecycle. The build-system pivot changes generated orchestration only and does not alter its ownership or public-contract decisions. |
| V. Public Contracts Are Explicit | PASS | The new reload reason and ForgeBackend surface-binding seam receive ownership, lifetime, ordering, threading, failure, and compatibility contracts in `contracts/`. |
| VI. Verification and Documentation Are Part of the Change | PASS | The plan includes C++ tests, architecture checks, package inspection, device smoke validation, lifecycle docs, module README updates, and a reproducible quickstart. |
| VII. Generated Output Is Never Source | PASS | Authored Android generators/overlays live under `Scripts/Build/Android`; generated CMake graph, Gradle workspace, shader outputs, libraries, and APK stay under `Build/`, `Intermediate/`, and `Binaries/`. |

The planning gate passes. ADR-0005 is already accepted, so implementation may continue in dependency order after the build artifacts and tests are reconciled with the Gradle/CMake decision.

### Post-design gate

The Phase 0 and Phase 1 design preserves every pre-design assessment:

- `Application::ReloadReason::SurfaceRecreated` is engine-owned and platform-neutral; it describes a runtime condition rather than exposing Android.
- The graphics-device factory no longer captures a native window at construction. The private host binds a copied numeric handle immediately before surface load and clears it after surface unload. Only `ForgeBackend` converts that value to `HWND` or `ANativeWindow*` under platform compile guards.
- `RenderSurfaceDesc` and all public GraphicsRHI types remain foundation-neutral.
- The generated Android app copies upstream packaging inputs and then applies JetEngine-owned deterministic overlays. Its single generated top-level `CMakeLists.txt` defines the foundation and JetEngine targets without patching the foundation submodule.
- The generated package contains only the Sandbox native library, required runtime libraries/data, JetEngine path mapping, and triangle shaders. It excludes The Forge sample application source, sample Art bundle, and reload server.
- Android verification is additive. The existing Windows generation/build/full lifecycle suite remains the compatibility gate and runs without Android tooling.

Post-design status: **PASS**. ADR-0005 remains the accepted architecture authority; the Gradle/CMake migration preserves its ownership, lifecycle, cleanup, threading, and public-boundary decisions.

## Project Structure

### Documentation for this feature

```text
specs/002-android-build-support/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── android-build-package.md
│   ├── android-foundation-host-lifecycle.md
│   └── forge-surface-binding.md
└── tasks.md                              # dependency-ordered implementation source of truth
```

### Authored source changes

```text
Docs/
├── Architecture/
│   ├── 02-module-map.md                  # add the Android private host flow
│   ├── 03-dependency-rules.md            # record approved private integration edges
│   ├── 04-runtime-lifecycle.md           # document SurfaceRecreated semantics
│   └── Decisions/
│       ├── README.md                      # index ADR-0004 and ADR-0005
│       └── 0005-foundation-android-host.md
└── Build/
    └── Android.md                        # prerequisites, build, install, troubleshoot

Engine/
├── Source/
│   ├── Runtime/
│   │   ├── Application/
│   │   │   ├── README.md
│   │   │   └── Public/ReloadReason.h
│   │   ├── EngineRuntime/
│   │   │   ├── Private/EngineRuntime.cpp
│   │   │   └── Tests/...
│   │   └── ForgeBackend/
│   │       ├── README.md
│   │       ├── Public/ForgeGraphicsDevice.h
│   │       ├── Private/
│   │       │   ├── ForgeGraphicsDevice.cpp
│   │       │   └── ForgeSurfaceBindingState.h
│   │       └── Tests/...
│   └── Programs/Launcher/
│       ├── Private/FoundationHost/
│       │   ├── FoundationHostLifecyclePolicy.h
│       │   └── JetEngineApp.cpp
│       ├── Tests/FoundationHostLifecyclePolicyTests.cpp
│       └── README.md

Projects/
└── Sandbox/
    ├── Source/Sandbox/...                # existing triangle application/game module
    └── Content/Shaders/Triangle/...      # existing FSL shader inputs

Scripts/
└── Build/
    ├── Windows/
    │   ├── JetEngineBuild.psd1           # register new lifecycle/binding tests
    │   └── GenerateJetEngineSolution.ps1 # preserve Windows-only isolation
    └── Android/
        ├── JetEngineAndroidBuild.psd1
        ├── VerifyAndroidPrerequisites.ps1
        ├── GenerateJetEngineAndroidProject.ps1
        ├── BuildJetEngineAndroid.ps1
        ├── CompileAndroidShaders.ps1
        ├── StageAndroidRuntime.ps1
        └── Packaging/
            └── app/
                ├── build.gradle
                └── src/main/AndroidManifest.xml

Tests/
├── README.md
├── Architecture/
│   ├── fixtures/foundation-boundary/invalid-android-native/Public/AndroidNativeLeak.h
│   ├── verify-foundation-boundary.ps1
│   └── verify-generated-output.ps1
└── Integration/
    ├── android-prerequisite-validation.ps1
    ├── android-package-validation.ps1
    ├── android-device-smoke.ps1
    ├── android-surface-resume.ps1
    ├── run-android-sandbox-validation.ps1
    ├── run-entry-lifecycle-validation.ps1
    └── windows-without-android-prerequisites.ps1

.gitignore                                 # explicitly retain authored Android scripts
```

### Generated structure

```text
Build/Android/
├── CMakeLists.txt                        # generated top-level native graph
└── generated/                            # generated source/option fragments

Intermediate/Android/
├── Packaging/                            # generated Gradle app + externalNativeBuild
├── .cxx/                                 # AGP/CMake/Ninja intermediates
├── CompiledShaders/
└── Staging/

Binaries/Android/arm64-v8a/Debug/
├── JetEngineSandbox.apk
└── symbols/                              # optional development symbols, generated

Binaries/Android/arm64-v8a/Release/
└── JetEngineSandbox.apk                  # optimized local validation APK; not store-ready
```

**Structure Decision**: Use the foundation-pinned Gradle wrapper and Android Gradle Plugin as the Android entry point, with `externalNativeBuild` linked to exactly one generated top-level CMake script. SDK CMake `3.22.1` and bundled Ninja compile the NDK target graph. The generator derives the pinned foundation source selection from upstream project definitions and emits JetEngine/foundation CMake targets without editing the submodule. JetEngine owns the manifest, generator, shader/staging steps, CMake graph, and packaging overlay; every concrete Android project/build artifact remains generated output.

## Design and Implementation Strategy

### 1. Architecture decision and public semantics

1. Author ADR-0005 before implementation code. Record the decision to:
   - retain `JetEngineApp` as the only engine-owned application object;
   - reuse the upstream `ForgeBaseActivity` and `NativeActivity` path;
   - create the graphics device independently of a presentation window;
   - bind/unbind a platform window only around surface load/unload;
   - preserve the runtime session across Android surface destruction;
   - avoid exposing The Forge or Android native types in engine public APIs.
2. Extend the engine-owned reload vocabulary with `SurfaceRecreated`.
3. Define `SurfaceRecreated` as a presentation-resource transition: loaded graphics resources are released, game/world state remains alive, and the next surface load reuses the same initialized runtime session.
4. Preserve current Windows mappings and `Shutdown` semantics exactly.

**Exit criterion**: ADR accepted; header-level contracts compile without Android or The Forge native types; lifecycle documentation describes every reason and its ownership effect.

### 2. Android build manifest and deterministic generation

1. Add `JetEngineAndroidBuild.psd1` as the single authored source of Android build metadata:
   - foundation commit and paths;
   - build system `GradleExternalNativeBuildCMake`, configurations `Debug` and `Release`, ABI `arm64-v8a`, and CMake `3.22.1`;
   - application/native target names;
   - API level 31 and NDK revision;
   - engine/project sources and dependencies;
   - FSL language `ANDROID_VULKAN` and triangle shader inputs;
   - generated/intermediate/output locations.
2. Add a prerequisite verifier that fails before generation with a named remediation for each missing item: exact submodule revision, JDK 17, Android SDK platform 31, NDK r21e, SDK CMake `3.22.1`, bundled Ninja, `adb`/`aapt`, The Forge Android OS/Renderer/packaging inputs, FSL inputs, and Sandbox shader sources. A valid Android environment without Visual Studio or AGDE must pass.
3. Generate exactly one top-level `Build/Android/CMakeLists.txt` plus deterministic included fragments. Derive the pinned foundation source selection from the upstream OS, Renderer, and Ozz project definitions, then emit dependency-ordered static targets for foundation and JetEngine modules and one shared `ForgeGame` application target. Bound generated Ninja job pools to four compile jobs and one link job so clean native builds remain reliable on Windows hosts without changing the foundation submodule.
4. Configure generated CMake for API 31, `arm64-v8a`, Debug or Release, C++ shared runtime, `android_native_app_glue.c`, `-u ANativeActivity_onCreate`, required Android/Vulkan system libraries, pinned prebuilt AGDK libraries, and the existing `JetEngineApp`. The pinned AGP maps its Gradle Release variant to CMake `RelWithDebInfo`; the generator treats both `Release` and `RelWithDebInfo` as the JetEngine Release definition set, while Gradle keeps the APK non-debuggable and strips native debug symbols. Debug alone includes `JETENGINE_DEBUG`, thread validation, Android Vulkan present diagnostics, the raw-present system-property hook, Swappy wrapper link options, and structured lifecycle logging. Release defines `JETENGINE_RELEASE`/`NDEBUG`, disables thread/runtime diagnostics and automation, and excludes the diagnostic source and wrapper link options. Exclude `FoundationGuidCompatibility.cpp`, examples, Art, automation, and ReloadServer.
5. Make generation idempotent and root-relative. Re-running it replaces only generated Android artifacts and does not modify authored or submodule files.
6. Compile the existing Sandbox triangle FSL sources through an authored PowerShell shader step using `ANDROID_VULKAN`; make the generated Gradle pre-build/native-package flow depend on it without relying on MSBuild targets.
7. Define the material fingerprint as normalized UTF-8 text content for generated `CMakeLists.txt`/`.cmake`, Gradle, manifest, copied Activity source, and `PathStatement.txt` inputs plus sorted repository-relative file lists for generated packaging/staging/shader trees. Normalize line endings and repository-root prefixes; exclude timestamps, logs, `.cxx`, Gradle caches, compiled native binaries, APKs, and tool-owned metadata.

**Exit criterion**: Two consecutive generations have the same material CMake/Gradle/package content; the generated graph contains no `.sln` or `.vcxproj`; Windows generation still runs on a host without Android variables; missing prerequisites fail before compilation with actionable diagnostics.

### 3. Late-bound native surface in ForgeBackend

1. Change the Forge graphics-device factory so renderer/device initialization does not require a window value.
2. Add the narrow surface-binding operations defined in [forge-surface-binding.md](./contracts/forge-surface-binding.md).
3. Store only a non-owning copied native-window value in the backend while a surface is eligible to load.
4. During `LoadRenderSurface`, convert the copied value under compile-time platform selection:
   - Windows: `WINDOW_HANDLE_TYPE_WIN32` and `HWND`;
   - Android: `WINDOW_HANDLE_TYPE_ANDROID` and `ANativeWindow*`.
5. Validate that bind occurs on the owning runtime thread, a non-zero handle exists, and no surface is already loaded. Clear only after surface resources have unloaded.
6. Keep renderer initialization diagnostics platform-neutral and retain Vulkan as the Android renderer.
7. Test both the internal binding state machine and the public bind/clear adapter, including non-Forge devices, wrong-thread calls, unchanged state after failure, and repeated cleanup.

**Exit criterion**: Windows and Android handle construction are covered by focused tests/compile checks; GraphicsRHI contracts remain unchanged; invalid ordering returns a named engine result rather than dereferencing a null/stale window.

### 4. JetEngineApp Android lifecycle adaptation

1. Keep `Init()` responsible for one-time application/runtime initialization, but no longer capture a presentation window there.
2. On every `Load()`:
   - obtain the current `pWindow->handle.window` supplied by The Forge;
   - bind it to the Forge backend;
   - choose `InitialLoad`, `Resize`, or `SurfaceRecreated` from the host's tracked state and incoming reload type;
   - load the runtime render surface;
   - mark the surface generation active only after success.
3. On Android `Unload(RELOAD_TYPE_ALL)` caused by `APP_CMD_TERM_WINDOW`:
   - unload using `SurfaceRecreated`;
   - do not call `BeginShutdown()`;
   - clear the backend window binding after surface resources are gone;
   - keep EngineRuntime, Sandbox game, and world initialized.
4. On resize/render-target reload, retain current session-preserving behavior and rebind the current surface as required.
5. On final `Exit()`, call the existing idempotent `FinalizeShutdown()` even when Android already unloaded its surface; then clear any remaining binding and release host objects.
6. On Windows `RELOAD_TYPE_ALL`, preserve the existing shutdown/device-reset contract and existing command-line behavior.
7. Emit Android logcat lifecycle records independently of file diagnostics. Each record is one UTF-8 log line with literal prefix `JetEngineLifecycle ` followed by compact schema-1 JSON containing `stage`, `reason`, `outcome`, `sessionGeneration`, `surfaceGeneration`, and `worldId`. Use only the closed vocabulary and canonical initial-load, surface-recreation, and final-shutdown sequences defined in [android-foundation-host-lifecycle.md](./contracts/android-foundation-host-lifecycle.md). Advance `surfaceGeneration` exactly once at successful surface load while retaining session/world identity, so an independent device validator can distinguish a recreated surface from a recreated runtime/world while `JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0`.

**Exit criterion**: Host-side tests prove initialize-once, unload/reload without world recreation, safe pause with no draw, and exactly-once final shutdown. Three clean device install/launch attempts and one background/resume cycle remain healthy.

### 5. Minimal package and runtime staging

1. Copy The Forge's Android packaging scaffold into `Intermediate/Android`, then apply JetEngine-owned `build.gradle` and manifest overlays. Link the app module to the generated top-level CMake graph through `externalNativeBuild.cmake.path`, pin CMake `3.22.1` and NDK `21.4.7075529`, restrict `abiFilters` to `arm64-v8a`, and build only target `ForgeGame`.
2. Configure `compileSdkVersion`, `targetSdkVersion`, and `minSdkVersion` to 31; do not hard-code a Build Tools revision when AGP can select the installed compatible version.
3. Use base application id `com.jetengine.sandbox`, add `.debug` only to the Debug variant, and name the fully qualified upstream Activity `com.forge.unittest.ForgeBaseActivity`. Keep the foundation-compatible internal Java/JNI package unchanged.
4. Define a debuggable Debug variant with application id `com.jetengine.sandbox.debug` and a non-debuggable optimized Release variant with application id `com.jetengine.sandbox`. Both use the standard local Android debug keystore solely so local validation can install them. Production keys, AAB, and store configuration remain out of scope.
5. Before copying packaging or runtime content, resolve and validate that the target is below `Intermediate/Android`, remove the prior generated target, and recreate it. This prevents stale files from satisfying or contaminating the current build.
6. Let Gradle package the CMake-produced `libForgeGame.so` and required shared native runtime for the single ABI; stage only:
   - `libForgeGame.so` and required shared runtime libraries for `arm64-v8a`;
   - The Forge Android GPU configuration as the expected `gpu.data` asset;
   - a JetEngine-owned `PathStatement.txt`;
   - existing Sandbox triangle shader binaries compiled for Android Vulkan;
   - any empty writable/runtime directory declarations required by The Forge path mapping.
7. Do not stage The Forge example source, sample Art, unrelated shaders, automation inputs, screenshots, or ReloadServer.

**Exit criterion**: APK inspection proves API 31 minimum, ARM64 native library presence, upstream Activity declaration, triangle shader assets, and absence of excluded sample/reload content.

### 6. Verification and documentation

1. Add C++ coverage for the new reload reason, engine state transitions, world preservation, idempotent final shutdown, and backend bind/load/unload/clear ordering.
2. Extend architecture checks to reject:
   - Android/The Forge native types outside approved private/backend locations;
   - more than one `DEFINE_APPLICATION_MAIN` ownership site;
   - generated Android artifacts under authored roots;
   - a JetEngine-authored Activity or Java game/engine logic;
   - accidental foundation submodule modification.
3. Add package inspection and device smoke validation. The script may build, inspect, install, clear/collect logcat, launch, background, and resume; visual triangle confirmation remains a documented manual acceptance step rather than unattended screenshot analysis. Device failures use distinct stages for selection, connection/authorization, storage/install, and disconnect.
4. Verify Android 11 and lower are excluded by inspecting the APK's declared minimum SDK 31. A physical Android 11 device is not required.
5. Decode `android.hardware.vulkan.version` when the device reports a usable packed value; reject a known version below 1.1. Treat missing/undecodable feature data as unknown and use named Vulkan renderer initialization/presentation logs as the runtime authority.
6. Run prerequisite/generation tests from a repository copy or fixture root whose path contains both spaces and non-ASCII characters.
7. Run the existing Windows generation, build, architecture tests, and full lifecycle validation in a child environment with Android/JDK/NDK/CMake/Ninja/Gradle variables removed and a sanitized `PATH` or fail-fast sentinels proving those tools are not invoked.
8. Measure SC-001 only after deleting the validated repository-generated `Build/Android`, `Intermediate/Android`, and `Binaries/Android` roots; keep external dependency caches warm and time preflight through final APK creation.
9. Require Debug device lifecycle acceptance to observe the pinned foundation's exact logcat tag/message pair `the-forge-app` / `term window` as evidence of the semantic `APP_CMD_TERM_WINDOW` event, followed by a `SurfaceRecreated` unload/load pair, stable PID/session/world, and a later surface generation. The validator must not search for a literal `APP_CMD_TERM_WINDOW` message that the foundation does not emit. Use a bounded escalation sequence: short Home/resume, longer Home/resume, then foreground Android Settings before returning to Sandbox. If no attempt produces the required markers while the process remains alive, return `Inconclusive`; do not count the device lifecycle criterion as passed. Release package validation instead proves that these JetEngine structured lifecycle and present-diagnostic marker strings are absent.
10. Document prerequisites, exact commands, generated output, logcat markers, common failures, clean regeneration, and the manual three-installation/launch acceptance procedure.

**Exit criterion**: All automated gates pass, the manual device checklist records the triangle for three clean installation/launch attempts and one resume, and Windows validation remains green.

## Dependency and Delivery Order

```text
ADR + lifecycle contract
        │
        ├── ReloadReason semantics + EngineRuntime tests
        │
        └── ForgeBackend late-bound surface contract + tests
                         │
                  JetEngineApp lifecycle
                         │
Android manifest/preflight/CMake generator ── Gradle externalNativeBuild overlay
                         │                    │
                         └──── FSL/staging ──┘
                                      │
                              APK/package checks
                                      │
                           physical-device validation
                                      │
                       Windows regression + documentation
```

The architecture/lifecycle contracts can be implemented independently from build generation until the generated Android application must link and exercise them. Device validation depends on all preceding work. Windows regression is run throughout and again as the final merge gate.

## Requirements Traceability

| Requirement | Design/workstream | Acceptance evidence |
|---|---|---|
| FR-001 | Android manifest, prerequisite verifier, deterministic CMake/Gradle generator, documented Gradle entry | Clean-checkout quickstart produces the stable APK |
| FR-002 | API 31 packaging overlay; ARM64/Vulkan-only target; device capability probe | APK min SDK inspection plus API/ABI/Vulkan device snapshot |
| FR-003 | Generated CMake application target, FSL Vulkan compilation, staging allow-list, Gradle package | APK contains native library, triangle shaders, and minimal runtime content |
| FR-004 | Existing Launcher/FoundationHost source and sole `JetEngineApp` composition | Entry-ownership architecture check and successful production-path launch |
| FR-005 | Exactly-one macro/application rule; no Android app-class source | Architecture source/project scan finds one production entry |
| FR-006 | Generated copy of `ForgeBaseActivity`; fully qualified manifest binding | Package/source scan finds upstream Activity and no JetEngine Activity/Java logic |
| FR-007 | Window-independent device init; bind in `Load`; Android Vulkan surface path | Initial device launch presents existing triangle |
| FR-008 | `SurfaceRecreated`; unload/clear and bind/load ordering; draw guard | Background/resume test with stable process/world and zero invalid-surface errors |
| FR-009 | Stage-tagged build/runtime results and logcat collection | Negative prerequisite/content/device tests and fatal-stage log assertions |
| FR-010 | `VerifyAndroidPrerequisites.ps1` with independent named probes | Defined missing-tool/input matrix returns actionable failures before compile |
| FR-011 | Existing Sandbox sources/shaders; explicit staging allow-list; reload suppression | Project/APK negative inspection finds no example source/Art/ReloadServer |
| FR-012 | Authored/generated root separation; idempotent generator; Git checks | Repeated generation/build leaves zero generated source-control candidates |
| FR-013 | Private FoundationHost + ForgeBackend scalar binding seam | Boundary scan reports no foundation/native Android type leakage |
| FR-014 | Platform-local scripts, compile guards, unchanged Windows entry/reload behavior | Complete Windows validation passes with Android environment absent |
| FR-015 | C++/architecture/package/device tests, build docs, and quickstart | Consolidated automated result plus manual visual checklist |
| FR-016 | ADR-0005 is the first implementation/merge gate | Accepted ADR documents ownership, lifetime, cleanup, threading, and alternatives |
| SC-001 | Preflight + generator + warm-cache Debug build | Timed clean-checkout package build ≤ 10 minutes |
| SC-002 | Clean uninstall/install/launch loop | Three attempts each show triangle ≤ 8 seconds, no crash, one entry |
| SC-003 | Session-preserving Android surface lifecycle | Same process/world resumes visible triangle ≤ 5 seconds, no invalid draw |
| SC-004 | APK API declaration and negative capability/prerequisite probes | Every defined invalid case is named/rejected; min SDK is 31 |
| SC-005 | Minimal package allow-list | Zero example application/source/Art/reload files in APK |
| SC-006 | Architecture boundary and entry checks | Zero boundary leaks; exactly one native application entry |
| SC-007 | Generated-output roots, ignore rules, source-control scan | Zero generated Android artifacts/credentials tracked |
| SC-008 | Additive Android scripts and shared-source regression suite | Full Windows matrix passes without Android prerequisites |

## Risks and Controls

| Risk | Control | Verification |
|---|---|---|
| `IApp::Init()` executes before Android has a native window | Device creation is window-independent; bind only in `Load()` | Unit ordering checks plus first-launch device smoke |
| `APP_CMD_TERM_WINDOW` is mistaken for process shutdown | Map Android full surface unload to `SurfaceRecreated`, reserve final shutdown for `Exit()` | Background/resume lifecycle assertions and preserved world identity |
| A stale `ANativeWindow*` survives surface loss | Backend binding is non-owning, cleared only after unload, and required before every load | Bind/load/unload/clear contract tests |
| Android work leaks The Forge/native types into public engine APIs | Numeric private seam and compile guards confined to allowed paths | Foundation-boundary architecture test |
| Pinned The Forge Android templates target older API defaults | Deterministic JetEngine packaging overlay sets min/target/compile SDK 31 | Manifest inspection from built APK |
| Upstream sample content or ReloadServer enters the package | Explicit staging allow-list and post-build suppression | APK file-list negative assertions and process checks |
| Stale generated packaging/staging hides a missing current input | Validate the exact generated target, remove it, then recreate from the allow-list | Seed a forbidden sentinel before regeneration and prove it is absent afterward |
| Device Vulkan feature metadata is absent or vendor-formatted | Reject only a decoded known version below 1.1; otherwise defer to named runtime initialization | Device probe plus renderer-init/presentation log assertion |
| Android tooling breaks Windows-only contributors | Android scripts are opt-in; Windows scripts do not import Android manifest or probe Android tools | Windows build/test on environment without Android variables |
| Generated CMake source selection drifts from the pinned foundation graph | Derive source lists from pinned upstream project definitions and validate required/excluded files before generation | Generated-graph assertions plus native compile/link |
| CMake options diverge from upstream Android properties | Encode required definitions, include paths, link options, native-app-glue, AGDK libraries, and Vulkan selection as explicit generated target contracts | CMake graph inspection, link success, and APK/native-library checks |
| Manual visual proof is inconsistent | Fixed three-installation/launch and one-resume checklist with logcat markers and time bounds | Recorded validation result in change evidence |

## Acceptance Evidence

The implementation is complete only when the following evidence exists:

1. Accepted ADR-0005 and updated lifecycle/build documentation.
2. Clean architecture and unit/integration tests.
3. Reproducible Debug and Release APKs at `Binaries/Android/arm64-v8a/<Configuration>/JetEngineSandbox.apk`, with Release explicitly limited to local debug-key signing and no store-readiness claim.
4. APK declares minimum SDK 31, includes `arm64-v8a/libForgeGame.so`, the upstream Activity, JetEngine path mapping, and Vulkan triangle shader outputs, while excluding sample Art and ReloadServer.
5. On a qualifying physical device, three consecutive clean Debug uninstall/install/launch attempts show the triangle within 8 seconds with no fatal log; a bounded background/resume sequence must actually observe native-surface recreation, restore the triangle within 5 seconds, retain the same PID/session generation/world id, and advance the surface generation. A run that never observes recreation is `Inconclusive`, not accepted.
6. Release package/native inspection proves that `AndroidVulkanPresentDiagnostics`, the raw-present property string, Swappy wrapper entry points, `JetEngineVulkanPresent`, and `JetEngineLifecycle` are absent.
7. Existing Windows Sandbox and lifecycle validation pass with no Android prerequisites present.
