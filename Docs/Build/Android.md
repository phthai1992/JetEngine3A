# Android Debug and Release Builds

This workflow builds the existing Sandbox and `JetEngineApp` as Android Debug
or Release APKs. Gradle 7.4/Android Gradle Plugin 7.3.0 invoke a generated CMake
3.22.1/Ninja graph through `externalNativeBuild`; NDK r21e produces only
`arm64-v8a/libForgeGame.so` and Gradle packages it with the upstream
`com.forge.unittest.ForgeBaseActivity`.

The supported package matrix is Android 12/API 31+, ARM64, Vulkan 1.1, Debug
and Release. Release is optimized and non-debuggable but uses the standard
local Android debug keystore so it remains installable for validation; it is
not production/store-ready. AAB, production signing, emulator/x86 acceptance,
VR, ReloadServer, sample Art, custom Activities, and Java/Kotlin engine/game
code are not supported.

## Host prerequisites

- PowerShell 5.1 or newer and Git with submodule support.
- JDK 17.
- Android SDK platform 31 and build tools 31.
- Android platform tools (`adb`) and `aapt` from build tools.
- Android NDK r21e, exact revision `21.4.7075529`.
- Android SDK CMake `3.22.1` and its bundled `ninja.exe`.
- The Forge submodule at commit
  `7443530ef7e888771f307de74b7872becfd64450`.

Visual Studio, MSBuild, and AGDE are not Android prerequisites. The generated
workspace reuses the Gradle wrapper and Android Gradle Plugin pinned by The
Forge; do not require a global Gradle installation.

Set the selected JDK and SDK roots when they are not already configured:

```powershell
$env:JAVA_HOME = 'C:\path\to\jdk-17'
$env:ANDROID_SDK_ROOT = 'C:\path\to\AndroidSdk'
```

Install the exact native build package through the SDK command-line tools when
needed:

```powershell
& "$env:ANDROID_SDK_ROOT\cmdline-tools\latest\bin\sdkmanager.bat" `
  'cmake;3.22.1'
```

## Clean-checkout verification

From the repository root:

```powershell
git submodule update --init --recursive Engine/Foundation/TheForge
git -C Engine/Foundation/TheForge rev-parse HEAD

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\VerifyAndroidPrerequisites.ps1 `
  -RepositoryRoot (Get-Location).Path
```

The verifier is read-only and does not require a connected device. Its success
summary must name JDK 17, SDK/API 31, `aapt`, `adb`, NDK `21.4.7075529`, CMake
`3.22.1`, Ninja, Gradle 7.4, AGP 7.3.0, and the pinned foundation/FSL inputs.
Failures include a stage, expected state, observed state, and remediation.

The negative suite covers every prerequisite independently, including missing
CMake/Ninja and a valid path containing spaces and non-ASCII characters:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-prerequisite-validation.ps1
```

## Generate the Android workspace

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\GenerateJetEngineAndroidProject.ps1 `
  -RepositoryRoot (Get-Location).Path
```

The generator clean-recreates only validated generated roots and emits:

```text
Build/Android/CMakeLists.txt
Build/Android/generated/FoundationTargets.cmake
Build/Android/generated/JetEngineTargets.cmake
Intermediate/Android/Packaging/
Intermediate/Android/Generated/AndroidFoundationConfig.h
Intermediate/Android/CompiledShaders/
Intermediate/Android/Staging/
```

The generated CMake graph derives the pinned Foundation OS, Renderer, and Ozz
source selection from upstream project definitions. It defines static
foundation/JetEngine targets and exactly one shared target, `ForgeGame`. It
does not generate an Android `.sln` or `.vcxproj`, edit the submodule, or copy
sample application/Art/ReloadServer content. Generated Ninja job pools bound
native compilation to four concurrent jobs and linking to one job so a clean
Foundation build does not exhaust the Windows host.

## Build and package

Run the authored build entry for either configuration (Debug is the default):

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

The wrapper runs preflight and generation, then the matching generated Gradle
`:app:assembleDebug` or `:app:assembleRelease` task. Gradle `preBuild` depends on authored
`ANDROID_VULKAN` FSL compilation and allow-listed runtime staging. AGP invokes
CMake/Ninja/NDK for target `ForgeGame` and ABI `arm64-v8a`, packages
`libForgeGame.so` and `libc++_shared.so`, and copies the result to:

```text
Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk
Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk
```

AGP 7.3 maps its Gradle Release variant to CMake `RelWithDebInfo`. The generated
graph deliberately maps that internal value to JetEngine's `JETENGINE_RELEASE`
and `NDEBUG` definitions; Gradle keeps the APK `debuggable=false`, strips native
debug symbols, and validates the local signature.

NDK r21e predates API 31 and reports that its maximum native platform is API
30. AGP/NDK clamp native symbol availability to API 30 while the APK still
declares min/target SDK 31. This warning is expected for the pinned r21e
baseline; package inspection remains the authority for the Android 12 install
floor.

## Inspect the package

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Debug `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Release `
  -ApkPath .\Binaries\Android\arm64-v8a\Release\JetEngineSandbox.apk
```

The inspector requires both configurations to share the minimal API/ABI/
Activity/content contract. Debug uses application id
`com.jetengine.sandbox.debug`; Release uses `com.jetengine.sandbox` and must
not be debuggable. It also proves that Debug contains, and Release excludes,
the `JetEngineVulkanPresent`, `debug.jetengine.present_mode`,
`JetEngineLifecycle`, and Swappy-wrapper diagnostic markers. Other required
content includes:

- min/target SDK 31;
- upstream `com.forge.unittest.ForgeBaseActivity`;
- non-empty `lib/arm64-v8a/libForgeGame.so` and required runtime library;
- Android GPU data, JetEngine `PathStatement.txt`, and non-empty Triangle
  Vulkan shader assets.
- `GameControllerManager` from the pinned AndroidX games-controller Java bridge;
- exact-case runtime shader names matching the generated FSL asset names.

It rejects unsupported ABIs, example Art/application files, unrelated shaders,
ReloadServer, automation content, production credentials, and a JetEngine
Java/Kotlin Activity.

The raw-present investigation switch is Debug-only:

```powershell
adb -s <serial> shell setprop debug.jetengine.present_mode raw
adb -s <serial> shell setprop debug.jetengine.present_mode swappy
```

Release does not compile the property string, Vulkan present instrumentation,
Swappy wrappers, queue logging, or structured `JetEngineLifecycle` producer;
setting this property cannot change Release behavior.

## Deterministic generated-output validation

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-generated-output.ps1
git -C Engine/Foundation/TheForge status --short
git status --short --untracked-files=all
```

The test seeds stale sentinels, generates twice, and requires identical
material fingerprints for normalized CMake/Gradle/manifest/Activity/path and
staging/shader lists. `.cxx`, caches, logs, native binaries, and APKs are not
fingerprint inputs. Both generation passes must remove stale data, preserve
authored files, leave the submodule clean, and keep all generated output under
`Build/Android`, `Intermediate/Android`, or `Binaries/Android`.

## Physical-device validation

Package-only checks do not require a device. For functional acceptance, select
one authorized physical API 31+ ARM64 Vulkan 1.1 device explicitly:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\run-android-sandbox-validation.ps1 `
  -DeviceSerial '<adb-serial>' `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk
```

Acceptance requires three clean uninstall/install/launch attempts with the
triangle visible within 8 seconds. The bounded resume scenario must observe
the foundation logcat pair `the-forge-app` / `term window`, followed by the
contracted `SurfaceRecreated` sequence in the same PID/session/world and a
later surface generation. If no surface recreation occurs, the result is
`Inconclusive`, not pass.

## Windows regression without Android tools

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\windows-without-android-prerequisites.ps1 `
  -TimeoutSeconds 180
```

This child workflow sanitizes Android/JDK/NDK/CMake/Ninja/Gradle tools and runs
the normal Windows generation/build/lifecycle matrix. Android support is
invalid if the Windows-only path invokes any Android prerequisite.

## Clean generated Android output

Only these repository-local generated roots may be removed after resolving and
validating their absolute paths:

```text
Build/Android
Intermediate/Android
Binaries/Android
```

Do not remove or invalidate external Gradle, SDK, NDK, or CMake caches when
measuring the warm-cache 10-minute requirement.

## Troubleshooting

| Stage/symptom | Meaning | Action |
|---|---|---|
| `Prerequisite.FoundationCommit` | Wrong The Forge revision | Restore the pinned submodule commit; do not patch it. |
| `Prerequisite.Java` | JDK missing/wrong | Select JDK 17 with `JAVA_HOME` or `-JavaHome`. |
| `Prerequisite.AndroidSdk` | API 31/build tools/adb/aapt missing | Install the named SDK package and select `ANDROID_SDK_ROOT`. |
| `Prerequisite.Ndk` | NDK missing/incomplete/wrong | Install exact revision `21.4.7075529`. |
| `Prerequisite.CMake` | SDK CMake missing/wrong | Install SDK package `cmake;3.22.1`. |
| `Prerequisite.Ninja` | bundled Ninja missing | Reinstall SDK package `cmake;3.22.1`. |
| `Build.Shaders` | FSL/glslang failure | Restore pinned FSL/Vulkan SDK tools and Triangle inputs; do not enable ReloadServer. |
| `configureCMakeDebug` / `configureCMakeRelWithDebInfo` | generated graph/config mismatch | Regenerate and verify CMake `3.22.1`, target `ForgeGame`, ABI `arm64-v8a`, Debug/Release mapping, and NDK pin. |
| `Build.ExternalNativeBuild` | CMake/Ninja compile/link failed | Use the first compiler/linker error; fix the generated graph or portable shared source, not the submodule. |
| `Package.Inspect` | APK contract failed | Fix staging/Gradle/source selection before changing an assertion. |
| Windows workflow probes Android tools | isolation regression | Remove Android imports/probes from Windows scripts and shared setup. |

## Current build evidence

On 2026-08-04 a Windows x64 host (`10.0.26200.0`, Windows PowerShell
`5.1.26100.8875`, Git `2.54.0.windows.1`) passed the migrated Gradle/CMake
path with JDK `17.0.20`, SDK platform/build tools `31`/`31.0.0`, NDK
`21.4.7075529`, CMake `3.22.1`, Ninja `1.10.2`, Gradle `7.4`, and Android
Gradle Plugin `7.3.0`.

After validating and removing only `Build/Android`, `Intermediate/Android`,
and `Binaries/Android`, with all external dependency caches kept warm, the
complete prerequisite-check through stable-APK flow completed in `23.255`
seconds. All 36 Gradle tasks executed. The resulting APK was:

```text
D:\working\prj\GameEngineNative\JetEngine\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk
bytes: 9563573
sha256: 02e5be4a997ea8ca020cf4d6c21e920c2d7689a55395a98df9f80186010fcaf7
```

Package validation inspected 14 Debug entries and passed every positive and
negative assertion. The measured result is below the 10-minute warm-cache
target. Its known limitations are the pinned r21e native API-30 clamp described
above and the absence of physical-device presentation/lifecycle evidence until
T036-T037 are run.

On 2026-08-05 the same authored entry also built and package-validated both
configuration handoff artifacts:

```text
Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk
bytes: 9588149
sha256: 4df52b3c37dca84993d23f716d01b78b85feb43969a4a01b1edb694c0311414a

Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk
bytes: 7548513
sha256: 1e7f84892b734765f6ed47b742e8a327e00811eee8c1ab5d955e9e9e9e88b2dc
```

SDK `apksigner verify --verbose --print-certs` passed both APKs with v2 signing
and exactly one `C=US, O=Android, CN=Android Debug` signer. Release inspection
reported application id `com.jetengine.sandbox`, no `application-debuggable`,
and no JetEngine Vulkan present/property/lifecycle/Swappy-wrapper markers. This
signature is intentionally local validation signing, not a production key.

The earlier AGDE attempt was blocked when Windows Application Control rejected
`Google.Build.CPPTasks.Android.dll`. That blocker is retired by this build
path: Android compilation no longer loads AGDE or MSBuild.

## Outstanding acceptance blockers

T036 and T037 require a physical device. On 2026-08-04 MuMu was connected for
diagnostic coverage at serial `127.0.0.1:7555`:

```powershell
& 'C:\Users\phtha\AppData\Local\JetEngineToolchains\AndroidSdk\platform-tools\adb.exe' `
  connect 127.0.0.1:7555
```

The guest reports API 35, primary ABI `x86_64`, ABI list
`x86_64,arm64-v8a,x86`, and native bridge `libnb.so`; it does not advertise the
Android Vulkan feature. It is therefore an x86_64 emulator translating ARM64,
not the physical ARM64 Vulkan 1.1 device required by the MVP contract.

The diagnostic launches found two portable defects before presentation: the
APK lacked Paddleboat's
`com.google.android.games.paddleboat.GameControllerManager`, and the runtime
requested lowercase shader names while Android assets are case-sensitive.
Both were fixed with failing-then-passing package regressions. The current APK
now logs successful `session.init`, initial `surface.bind`, and initial
`surface.load`, then MuMu trips the upstream The Forge assertion at
`Vulkan.c:9008` in `queuePresent`. No `presentation.first` marker is emitted.
The classified fatal log is retained at:

```text
Saved/AndroidValidation/device-smoke-fatal-127.0.0.1_7555-20260804-051201-542.log
```

This emulator-only presentation failure does not justify a The Forge patch or
an emulator-specific runtime path. Continue T036 and T037 only after one
authorized API-31-or-newer ARM64 Vulkan 1.1 physical device appears in
`device` state. Pass its exact serial to
`run-android-sandbox-validation.ps1`; visual confirmation is still required
for all three clean launches and the accepted same-process surface recreation.

T044 is complete. On 2026-08-04 the strict isolation command completed in
51.2 seconds:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\windows-without-android-prerequisites.ps1 `
  -TimeoutSeconds 300
```

It passed strict prerequisites, Windows solution generation, Debug/Release/
Automation builds, EngineRuntime/ForgeBackend/FoundationHost tests, three
triangle automation launches, startup/reset checks, 20 resize cycles,
architecture fixtures, and deterministic generated-output validation. The
fail-fast sentinels recorded no Java, Gradle, CMake, Ninja, adb, SDK, or NDK
tool invocation from the Windows-only workflow.

With MuMu actively rendering, two diagnostic repetitions of the Windows
20-cycle swapchain test ended in host WER exception `0x0000087a`. Putting only
the emulator guest display into `Dozing` through ADB (without stopping the
emulator or disabling debugging) made the identical standalone 20-cycle test
and the complete isolation matrix pass. No Windows source or foundation code
was changed for this external GPU-contention condition.

The package-only orchestrator was also rerun against the stable APK with SDK
31 `aapt`; all 14 package entries, API/ABI/Activity/native-library/content
assertions, and exclusions passed without enumerating a device.
