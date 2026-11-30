# JetEngine Build & Verification Guide

Windows (x64) and Android (arm64-v8a) build prerequisites, commands, and 3-tier verification gates. The active build matrix has 4 cells: `{Win64, Android} × {Debug, Release}` for the single canonical `Sandbox` (`LevelStreaming`) application. All generated output (`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, `Captures/`) stays ignored and disposable.

## Prerequisites

- **Windows**: PowerShell 5.1, Visual Studio MSVC C++ x64 + Windows SDK, CMake/Ninja, Vulkan 1.1+ runtime, Python 3 (optional `tree-sitter` + `tree-sitter-cpp` for `Tools/Agent/je-query.py`), and the prebuilt Google Filament `DerivedData` cache (`Scripts/Build/BuildFilamentFoundation.ps1`). Check via `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1`.
- **Android**: Pinned Filament `arm64-v8a` cache (`Engine/Foundation/Revisions/filament.psd1`), Android NDK `27.0.12077973` (`android_native_app_glue`), JDK 17 (auto-resolved from `$env:JAVA_HOME` or `D:\DevTools\openjdk-17.0.11-9`), Android SDK 31, CMake 3.22.1/Ninja, and Gradle 7.4. Check via `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1`.

## 3-Tier Verification (`Scripts/Verify.ps1`)

```powershell
# Tier 0 — Fast inner loop (10–30s): build & run one module's native test suite(s)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend

# Tier 1 — PR gate (1–3 min): Windows Debug full build + all runnable C++ suites + verify-architecture + vulkan-smoke-windows
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR

# Tier 2 — Release gate (5–10 min): full PR gate + Windows Release build/launch/test + Android Debug APK + android-package-validation
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Release
```

Optional flags: `-SkipBuild`, `-IncludeAndroidDevice`, `-DeviceSerial <id>`. Without an explicitly selected Android device, `-Tier Release` records `AndroidDevice: Deferred (no device selected)` and never fabricates a device pass.

## Direct Build & Targeted Gate Commands

```powershell
# Generate Windows Visual Studio solution (Debug|x64, Release|x64)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1

# Run all 10 static & compile-contract architecture gates (optional -SkipCompileContracts)
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-architecture.ps1

# Run live Windows Vulkan smoke (boot + GPU probes + capture + 3x resize/minimize/restore; optional -IncludeFailureInjection)
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/vulkan-smoke-windows.ps1 -SkipBuild

# Build Android Debug APK and validate canonical APK contents
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-package-validation.ps1 -Configuration Debug
```

Windows binaries and staged runtime/cooked/`.filamat` assets live in `Binaries/Win64/Debug/` and `Binaries/Win64/Release/`. Windows `Debug` enables CLI diagnostic/capture flags (`--automation`, `--capture-triangle`, `--inject-device-reset`, `--fail-stage=*`) via `JETENGINE_ENABLE_AUTOMATION=1`; `Release` compiles them out (`JETENGINE_ENABLE_AUTOMATION=0`). Android APKs live in `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk` and `Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk` (`com.jetengine.sandbox.debug` / `com.jetengine.sandbox`, `NativeActivity`, `libJetEngine.so`).

See [resource-budgets.md](../Validation/resource-budgets.md) for memory/GPU ceilings and [authoring.md](../Guides/authoring.md) for content cooking workflows.
