# Quickstart: Build and Validate Minimal Android Sandbox

## Purpose

This guide is the implemented contributor workflow. It builds the existing Sandbox as Android Debug and Release APKs, uses the Debug APK on one Android 12+ ARM64 Vulkan device for structured lifecycle verification, and confirms that the existing Windows path still works.

Normative details are defined by the [Android build/package contract](./contracts/android-build-package.md), [Android host lifecycle contract](./contracts/android-foundation-host-lifecycle.md), [Forge surface-binding contract](./contracts/forge-surface-binding.md), and [feature data model](./data-model.md). This guide focuses on commands and observable outcomes.

## Supported target

- Physical non-VR phone or tablet
- Android 12/API 31 or newer
- `arm64-v8a`
- Vulkan 1.1 or newer
- Debug/development and optimized non-debuggable Release APKs
- Existing Sandbox triangle

Emulator acceptance, Android 11 or older, AAB/Play Store/production signing, VR, input feature parity, automation configuration parity, and custom Activities are outside this workflow. Both APKs use the standard local Android debug key for installability; Release is not store-ready.

## 1. Prepare the build host

Install the toolchain compatible with the pinned The Forge submodule:

1. JDK 17.
2. Android SDK platform 31, build tools, and platform tools (`adb`/`aapt`).
3. Android NDK r21e, revision `21.4.7075529`.
4. Android SDK CMake `3.22.1` and its bundled Ninja.
5. PowerShell 5.1 or newer.
6. Git with submodule support.

The Android generator will use the Gradle wrapper and Android Gradle Plugin from the pinned foundation; do not install a repository-global Gradle version.

Set the standard SDK/JDK variables if the tools did not configure them automatically. Example only—use the actual installed locations:

```powershell
$env:JAVA_HOME = 'C:\Program Files\Java\jdk-17'
$env:ANDROID_SDK_ROOT = 'C:\Users\<user>\AppData\Local\Android\Sdk'
```

Do not add these requirements to the Windows-only workflow.

## 2. Check out the pinned foundation

From the repository root:

```powershell
git submodule update --init --recursive Engine/Foundation/TheForge
git -C Engine/Foundation/TheForge rev-parse HEAD
```

Expected foundation commit:

```text
7443530ef7e888771f307de74b7872becfd64450
```

If the value differs, stop and restore/update the submodule through normal Git submodule workflow. Do not patch foundation Android files in place.

## 3. Verify Android prerequisites

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\VerifyAndroidPrerequisites.ps1 `
  -RepositoryRoot (Get-Location).Path
```

Expected result: a successful summary naming JDK 17, SDK platform/build tools 31, NDK r21e compiler/runtime, SDK CMake `3.22.1`, bundled Ninja, `adb`/`aapt`, foundation Android inputs, and FSL embedded runtime/triangle inputs. Visual Studio and AGDE are deliberately not prerequisites.

This command does not require a connected device. A failure should identify the exact missing prerequisite, observed path/version, and remediation before generating anything.

The integration suite also runs the verifier from a fixture/repository path containing both spaces and non-ASCII characters. Do not consider prerequisite handling complete if it is only proven under an ASCII path.

## 4. Generate the Android CMake/Gradle project

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\GenerateJetEngineAndroidProject.ps1 `
  -RepositoryRoot (Get-Location).Path
```

Expected generated roots:

```text
Build/Android/CMakeLists.txt
Build/Android/generated/
Intermediate/Android/Packaging/
Intermediate/Android/CompiledShaders/
Intermediate/Android/Staging/
```

Run generation a second time when validating determinism:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-generated-output.ps1
git status --short --untracked-files=all
```

Expected Git behavior:

- no generated `CMakeLists.txt`, `.cmake`, Gradle workspace, shader binary, native library, or APK appears as an authored change;
- no Android `.sln` or `.vcxproj` is generated;
- the The Forge submodule is clean;
- re-running generation does not modify authored source.

The generated-output test seeds a forbidden stale file beneath the validated Android intermediate target before regeneration. A successful regeneration clean-recreates that target, removes the sentinel, produces the same material fingerprint on both runs, and leaves the foundation submodule clean. The fingerprint hashes normalized UTF-8 generated CMake/Gradle/manifest/Activity/path-statement text and sorted repository-relative packaging/staging/shader file lists; timestamps, logs, `.cxx`, Gradle caches, native binaries, APKs, and tool metadata are excluded.

## 5. Build Debug and Release APKs

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\BuildJetEngineAndroid.ps1 `
  -RepositoryRoot (Get-Location).Path `
  -Configuration Debug

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\BuildJetEngineAndroid.ps1 `
  -RepositoryRoot (Get-Location).Path `
  -Configuration Release
```

The build wrapper runs prerequisite verification, deterministic generation, Android Vulkan shader compilation, runtime staging, and the matching Gradle task. Android Gradle Plugin invokes SDK CMake/Ninja through `externalNativeBuild`, builds only `ForgeGame` for `arm64-v8a`, packages the APK, and copies it to the configuration handoff path. The pinned AGP maps Gradle Release to CMake `RelWithDebInfo`; the generated graph applies JetEngine Release definitions, Gradle keeps the APK non-debuggable and strips symbols, and Ninja remains bounded to four compile jobs and one link job.

Expected final artifact:

```text
Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk
Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk
```

Debug alone compiles the Vulkan present instrumentation, raw-present property,
Swappy wrappers, queue logging, and `JetEngineLifecycle` structured records.
Release excludes those sources/options/marker strings at compile/link time.

The Gradle wrapper may populate its normal user cache. The repository-local CMake graph, `.cxx` directory, packaging tree, shader outputs, staging files, libraries, and APK remain generated output.

For the 10-minute acceptance measurement, begin with only `Build/Android`, `Intermediate/Android`, and `Binaries/Android` removed after their absolute paths have been validated as repository-generated targets. Keep external Gradle/SDK/dependency caches warm, start the timer before prerequisite verification, and stop it only when the final APK reaches the stable path. An incremental CMake/Gradle timing is not valid SC-001 evidence.

## 6. Inspect the APK before installing

Set convenient local variables:

```powershell
$apk = (Resolve-Path '.\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk').Path
$releaseApk = (Resolve-Path '.\Binaries\Android\arm64-v8a\Release\JetEngineSandbox.apk').Path
```

Use Android SDK `aapt` (or the implementation's package-inspection helper) to confirm API and package metadata:

```powershell
$buildToolsRoot = Join-Path $env:ANDROID_SDK_ROOT 'build-tools'
$aapt = Get-ChildItem -Path $buildToolsRoot -Filter 'aapt.exe' -Recurse |
  Sort-Object FullName -Descending |
  Select-Object -First 1 -ExpandProperty FullName
if (-not $aapt) { throw 'aapt.exe was not found under Android SDK build-tools.' }

& $aapt dump badging $apk
& $aapt dump xmltree $apk AndroidManifest.xml
```

Required observations:

- Debug package/application id: `com.jetengine.sandbox.debug`;
- Release package/application id: `com.jetengine.sandbox` and no `application-debuggable` marker;
- minimum SDK: `31`;
- target SDK: `31`;
- launcher Activity: `com.forge.unittest.ForgeBaseActivity`;
- native ABI: `arm64-v8a`.

List the APK as a ZIP to inspect staged content:

```powershell
$jar = Join-Path $env:JAVA_HOME 'bin\jar.exe'
& $jar tf $apk
```

Required content:

- `lib/arm64-v8a/libForgeGame.so`;
- any required runtime shared libraries for `arm64-v8a`;
- the JetEngine path statement asset;
- Android GPU data;
- non-empty compiled shader assets for the Sandbox triangle.
- `GameControllerManager` from `androidx.games:games-controller:2.0.1` in APK DEX.

The path statement must mount packaged shader/GPU reads as `bundled` assets
and keep the pipeline-cache mount external/writable.

Forbidden content:

- any x86, x86_64, or armeabi-v7a native subtree;
- The Forge example `Art` tree;
- unrelated example application/shader bundles;
- ReloadServer artifacts;
- automation bundles or production signing material.

Run the implemented package inspector for the authoritative positive and negative assertions:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Debug `
  -ApkPath $apk

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Release `
  -ApkPath $releaseApk
```

It also proves exactly one existing `JetEngineApp` entry, no JetEngine-authored
Java/Kotlin Activity or Android application class, an unmodified generated
upstream Activity copy, the Paddleboat Java bridge required by its native input
initialization, exact-case runtime/FSL shader names, and no example source
inclusion. Configuration-aware native inspection requires all Debug diagnostic
markers and rejects every one from Release. Prefab stays disabled so generated
CMake remains the only native AGDK link owner. The manual commands above remain
useful for inspecting the underlying evidence.

The same check is available through the package-only orchestrator mode, which
never enumerates or requires a device:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\run-android-sandbox-validation.ps1 `
  -Mode PackageOnly `
  -ApkPath $apk
```

## 7. Connect and qualify one physical device

Enable Developer Options and USB debugging on the device, then:

```powershell
adb devices -l
```

Choose one serial in `device` state. If more than one is attached, always pass `-s`:

```powershell
$deviceSerial = '<authorized-device-serial>'
adb -s $deviceSerial shell getprop ro.build.version.sdk
adb -s $deviceSerial shell getprop ro.product.cpu.abilist
adb -s $deviceSerial shell getprop ro.product.model
adb -s $deviceSerial shell pm list features | Select-String 'vulkan'
```

Required device facts:

- API value is at least 31;
- ABI list contains `arm64-v8a`;
- Vulkan feature/runtime reports Vulkan 1.1 or newer.

Decode the packed `android.hardware.vulkan.version` value when present. Reject a decoded known version below 1.1. If the feature is absent or undecodable, record Vulkan capability as `Unknown` rather than rejecting it; renderer initialization and the first-presentation log become the runtime authority.

Device validation reports selection, connection/authorization, storage/install, and disconnect failures as separate stages. Do not collapse offline, unauthorized, ambiguous multi-device, out-of-storage, and mid-install disconnect cases into one generic install error.

## 8. Install and launch

```powershell
adb -s $deviceSerial install -r $apk
if ($LASTEXITCODE -ne 0) { throw 'APK install failed.' }

adb -s $deviceSerial logcat -c
adb -s $deviceSerial shell am force-stop com.jetengine.sandbox.debug
adb -s $deviceSerial shell am start -W `
  -n com.jetengine.sandbox.debug/com.forge.unittest.ForgeBaseActivity
```

Expected result within 8 seconds:

- application opens in its configured landscape/immersive presentation;
- the existing Sandbox triangle is visible and stable;
- there is no crash dialog or black-screen fatal loop.

Collect the relevant logs:

```powershell
adb -s $deviceSerial logcat -d |
  Select-String 'JetEngine|The-Forge|ForgeGame|Vulkan|SurfaceRecreated|FATAL|AndroidRuntime'
```

Expected Debug lifecycle evidence includes initialization, surface bind/load, and first presentation. Every Debug machine-readable lifecycle message begins with the exact prefix `JetEngineLifecycle ` followed by compact single-line JSON containing `schema:1`, `stage`, `reason`, `outcome`, `sessionGeneration`, `surfaceGeneration`, and `worldId`, even though file diagnostics are disabled. Schema 1 accepts only the stage/reason/outcome values defined in `contracts/android-foundation-host-lifecycle.md`; an unknown value is a validation failure. Initial launch must show `session.init → surface.bind → surface.load → presentation.first` successes. Surface recreation must show `surface.unload → surface.clear → surface.bind → surface.load → presentation.first` successes with reason `SurfaceRecreated`, stable session/world values, and exactly one surface-generation advance at successful load. There must be no JetEngine fatal stage, Android runtime crash, null-window load, or Vulkan initialization failure. Release intentionally emits none of these JetEngine structured debug records.

## 9. Validate three clean installations and launches

Repeat this sequence three times:

```powershell
adb -s $deviceSerial uninstall com.jetengine.sandbox.debug | Out-Null
adb -s $deviceSerial install $apk
if ($LASTEXITCODE -ne 0) { throw 'Clean APK install failed.' }

adb -s $deviceSerial logcat -c
adb -s $deviceSerial shell am start -W `
  -n com.jetengine.sandbox.debug/com.forge.unittest.ForgeBaseActivity
```

For each attempt, record:

| Attempt | Triangle visible ≤ 8 s | No fatal log | Result |
|---|---|---|---|
| 1 | ☐ | ☐ | ☐ |
| 2 | ☐ | ☐ | ☐ |
| 3 | ☐ | ☐ | ☐ |

This manual visual observation is the required substitute for unattended screenshot/pixel automation in the MVP.

## 10. Validate background and resume

With the triangle visible, capture the process id and then background/resume:

```powershell
$appPidBefore = (adb -s $deviceSerial shell pidof com.jetengine.sandbox.debug).Trim()
if (-not $appPidBefore) { throw 'Sandbox process was not running before background.' }

adb -s $deviceSerial shell input keyevent KEYCODE_HOME
Start-Sleep -Seconds 2
adb -s $deviceSerial shell am start -W `
  -n com.jetengine.sandbox.debug/com.forge.unittest.ForgeBaseActivity

$appPidAfter = (adb -s $deviceSerial shell pidof com.jetengine.sandbox.debug).Trim()
if ($appPidAfter -ne $appPidBefore) {
  throw "Sandbox process changed across resume: $appPidBefore -> $appPidAfter"
}
```

Expected result within 5 seconds after resume:

- triangle becomes visible again;
- the process id, `sessionGeneration`, and `worldId` are unchanged and the runtime session remains healthy;
- `surfaceGeneration` advances when an actual surface recreation occurs;
- if Android destroyed/recreated the native window, logs show `SurfaceRecreated` unload/load ordering;
- logs do not show `BeginShutdown` during temporary surface loss;
- runtime/world diagnostic identity remains unchanged across the cycle;
- no draw occurs while the surface is absent.

Collect the lifecycle slice:

```powershell
adb -s $deviceSerial logcat -d |
  Select-String 'the-forge-app|term window|JetEngine|Surface|Reload|Shutdown|AndroidRuntime|FATAL'
```

Android may keep the native window alive for a short Home/resume. The validator therefore uses a bounded escalation: short Home/resume, longer Home/resume, then foreground Android Settings before returning to Sandbox. The PID must remain unchanged throughout. In the pinned foundation, logcat tag `the-forge-app` with the exact message `term window` is the observable evidence for semantic callback `APP_CMD_TERM_WINDOW`; the foundation does not print the callback token itself. Acceptance passes only when that exact tag/message is followed by the correlated `SurfaceRecreated` unload/load sequence and a later `surfaceGeneration` in the same PID and captured lifecycle slice. If none of the bounded attempts produces those markers, report `Inconclusive`; do not mark FR-008 or SC-003 complete and use a qualifying reference device/procedure that can exercise native-surface replacement.

## 11. Run the consolidated Android validator

After the individual commands are understood:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\run-android-sandbox-validation.ps1 `
  -Mode Device `
  -DeviceSerial $deviceSerial `
  -ApkPath $apk
```

The validator should:

1. inspect APK API/ABI/Activity/content assertions;
2. validate the selected device;
3. install and launch;
4. collect named lifecycle/logcat evidence;
5. exercise Home/resume;
6. prompt after each of the three clean launches and after same-process resume;
7. print preserved logs and exact remediation on failure.

It must not perform unattended screenshot analysis, mutate foundation source, start ReloadServer, or require production credentials.

## 12. Confirm Android 11 is intentionally unsupported

No Android 11 device is required. The APK metadata check is the deterministic acceptance:

```powershell
& $aapt dump badging $apk | Select-String "sdkVersion:'31'"
```

Expected: exactly the minimum SDK declaration for API 31. Android's package manager will reject installation on API 30 and lower.

## 13. Run architecture and Windows regression gates

Run the repository's architecture checks, including the extended foundation/generated-output rules:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-foundation-boundary.ps1 `
  -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-generated-output.ps1
```

Then run the existing full Windows lifecycle validation using its documented command:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\windows-without-android-prerequisites.ps1 `
  -TimeoutSeconds 180
```

The strict isolation wrapper launches a child process with Android/JDK/NDK/CMake/Ninja/Gradle variables removed, Android tool directories sanitized from `PATH`, and fail-fast command sentinels, then runs the normal Windows Debug/Release/Automation generation, build, tests, triangle launches, lifecycle, architecture, and generated-output flow. Merely unsetting variables is insufficient when Android or Java tools remain globally discoverable.

## 14. Troubleshooting guide

| Symptom | Likely stage | Action |
|---|---|---|
| Generator cannot find SDK CMake/Ninja | Native build prerequisite | Install SDK package `cmake;3.22.1`; use its bundled Ninja and rerun prerequisite verification |
| Gradle externalNativeBuild configuration fails | Generated CMake/Gradle contract | Verify the generated top-level CMake path, CMake `3.22.1`, NDK `21.4.7075529`, target `ForgeGame`, and ABI filter `arm64-v8a` |
| NDK mismatch | NDK prerequisite | Install/select `21.4.7075529`; do not silently use a newer NDK for the pinned foundation |
| Gradle cannot find Java | JDK prerequisite | Point `JAVA_HOME` to JDK 17 and rerun verification |
| APK refuses install with SDK error | Package/device compatibility | Confirm package min SDK 31 and use Android 12+ device |
| APK refuses install with ABI error | Package/device compatibility | Confirm `arm64-v8a` in device ABI list and APK native directory |
| Activity class not found | Manifest/generated package | Confirm the fully qualified foundation Activity is copied and declared |
| Native library not found | Packaging/staging | Confirm metadata `ForgeGame` and `lib/arm64-v8a/libForgeGame.so` |
| Crash before `JetEngineApp::Init()` | Foundation native entry | Inspect native-app-glue link retention and foundation/Java load logs |
| Surface load reports null window | Host ordering | Confirm binding occurs in `Load()` after `INIT_WINDOW`, never in Android `Init()` |
| Triangle works once but resume crashes | Surface lifetime | Check unload → clear and bind → load order; reject stale `ANativeWindow` reuse |
| Resume recreates the world | Reload mapping | Confirm Android full surface unload maps to `SurfaceRecreated`, not `Shutdown` |
| Shader/resource missing | FSL/staging/path statement | Inspect compiled Android Vulkan shader assets and JetEngine path mapping |
| Windows build asks for Android tools | Isolation regression | Remove Android manifest/import/probes from Windows generator path |
| `adb devices -l` lists no authorized device | Physical-device prerequisite | Connect one API 31+ ARM64 Vulkan device, enable USB debugging, accept its authorization prompt, and pass the listed serial explicitly |
| Surface resume returns `Inconclusive` | Device did not replace the native surface during bounded attempts | Keep FR-008/SC-003 open and repeat on a qualifying reference device/procedure; never treat `Inconclusive` as pass |
| Windows launch is blocked by Code Integrity/Smart App Control | Host policy rejects a freshly built unsigned executable | Use a host/policy that permits local Debug/Automation binaries or an organization-approved signing workflow, then rerun the unchanged Windows isolation command |

## Completion checklist

- [ ] Prerequisite verification passes.
- [ ] Android generation is repeatable and does not dirty authored/foundation files.
- [ ] Debug and Release APKs exist at their stable handoff paths.
- [ ] Debug contains required diagnostic markers; Release is non-debuggable and contains none of them.
- [ ] APK API/ABI/Activity/native-library/assets assertions pass.
- [ ] Excluded sample Art/ReloadServer/unsupported ABI assertions pass.
- [ ] Physical device is API 31+, ARM64, Vulkan 1.1+.
- [ ] Triangle is visible within 8 seconds on three clean installation/launch attempts.
- [ ] Triangle is visible within 5 seconds after background/resume.
- [ ] Lifecycle logs show no fatal/null/stale-surface/shutdown-on-background issue.
- [ ] Architecture checks pass.
- [ ] Existing Windows lifecycle validation passes without Android prerequisites.
