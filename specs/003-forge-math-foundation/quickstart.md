# Quickstart: Forge Math Foundation Validation

This guide describes the expected validation flow after the implementation tasks
from this feature are complete. Run commands from the repository root.

## Prerequisites

- The Forge submodule is present at commit
  `7443530ef7e888771f307de74b7872becfd64450`.
- Windows builds have Visual Studio/MSBuild with the v142 toolset.
- Android builds have the repository's supported JDK, SDK API 31+, NDK r21e,
  CMake, Gradle, and ADB setup.
- Android behavioral validation has an API-31-or-newer ARM64 device connected.

## 1. Verify the architecture gate

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1
```

Expected result: the exact `Core/Public/Math.h` include is accepted, all positive
fixtures pass, and direct foundation math/unsupported surface fixtures are
rejected by the checker.

## 2. Generate and validate Windows outputs

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
```

Build the existing test and public-contract targets:

```powershell
msbuild Build/Windows/JetEngine.sln /m /p:Configuration=Debug /p:Platform=x64 '/t:JetEngineTests;SandboxPublicContractCompile'
```

Run the Windows tests:

```powershell
./Binaries/Win64/Debug/JetEngineSandboxTests.exe
```

Expected result: all eight aliases compile and the six convention groups pass
without initializing graphics or the application host.

## 3. Build Android Debug and Release

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Release
```

Expected result: `ForgeGame` and `JetEngineCoreMathTests` compile for ARM64; the
test executable is copied to the stable ignored output location and is not
packaged into the production APK.

## 4. Run the Android math behavior contract

```powershell
adb devices
$deviceSerial = Read-Host 'Enter one authorized API-31+ ARM64 device serial from the list'
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-core-math.ps1 -Configuration Debug -DeviceSerial $deviceSerial
```

Expected result: the runner pushes `JetEngineCoreMathTests` and
`libc++_shared.so` to `/data/local/tmp`, the same six convention groups pass on
NEON, and the script exits with code 0.

## 5. Run the no-device regression suites

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/windows-without-android-prerequisites.ps1 -TimeoutSeconds 180
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-prerequisite-validation.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-package-validation.ps1 -RunSelfTests
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/run-android-sandbox-validation.ps1 -Mode PackageOnly
```

Expected result: the isolated Windows lifecycle matrix passes without Android
tools, Android prerequisite and package fixtures pass, and real package-only
validation completes without selecting or launching a device.

## 6. Run the Android device regression suite

```powershell
adb devices
$deviceSerial = Read-Host 'Enter one authorized API-31+ ARM64 device serial from the list'
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/run-android-sandbox-validation.ps1 -Mode Device -DeviceSerial $deviceSerial -LaunchVisualResult Prompt -ResumeVisualResult Prompt
```

Expected result: Android startup, reload, surface-resume, shutdown, and visual
device validation remain unchanged on the explicitly selected device.

## 7. Timed consumer acceptance

The implementation must keep one compile-proven consumer named
`Forge Math Quickstart Consumer` in
`Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp`. The final
consumer block copied into this guide must demonstrate all three actions:

1. construct an identity transform;
2. compose translation, quaternion rotation, and scale as `T * R * S`;
3. compare calculated scalar elements with absolute epsilon `1e-5f`.

Start the five-minute timer when this section is opened. Follow only the code and
commands in this section, including solution generation when needed. Stop the
timer when the named consumer reports `[PASS]` from:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
msbuild Build/Windows/JetEngine.sln /m /p:Configuration=Debug /p:Platform=x64 '/t:JetEngineTests'
./Binaries/Win64/Debug/JetEngineSandboxTests.exe
```

Acceptance requires an elapsed time below five minutes. Consumers must not
include `MathTypes.h` directly. Values must be explicitly initialized, angles
are radians, and persisted data must encode named scalar components rather than
copying SIMD memory. Task T051 replaces this planning-stage protocol with the
exact compile-proven consumer block before feature acceptance.
