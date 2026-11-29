# JetEngine Build & Verification Guide

Windows (x64) and Android (arm64-v8a) build prerequisites, commands, and verification gates. The active build matrix has 4 cells: `{Win64, Android} × {Debug, Release}` for the single canonical `Sandbox` (`LevelStreaming`) application. All generated output (`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, `Captures/`) stays ignored and disposable.

## Prerequisites

- **Windows**: PowerShell 5.1, Visual Studio MSVC C++ x64 + Windows SDK, CMake/Ninja, Vulkan 1.1+ runtime, Python 3 (optional `tree-sitter` + `tree-sitter-cpp` for `Tools/Agent/je-query.py`), and the prebuilt Google Filament `DerivedData` cache (`Scripts/Build/BuildFilamentFoundation.ps1`). Check via `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1`.
- **Android**: Pinned Filament `arm64-v8a` cache (`Engine/Foundation/Revisions/filament.psd1`), Android NDK `27.0.12077973` (`android_native_app_glue`), JDK 17 (set `$env:JAVA_HOME`), Android SDK 31, CMake 3.22.1/Ninja, and Gradle 7.4. Check via `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1`.

## Windows Build & Native Tests

```powershell
# Generate Visual Studio solution (Build/Windows/JetEngine.sln with Debug|x64 and Release|x64)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1

# Prepare cooked fixtures (Sandbox + inline FixtureAlt) and run native C++ test suites
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Content/GenerateCookedFixtures.ps1 -IncludeWorldLevelPrototypes -IncludeLevelStartup
```

Windows executables and runtime/cooked/`.filamat` assets are staged via `Scripts/Build/Windows/StageFoundationRuntime.ps1` into `Binaries/Win64/Debug/` and `Binaries/Win64/Release/`. Windows `Debug` builds enable CLI diagnostic/capture flags (`--automation`, `--capture-triangle`, `--inject-device-reset`, `--fail-stage=*`) via `JETENGINE_ENABLE_AUTOMATION=1`; `Release` builds compile them out (`JETENGINE_ENABLE_AUTOMATION=0`).

## Android Build & Packaging

```powershell
$env:JAVA_HOME = 'D:\DevTools\openjdk-17.0.11-9' # or your local JDK 17 root
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug
```

APKs are produced at `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk` and `Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk` (`com.jetengine.sandbox.debug` / `com.jetengine.sandbox`). Packaging uses standard `android.app.NativeActivity` loading `libJetEngine.so` (`android_main` in `Platform` -> `LauncherApp.cpp`); no custom Java gameplay code is used. Device execution requires an explicit `-DeviceSerial`, `-AdbServerPort`, and `-DeviceKind NativeArm64|MuMu` — never implicitly pick the first connected ADB device.

## Architecture, Documentation & Query Gates

```powershell
python -m unittest Tests/Tools/test_je_query.py -v
python Tests/Documentation/test_adr_status.py
python Tests/Documentation/verify-documentation.py
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-governance.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests -RequireProductionEntry
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -RunFixtureTests
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
```

See [resource-budgets.md](../Validation/resource-budgets.md) for memory/GPU ceilings and [authoring.md](../Guides/authoring.md) for content cooking workflows.
