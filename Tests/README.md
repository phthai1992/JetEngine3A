# Repository Tests

Cross-layer validation lives under `Tests/Architecture` and
`Tests/Integration`; module-specific C++ tests remain beside their owning
modules. Run the commands below from the repository root with Windows
PowerShell 5.1 or newer.

## Android package-only validation

These checks do not require a connected device. The prerequisite and package
fixture suites also do not require an installed Android toolchain:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-prerequisite-validation.ps1

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 -RunSelfTests
```

On a provisioned Android build host, generate/build and inspect both stable
artifacts:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\BuildJetEngineAndroid.ps1 `
  -RepositoryRoot (Get-Location).Path -Configuration Debug

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Scripts\Build\Android\BuildJetEngineAndroid.ps1 `
  -RepositoryRoot (Get-Location).Path -Configuration Release

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Debug `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-package-validation.ps1 `
  -Configuration Release `
  -ApkPath .\Binaries\Android\arm64-v8a\Release\JetEngineSandbox.apk

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\run-android-sandbox-validation.ps1 `
  -Mode PackageOnly `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk
```

Expected evidence is a readable API-31 ARM64 APK using
`com.forge.unittest.ForgeBaseActivity`, `ForgeGame`/`libForgeGame.so`, Android
GPU data, JetEngine `PathStatement.txt`, and non-empty Vulkan triangle shader
assets. The APK DEX must also contain the Paddleboat `GameControllerManager`
required by the upstream native input startup path, while Prefab remains disabled
and runtime shader names preserve the exact FSL asset case. The path statement
must mount shader/GPU reads as bundled assets and leave only the pipeline cache
external/writable. Negative assertions reject other ABIs, sample Art/source,
ReloadServer, automation/captures, custom Java/Kotlin source, INTERNET or
cleartext enablement, and credential/signing material.

Debug uses application id `com.jetengine.sandbox.debug` and contains the
structured lifecycle/Vulkan present markers required by device diagnostics.
Release uses `com.jetengine.sandbox`, is non-debuggable, and must contain none
of `JetEngineVulkanPresent`, `debug.jetengine.present_mode`,
`JetEngineLifecycle`, or the Swappy-wrapper diagnostic symbols. Both are signed
with the standard local Android debug key for installability; neither is an
AAB or production-signed store artifact.

## Physical-device validation

The supported device is Android API 31+, `arm64-v8a`, and Vulkan 1.1+. Select
one authorized serial explicitly:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-device-smoke.ps1 `
  -DeviceSerial '<serial>' `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\android-surface-resume.ps1 `
  -DeviceSerial '<serial>'
```

The smoke test performs three clean uninstall/install/launch attempts, records
startup time and PID, and rejects capability, connection, storage, install,
process, presentation, or fatal-log failures. The resume test uses bounded
short Home, long Home, and foreground-Settings attempts. Acceptance requires
the same PID/session/world, exact `the-forge-app` / `term window` evidence, the
canonical `SurfaceRecreated` sequence, one surface-generation advance, and a
new first presentation within five seconds. If no bounded attempt recreates
the native surface, the result is `Inconclusive` and is non-passing.

The end-to-end command includes package inspection and prompts after each of
the three clean launches, then once more after surface recreation:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\run-android-sandbox-validation.ps1 `
  -Mode Device `
  -DeviceSerial '<serial>' `
  -ApkPath .\Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk
```

## Manual visual acceptance

Automation proves package, launch, process, and lifecycle/log evidence but does
not perform screenshot or pixel analysis on Android. A reviewer must observe:

- the existing Sandbox triangle is visible and stable within eight seconds on
  each of three clean launches;
- it is visible and stable again within five seconds after the accepted
  same-process surface recreation.

The orchestrator accepts `YES` only after each observation. For a controlled
non-interactive handoff, the reviewer may pass `-LaunchVisualResult Passed` and
`-ResumeVisualResult Passed`; those values represent human evidence, not an
automated substitute.

Device logs are preserved below `Saved/AndroidValidation/` on failures and for
surface attempts. They must contain compact `JetEngineLifecycle ` schema-1
records and must not contain an Android runtime fatal, failed lifecycle record,
invalid-surface work, or shutdown during `SurfaceRecreated`.

## Architecture and generated-output gates

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-foundation-boundary.ps1 `
  -RequireProductionEntry -RunFixtureTests

powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Architecture\verify-generated-output.ps1
```

The boundary gate requires exactly one production entry and rejects The Forge,
graphics-native, and Android-native types from public contracts while retaining
the approved private FoundationHost/ForgeBackend edges and the exact public math
gateway exception. It continues to reject public graphics, renderer, resource,
command, swapchain, window, Android-native, application-host, lifecycle, and all
other non-math foundation surfaces.

Repository fixture coverage includes:

- `valid-math-gateway`, whose virtual exact
  `Engine/Source/Runtime/Core/Public/Math.h` includes only
  `Common_3/Utilities/Math/MathTypes.h` and declares the type-identical
  `JetEngine::Math` aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
  `MatrixTransform`, and `Transform`;
- `invalid-direct-math-include`, which proves a direct
  `Common_3/Utilities/Math/MathTypes.h` include outside the gateway is rejected;
- `invalid-raw-math-consumer`, which proves a public consumer cannot use raw or
  non-allowlisted upstream math spellings after including the gateway; and
- the existing direct foundation include, native graphics symbol, and
  Android-native fixtures.

The generated
output gate validates ignore rules and authored Android visibility, rejects
credential/native/unsupported-ABI leakage, proves the foundation submodule is
clean, removes seeded stale sentinels, and requires matching SHA-256 material
fingerprints from two Android generations.

Generated Android evidence remains disposable and ignored:

```text
Build/Android/CMakeLists.txt
Build/Android/generated/FoundationTargets.cmake
Build/Android/generated/JetEngineTargets.cmake
Intermediate/Android/Packaging/
Intermediate/Android/Packaging/app/.cxx/
Intermediate/Android/Gradle/
Intermediate/Android/CompiledShaders/
Intermediate/Android/Staging/
Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk
Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk
Saved/AndroidValidation/
```

## Windows isolation and regression

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File .\Tests\Integration\windows-without-android-prerequisites.ps1 `
  -TimeoutSeconds 180
```

The wrapper removes Android/JDK/NDK/CMake/Ninja/Gradle variables, sanitizes
their tool directories from `PATH`, installs fail-fast sentinels for Java,
Gradle, CMake/CTest, Ninja, `adb`/`aapt`/`sdkmanager`, and NDK compiler/build
tools, then runs the full existing Windows generation/build/test/lifecycle
matrix for Debug, Release, and Automation. Expected evidence includes all C++
suites, three Windows triangle launches, startup/device-reset tests, twenty
resize cycles, architecture gates, and generated-output validation passing
without Android prerequisites. A host code-integrity policy that rejects the
fresh unsigned Sandbox executable is an environment blocker, not a passing
Windows regression result.
