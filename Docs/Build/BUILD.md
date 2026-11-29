# JetEngine Build & Verification Guide

Windows (x64) and Android (arm64-v8a) build prerequisites, commands, and verification gates. All generated output (`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, `Captures/`) stays ignored and disposable.

## Prerequisites

- **Windows**: PowerShell 5.1, Visual Studio MSVC C++ x64 + Windows SDK, CMake/Ninja, Vulkan 1.1+ runtime, Python 3 (optional `tree-sitter` + `tree-sitter-cpp` for `Tools/Agent/je-query.py`), and the prebuilt Google Filament `DerivedData` cache (`Scripts/Build/BuildFilamentFoundation.ps1`). Check via `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1`.
- **Android**: Pinned Filament `arm64-v8a` cache (`Engine/Foundation/Revisions/filament.psd1`), Android NDK `27.0.12077973` (`android_native_app_glue`), JDK 17 (set `$env:JAVA_HOME`), Android SDK 31, CMake 3.22.1/Ninja, and Gradle 7.4. Check via `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1`.

## Windows Build & Native Tests

```powershell
# Run native C++ suites for Sandbox LevelStreaming (auto-generates Build/Windows/LevelStreaming/JetEngine.sln)
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox

# Focused single-module or single-suite run during inner-loop iteration
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -Module FilamentBackend

# Manual Visual Studio solution generation
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile LevelStreaming
```

Windows executables stage runtime/cooked/`.filamat` assets via `Scripts/Build/Windows/StageFoundationRuntime.ps1` into `Binaries/Win64/<profile>/<configuration>`.

## Android Build & Packaging

```powershell
$env:JAVA_HOME = 'D:\DevTools\openjdk-17.0.11-9' # or your local JDK 17 root
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1 -Project Sandbox -CompositionProfile LevelStreaming
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project Sandbox -CompositionProfile LevelStreaming -Configuration Debug
```

Packaging uses standard `android.app.NativeActivity` loading `libJetEngine.so` (`android_main` in `Platform` -> `LauncherApp.cpp`); no custom Java gameplay code is used. Device execution requires an explicit `-DeviceSerial`, `-AdbServerPort`, and `-DeviceKind NativeArm64|MuMu` — never implicitly pick the first connected ADB device.

## Architecture, Documentation & Query Gates

```powershell
python -m unittest Tests/Tools/test_je_query.py -v
python Tests/Documentation/test_adr_status.py
python Tests/Documentation/verify-documentation.py
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-governance.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests -RequireProductionEntry
```

See [resource-budgets.md](../Validation/resource-budgets.md) for memory/GPU ceilings and [authoring.md](../Guides/authoring.md) for content cooking workflows.
