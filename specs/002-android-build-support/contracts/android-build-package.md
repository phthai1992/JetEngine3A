# Contract: Android Build and Package

## Purpose

This contract defines the authored Android build entry points, supported toolchain/target, generated build graph, package contents, diagnostics, and validation handoff for the minimal Sandbox APK.

## Supported matrix

| Dimension | Supported value |
|---|---|
| Host OS | Windows |
| Android build entry | Foundation-pinned Gradle wrapper 7.4 / Android Gradle Plugin 7.3.0 |
| Native build system | AGP `externalNativeBuild` + SDK CMake `3.22.1` + bundled Ninja + NDK r21e |
| JetEngine language mode | C++17 |
| Foundation Android toolchain | Pinned The Forge settings, NDK r21e (`21.4.7075529`) |
| Java | JDK 17 |
| Android SDK | Platform/build tools 31 and platform tools installed |
| Configuration | `Debug`, `Release` |
| Native target | CMake shared target `ForgeGame`, ABI `arm64-v8a` |
| Device OS | Android API 31 or newer |
| ABI | `arm64-v8a` |
| Graphics API | Vulkan 1.1 or newer |
| Package form | Installable local-validation APK; Release is not production/store-ready |

Any Profile, Automation, x86/x64 emulator, 32-bit ARM, OpenGL ES, AAB, Play Store, or production-signing target is outside this contract. Release uses the standard local Android debug keystore only so the optimized APK can be installed during development validation.

## Authored entry points

### Prerequisite verification

```powershell
.\Scripts\Build\Android\VerifyAndroidPrerequisites.ps1
```

The verifier MUST be read-only and MUST complete before generation/build mutation. It MUST check and report independently:

1. repository root and required authored sources;
2. checked-out The Forge submodule at exact pinned commit;
3. JDK 17 availability and selected Java path;
4. Android SDK root and installed platform/build tools 31;
5. `adb`, `aapt`, and platform tools;
6. NDK `21.4.7075529` at the selected SDK path;
7. SDK CMake `3.22.1` and its bundled Ninja;
8. pinned foundation Android OS/Renderer/Ozz project definitions, packaging scaffold, native-app-glue, required prebuilt AGDK libraries, and Gradle wrapper;
9. FSL tooling and existing triangle shader inputs;
10. absence of any requirement for Visual Studio, MSBuild, or AGDE.

The positive verifier suite MUST also run from a fixture/repository path containing both spaces and non-ASCII characters. Path normalization, process invocation, and generated project values MUST preserve that path without lossy conversion or unsafe string evaluation.

A missing item MUST produce a non-zero exit code and a named diagnostic containing: prerequisite name, expected version/path, observed state, and remediation. It MUST NOT partially generate the CMake or Gradle workspace.

The verifier MUST NOT require a connected Android device merely to build/package.

### Generation

```powershell
.\Scripts\Build\Android\GenerateJetEngineAndroidProject.ps1
```

Generation MUST:

- consume `JetEngineAndroidBuild.psd1` as the source of target metadata;
- invoke the prerequisite verifier unless an explicit, documented internal validation result is passed;
- generate exactly one top-level `Build/Android/CMakeLists.txt` and deterministic included fragments beneath `Build/Android/generated`;
- encode generated Ninja job pools of four compile jobs and one link job so clean native builds have bounded host resource use;
- generate/copy packaging inputs beneath `Intermediate/Android`;
- derive source selection and required build settings from pinned foundation Android OS, Renderer, and Ozz project definitions without editing the submodule;
- emit foundation and JetEngine CMake targets in declared dependency order;
- select only `Debug` or `Release`, target `ForgeGame`, and ABI `arm64-v8a`;
- select FSL `ANDROID_VULKAN` for the Sandbox triangle;
- configure the generated Gradle module with `externalNativeBuild.cmake.path`, CMake `3.22.1`, NDK `21.4.7075529`, and no ReloadServer task;
- be idempotent for identical inputs.

Generation MUST NOT write authored project files beneath `Engine`, `Projects`, `Docs`, or the foundation submodule.

For two-run determinism validation, “material fingerprint” means SHA-256 over normalized UTF-8 text for generated `CMakeLists.txt`, `.cmake`, Gradle, manifest, copied `ForgeBaseActivity.java`, and `PathStatement.txt` files, followed by sorted repository-relative file lists for packaging, staging, and shader trees. Normalize CRLF/LF and replace the resolved repository-root prefix with a stable token. Exclude timestamps, logs, `.cxx`, Gradle caches, compiled native libraries, APKs, and other tool-owned metadata. The two fingerprints MUST match.

### Build

The supported native/package build is:

```powershell
.\Scripts\Build\Android\BuildJetEngineAndroid.ps1
```

The wrapper MUST accept `-Configuration Debug|Release` (default Debug), reject all other values before generated-output mutation, and run preflight, deterministic generation, FSL Android Vulkan shader compilation, staging, and the matching generated Gradle wrapper task. Android Gradle Plugin MUST invoke SDK CMake/Ninja through `externalNativeBuild`, compile only `ForgeGame` for `arm64-v8a`, package the result, and copy the final APK to the configuration-specific stable handoff path. Visual Studio, MSBuild, and AGDE MUST NOT be invoked.

## Build graph contract

The generated CMake graph MUST define dependency-ordered static targets for foundation Ozz Base/Animation, Android OS, Vulkan Renderer, JetEngine Core, GameFramework, EngineRuntime, ForgeBackend, and Sandbox, plus one shared target named `ForgeGame` containing Launcher/FoundationHost with the existing `JetEngineApp` entry owner. It MUST:

- derive foundation source selection from the pinned upstream project definitions and fail if required definitions/inputs are absent;
- include `android_native_app_glue.c` and retain `ANativeActivity_onCreate` with the required link option;
- link the required Android, log, atomic, EGL/GLES, Vulkan, C++ shared runtime, and pinned prebuilt AGDK libraries selected by the foundation path;
- carry required include paths, compile definitions/options, generated Android foundation configuration, and inter-target dependencies explicitly;
- expose only target `ForgeGame` to Gradle `externalNativeBuild`;
- exclude Windows-only sources/libraries including `FoundationGuidCompatibility.cpp`, all example applications/Art, automation, and ReloadServer;
- remain entirely generated under `Build/Android` and never write into the foundation submodule.

## Native compile definitions and instrumentation isolation

The Android Debug application and compatible JetEngine modules MUST define/select:

- Android and ARM64 platform identifiers expected by the pinned foundation;
- Vulkan renderer selection;
- `JETENGINE_DEBUG` (or the existing Debug equivalent);
- thread validation enabled;
- file-based runtime diagnostics disabled for this MVP;
- automation disabled.

The exact macro spelling must follow current module conventions. No Android macro may leak into the Windows project configuration.

Android Release application and compatible JetEngine modules MUST define/select the following whether CMake reports `Release` directly or the pinned AGP 7.3 Release mapping `RelWithDebInfo`:

- `JETENGINE_RELEASE` and `NDEBUG` (or the existing Release equivalents);
- thread validation disabled;
- runtime diagnostics disabled;
- automation disabled;
- no `AndroidVulkanPresentDiagnostics.cpp` target source;
- no `--wrap=SwappyVk_queuePresent` or `--wrap=SwappyVk_setQueueFamilyIndex` link option;
- no compiled `debug.jetengine.present_mode`, `JetEngineVulkanPresent`, or `JetEngineLifecycle` marker string.

The Debug diagnostic source and wrapper options MUST be selected by an explicit configuration condition in generated CMake. Runtime-only disablement is insufficient for Release.

## Gradle/package overlay contract

JetEngine MUST copy the foundation packaging scaffold into the generated intermediate root, then apply authored overlays with these values:

| Setting | Required value |
|---|---|
| `compileSdkVersion` | 31 |
| `targetSdkVersion` | 31 |
| `minSdkVersion` | 31 |
| Base `applicationId` | `com.jetengine.sandbox` |
| Debug id suffix | `.debug` |
| Launcher Activity | `com.forge.unittest.ForgeBaseActivity` |
| Activity exported | `true` |
| Native library metadata | `ForgeGame` |
| ABI filters | `arm64-v8a` only |
| NDK version | `21.4.7075529` |
| CMake version | `3.22.1` |
| CMake path | generated `Build/Android/CMakeLists.txt` |
| externalNativeBuild target | `ForgeGame` only |
| Paddleboat Java bridge | `androidx.games:games-controller:2.0.1` |
| Prefab | disabled; native AGDK libraries come only from generated CMake |
| Signing | standard local Android debug-key signing for Debug and Release validation; never production signing |
| Native library source root | generated/staged JNI libs directory |
| Asset source root | generated/staged assets directory |

The overlay SHOULD omit a hard-coded Android Build Tools revision and allow the pinned AGP to select a compatible installed version for SDK 31.

The manifest MUST include only permissions proven necessary for the minimal native app. Permissions used solely by example automation or ReloadServer, and cleartext-traffic enablement used only for those features, MUST be absent.

## Activity and native entry contract

- The packaged Java class is the unmodified foundation `ForgeBaseActivity` generated from the pinned foundation input.
- JetEngine MUST NOT add a Java/Kotlin Activity subclass.
- The Java class package remains `com.forge.unittest` for pinned JNI compatibility.
- The APK DEX contains `com.google.android.games.paddleboat.GameControllerManager`,
  supplied by `androidx.games:games-controller:2.0.1`, because the pinned native
  input path initializes Paddleboat during startup.
- Gradle Prefab remains disabled so that dependency contributes its Java bridge
  without importing a second native/static-STL graph; generated CMake remains
  the sole owner of native AGDK selection and linking.
- The Debug installed app identity is `com.jetengine.sandbox.debug`; Release is `com.jetengine.sandbox`.
- The launcher component used by `adb am start` is `<configuration-application-id>/com.forge.unittest.ForgeBaseActivity`.
- Native entry ownership remains the existing `JetEngineApp` macro source.

## Staging allow-list

`StageAndroidRuntime.ps1` MUST resolve the intended target to an absolute path, prove it is below `Intermediate/Android`, remove the previous generated target, recreate it, and then stage:

1. CMake/Gradle-produced `arm64-v8a/libForgeGame.so`;
2. required C++/foundation shared runtime libraries for the same ABI;
3. Android GPU capability/configuration data under the name/path expected by The Forge;
4. a JetEngine-owned `PathStatement.txt` based on the existing runtime resource mapping;
5. non-empty Android Vulkan binaries for the Sandbox triangle;
6. only other files demonstrated as required for native startup/rendering.

The stage MUST NOT contain:

- The Forge example application source/resources;
- The Forge sample Art directory;
- unrelated example shaders;
- reload server executable/configuration;
- automation scripts/data;
- pre-recorded captures or screenshots;
- production keys or secrets;
- native libraries for an unsupported ABI.

The staging script MUST validate its resolved target is within `Intermediate/Android` before replacing generated content.

The packaging generator MUST apply the same validated clean-recreate rule to its generated packaging target. Validation MUST seed a stale forbidden sentinel before regeneration and prove that neither the sentinel nor any prior package-only file survives.

## Output contract

The successful build MUST copy the final APK to:

```text
Binaries/Android/arm64-v8a/<Configuration>/JetEngineSandbox.apk
```

The path is the stable user/validation handoff and MUST not depend on an internal Gradle version-specific directory. Optional symbols/logs MAY be copied beside it under a generated subdirectory but are not part of the install contract.

The APK MUST pass these positive assertions:

- readable ZIP/APK;
- min SDK 31 and target SDK 31;
- launcher Activity resolves to the fully qualified foundation Activity;
- `lib/arm64-v8a/libForgeGame.so` present;
- required runtime shared libraries present;
- GPU data and JetEngine path statement present;
- compiled triangle shader asset subtree present and non-empty.
- Paddleboat `GameControllerManager` present in APK DEX;
- runtime shader names match the case emitted by the authored FSL shader list.

It MUST pass these negative assertions:

- no unsupported ABI directory;
- no sample Art/application bundle;
- no ReloadServer artifact;
- no production signing material;
- no JetEngine-authored Java/Kotlin Activity.
- Release contains no JetEngine Vulkan present/lifecycle investigation markers or wrapped Swappy diagnostic entry points; Debug contains the expected marker evidence.

## Install/launch contract

Given one selected authorized device meeting the capability contract, the existing lifecycle acceptance uses the Debug package because its structured evidence is intentionally unavailable in Release:

```powershell
adb -s <serial> install -r .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk
adb -s <serial> shell am force-stop com.jetengine.sandbox.debug
adb -s <serial> shell am start -W `
  -n com.jetengine.sandbox.debug/com.forge.unittest.ForgeBaseActivity
```

The validation script MUST require explicit selection when more than one device is available. It MUST reject an offline/unauthorized target, API below 31, missing `arm64-v8a`, or a decoded known Vulkan version below 1.1 before launch. It MUST decode the packed `android.hardware.vulkan.version` feature when present. An absent or undecodable Vulkan feature value is `Unknown`, not an automatic rejection; in that case named renderer-initialization and first-presentation logs are authoritative. Device selection, connection/authorization, storage/install failure, and disconnect MUST have distinct diagnostic stages.

## Diagnostics contract

Scripts MUST fail fast with a non-zero exit code and a stage-tagged message. Recommended stage names:

- `Prerequisite.Repository`
- `Prerequisite.FoundationCommit`
- `Prerequisite.Java`
- `Prerequisite.AndroidSdk`
- `Prerequisite.Ndk`
- `Prerequisite.CMake`
- `Prerequisite.Ninja`
- `Prerequisite.FSL`
- `Generate.CMake`
- `Generate.Gradle`
- `Generate.Packaging`
- `Build.ExternalNativeBuild`
- `Build.Shaders`
- `Stage.Runtime`
- `Package.Gradle`
- `Package.Inspect`
- `Device.Capability`
- `Device.Install`
- `Device.Launch`
- `Device.Resume`

Runtime failures MUST be visible in logcat with an engine/foundation stage and message. The validation script MUST preserve or print the relevant log slice on failure.

The structured `JetEngineLifecycle ` records, `JetEngineVulkanPresent` records, raw-present system-property behavior, and associated queue/present logging are Debug-only. Release may retain upstream/platform fatal logging needed for basic failure reporting, but MUST NOT contain or emit JetEngine's investigation-only structured records.

## Generated-output and source-control contract

- `Scripts/Build/Android/**` and relevant documentation/tests are authored and tracked.
- `Build/Android/**`, `Intermediate/Android/**`, and `Binaries/Android/**` are generated and ignored.
- `.gitignore` MUST explicitly retain authored Android build scripts if existing broad build ignores would hide them.
- A clean generation/build MUST not dirty the foundation submodule or add generated CMake/Gradle/APK files to Git status.
- No Android `.sln`, `.vcxproj`, or `.filters` file may be emitted by the new generator.

## Windows isolation contract

- Windows generation/build scripts MUST not import `JetEngineAndroidBuild.psd1`.
- Windows build MUST not require `JAVA_HOME`, Android SDK/NDK/CMake/Ninja paths, Gradle, or `adb`.
- Shared source changes MUST preserve existing Windows configuration, D3D12 path, entry ownership, and full lifecycle validation.
- Android prerequisite failure is not a Windows build failure.
- The Windows-isolation test MUST remove Android/JDK/NDK/CMake/Ninja/Gradle environment variables and sanitize `PATH` (or inject fail-fast sentinels) so the test fails if the Windows workflow invokes Java, Gradle, CMake, Ninja, adb, SDK, or NDK tooling that happens to be installed globally.

## Acceptance tests

1. Prerequisite verifier identifies every required tool/input and gives actionable failure output.
2. Generation twice from the same inputs is materially deterministic, removes a seeded stale sentinel, and leaves the foundation submodule clean.
3. Debug and Release builds emit their stable APK paths.
4. Configuration-aware APK inspection passes all presence/absence/API/ABI/Activity/identity assertions and diagnostic presence in Debug/absence in Release.
5. Device validation installs and launches on API 31+ ARM64 Vulkan 1.1 hardware.
6. Three consecutive clean uninstall/install/launch attempts show the existing triangle within 8 seconds.
7. One background/resume cycle keeps the same process alive, shows the triangle again within 5 seconds, and produces no fatal lifecycle log.
8. Existing Windows build and lifecycle suite pass with Android tool environment removed/unset.
9. From empty repository-generated Android roots and warm external dependency caches, preflight through final APK creation completes within 10 minutes on the recorded reference host.
