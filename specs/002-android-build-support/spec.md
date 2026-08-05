# Feature Specification: Android Sandbox Build

**Feature Branch**: `002-android-build-support`

**Created**: 2026-08-03

**Status**: Implementation Closed — Physical Acceptance Pending

**Input**: User description: "Keep the existing JetEngineApp, add Android build support for Android 12 and later, do not introduce a JetEngine-specific Activity subclass, build Sandbox so its triangle renders on Android, and provide both Debug and Release APKs while keeping investigation diagnostics Debug-only."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Build a minimal Android Sandbox package (Priority: P1)

As an engine developer, I can build the existing Sandbox project for Android from the current repository so that I receive one installable development package without changing generated files or replacing the engine entry.

**Why this priority**: Producing a reproducible package with the existing engine composition is the minimum proof that JetEngine can target Android.

**Independent Test**: From a clean checkout with documented prerequisites, run the Android development build and verify that it produces one installable ARM64 Sandbox package containing the native application, triangle shaders, and required project content.

**Acceptance Scenarios**:

1. **Given** a supported build host with all required Android prerequisites, **When** a developer invokes the documented Android development build, **Then** one installable ARM64 Sandbox package is produced without manual edits to generated output.
2. **Given** the Android package has been built, **When** its contents are inspected, **Then** it contains the selected Sandbox application, required native runtime, compiled Android triangle shaders, and only the runtime content needed by the minimal proof.
3. **Given** a required prerequisite is missing or incompatible, **When** the build is requested, **Then** it stops before compilation and identifies the failed prerequisite and a corrective action.

---

### User Story 2 - Launch Sandbox and see the triangle (Priority: P1)

As an engine developer, I can install and launch Sandbox on a supported Android phone or tablet so that the existing JetEngine runtime reaches a visible rendered triangle through the Android production entry.

**Why this priority**: A successful build alone does not prove that the Android host, engine lifecycle, graphics backend, shaders, and project composition work together.

**Independent Test**: Install the development package on a supported physical device, launch it from the application launcher, observe the Sandbox triangle, briefly background and resume the app, and close it without a crash.

**Acceptance Scenarios**:

1. **Given** a compatible device and a newly installed Sandbox package, **When** the user launches it, **Then** one JetEngine runtime session starts and a visible Sandbox triangle is presented.
2. **Given** the Android presentation surface is not ready or is temporarily unavailable, **When** the runtime would otherwise render, **Then** presentation is deferred and no work is submitted against an invalid surface.
3. **Given** a running Sandbox process is backgrounded and then resumed, **When** Android supplies a usable surface again, **Then** the triangle becomes visible again without starting a second engine entry.
4. **Given** the device lacks a required processor, operating-system, or graphics capability, **When** Sandbox starts, **Then** it reports the unsupported capability and exits or remains safely inactive rather than crashing.
5. **Given** a device running Android 11 or earlier, **When** installation is attempted, **Then** the package is rejected as below the declared minimum supported Android version.

---

### User Story 3 - Preserve the existing engine composition (Priority: P2)

As a JetEngine maintainer, I can add Android as another host platform while retaining the current engine-owned application entry and public contracts so that the minimum Android support does not fork game code or leak foundation types.

**Why this priority**: The Android proof must extend the existing engine rather than establish a second application architecture that would diverge from Windows.

**Independent Test**: Validate the Android build graph and public headers, then confirm that the packaged application contains exactly one production native entry and that Sandbox and Framework source remain platform-independent.

**Acceptance Scenarios**:

1. **Given** the current engine-owned application entry, **When** Sandbox is built for Android, **Then** the same entry composes the runtime and project; no second Android-specific engine application class is introduced.
2. **Given** the foundation-provided Android launcher, **When** the package is created, **Then** JetEngine reuses that launcher without adding a JetEngine-specific Java Activity subclass or Java-side game logic.
3. **Given** Sandbox, Framework, and Runtime public headers, **When** architecture validation runs, **Then** they contain no foundation, native graphics, or native Android types.
4. **Given** Android support has been added, **When** the existing Windows validation matrix runs, **Then** all previously supported Windows build and lifecycle behavior still passes without Android prerequisites.

### Edge Cases

- The Android SDK, native toolchain, device bridge, required platform package, or pinned foundation submodule is missing, incompatible, or partially installed.
- The connected device is offline, unauthorized, out of storage, uses an unsupported processor ABI, or disconnects during installation.
- The device accepts installation but does not expose the required Vulkan capability or a working driver.
- Android creates a temporary or zero-sized presentation surface before the first usable surface becomes available.
- The app is backgrounded before its first frame or while the triangle is being presented.
- Required triangle shader output or runtime content is absent even though native compilation succeeded.
- Stale installed packages or staged content could otherwise hide a failure in the current build.
- The repository is located in a path containing spaces or non-ASCII characters.
- Android build inputs accidentally alter Windows source selection, build profiles, or generated-output rules.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The system MUST provide one documented, reproducible Android build entry for the existing Sandbox project from a clean checkout, selecting either `Debug` or `Release`.
- **FR-002**: The initial supported target MUST be a non-VR phone or tablet running Android 12/API level 31 or later with a 64-bit ARM processor and Vulkan 1.1-capable graphics; the package MUST declare Android 12/API level 31 as its minimum installable version.
- **FR-003**: The Android build MUST produce one installable package for the requested `Debug` or `Release` configuration containing the Sandbox native application, compiled Android triangle shaders, and the minimum required project-owned runtime content.
- **FR-004**: The Android target MUST reuse the existing engine-owned application entry, currently `JetEngineApp`, to create and own the runtime session and select Sandbox.
- **FR-005**: The Android target MUST NOT introduce a second Android-specific engine application class or a second production native application entry.
- **FR-006**: The MVP MUST reuse the foundation-provided Android launcher Activity and MUST NOT require a JetEngine-specific Java Activity subclass or Java-side engine/game logic.
- **FR-007**: A successfully installed Sandbox package MUST initialize the Android graphics path, create presentation resources only after a valid Android surface exists, and present the existing Sandbox triangle through the production entry.
- **FR-008**: The runtime MUST avoid update or presentation against an invalid surface and MUST resume visible triangle presentation after a successful surface recreation while the application process remains alive.
- **FR-009**: Startup failure, missing runtime content, shader failure, unsupported device capability, and graphics initialization failure MUST identify the failed stage and MUST NOT proceed into invalid rendering.
- **FR-010**: The build entry MUST validate the required host tools, platform packages, pinned foundation revision, target ABI, and shader prerequisites before compilation and MUST provide an actionable message for each failed check.
- **FR-011**: The package MUST use the existing JetEngine Sandbox source and authored triangle shaders and MUST NOT depend on a graphics-foundation example application, example source file, sample Art bundle, reload server, or unrelated example asset.
- **FR-012**: All generated Android projects, packages, native libraries, intermediate files, compiled shaders, and staged content MUST remain reproducible, disposable, ignored, and separate from authored source-content locations.
- **FR-013**: Direct foundation integration MUST remain confined to the approved private application-host and graphics-backend boundaries; Project, Framework, and Runtime public contracts MUST remain free of foundation and native Android types.
- **FR-014**: Existing Windows build profiles, generated-output policy, lifecycle behavior, tests, and documented workflows MUST remain supported and MUST NOT require Android prerequisites.
- **FR-015**: The feature MUST provide repeatable instructions and proportional verification for Android build, package installation, launch, visible triangle presentation, basic surface loss/recovery, architecture boundaries, generated output, and Windows regression.
- **FR-016**: Android application-entry ownership, surface lifetime, failure cleanup, and thread-affinity rules MUST be documented in an accepted architecture decision before implementation is merged.
- **FR-017**: Android `Release` MUST be optimized, non-debuggable, and free of JetEngine investigation-only Vulkan present instrumentation, raw-present debug properties, Swappy link wrappers, structured lifecycle debug records, thread validation, runtime diagnostic capture, and automation code paths.
- **FR-018**: Both APK configurations MAY use the local Android debug keystore so they are installable for development validation, but production signing credentials, AAB generation, Play Store publication, and any representation of this Release APK as store-ready MUST remain outside scope.

### Key Entities

- **Android build target**: The Sandbox project, supported Android platform range, ARM64 ABI, graphics capability, and selected Debug or Release build configuration.
- **Sandbox application package**: The installable output containing the native JetEngine application, Sandbox selection, triangle shaders, and minimum staged project content.
- **Runtime session**: One engine-owned lifetime inside the Android process, created by the existing application entry and ending when the host completes shutdown or the process terminates.
- **Presentation surface**: The Android-provided render destination that may become available, disappear, and be recreated independently of native process startup.

### Scope Boundaries

- Included: Android 12+ Debug and locally signed Release APK builds, ARM64 packaging, prerequisite validation, Debug installation on a qualifying physical device, reuse of the existing `JetEngineApp`, reuse of the foundation-provided Android launcher Activity, Vulkan surface creation, Sandbox triangle rendering, one basic background/resume check, Debug-only investigation diagnostics, documentation, architecture checks, generated-output checks, and Windows regression protection.
- Excluded: Android 11 and earlier, Automation profile parity, unattended visual capture, failure injection, a JetEngine-specific Java Activity subclass, Java-side engine or gameplay code, foundation example applications or Art assets, custom package/JNI namespace migration, production signing, Google Play publication, Android App Bundles, 32-bit or x86 targets, emulator support as an acceptance target, Quest or other VR targets, touch/gamepad gameplay, editor deployment, hot reload, asset cooking, and projects other than Sandbox.

### Dependencies

- The pinned graphics foundation must provide the Android launcher, native lifecycle host, ARM64 platform support, Vulkan renderer, shader path, and development packaging baseline used by the MVP.
- A supported physical Android device and a Windows build host with the documented Android prerequisites are required for end-to-end validation.
- An accepted ADR must extend or supersede the Windows-only scope of ADR-0004 before Android host behavior is merged.
- Existing engine lifecycle, graphics, Sandbox, architecture-boundary, and generated-output contracts remain authoritative unless explicitly superseded through project governance.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On a clean checkout with prerequisites installed and dependency caches warm, a developer can produce the installable Android development package in no more than 10 minutes without editing generated files.
- **SC-002**: Three consecutive clean installations and launches on the reference device each display the Sandbox triangle within 8 seconds of launch and complete without a crash or a second engine entry.
- **SC-003**: One background/foreground cycle after the triangle is visible resumes visible presentation within 5 seconds with zero invalid-surface presentation errors and without restarting the application process.
- **SC-004**: 100% of the defined missing-prerequisite and unsupported-device checks identify the failed prerequisite or capability and prevent invalid rendering; installation attempts on Android 11 or earlier are rejected by the package's declared minimum version.
- **SC-005**: Package-content validation finds zero graphics-foundation example applications, example source, sample Art assets, or reload-server files in the generated Sandbox package.
- **SC-006**: Architecture validation reports zero foundation or native Android types outside the approved private integration boundaries and exactly one production native application entry.
- **SC-007**: Generated-output validation reports zero Android packages, binaries, intermediates, compiled shaders, staged content, or credentials tracked by source control after the validation flow.
- **SC-008**: The complete existing Windows validation matrix passes after the minimal Android target is added, and Windows-only contributors can build without installing Android prerequisites.
- **SC-009**: Configuration-aware package validation passes for both stable APK paths, proves the Debug APK contains the required investigation markers, and proves the Release APK contains none of the JetEngine Vulkan present/lifecycle debug marker strings or linker-wrapped diagnostic entry points.

## Assumptions

- “No Activity inheritance yet” means JetEngine will not add its own Java Activity subclass. The MVP still uses the foundation's existing `ForgeBaseActivity`, which itself derives from Android `NativeActivity`, because that is the launcher supplied by the pinned foundation.
- `JetEngineApp` remains the sole engine-owned application composition and continues to invoke the selected foundation's platform-specific native entry through its existing application-entry declaration.
- The Android build supports Debug plus an optimized locally installable Release APK. The Release APK uses only local debug-key signing for validation and is not a production/store artifact; Automation, AAB/store delivery, and production signing remain deferred.
- Android 12/API level 31 is both the minimum supported version and the minimum installable package version; the foundation's lower default installation floor must not remain effective in the generated Sandbox package.
- The existing foundation-compatible Java/JNI namespace may remain an internal packaging detail for the MVP; namespace migration and a JetEngine-owned Activity are deferred together.
- The supported build host remains Windows 10 or Windows 11 because the repository's current development workflow is Windows-first.
- A physical reference device is used because emulator and x86 support are outside scope.
- The current Sandbox triangle, engine lifecycle, game World, and public graphics contracts are sufficient proof of initial Android support.
- Android surface loss while the process remains alive is treated as temporary presentation unavailability; operating-system process termination starts a new runtime session on the next launch.
- Android support stages only JetEngine-owned runtime content and shaders and does not consume the graphics foundation's sample Art bundle.
