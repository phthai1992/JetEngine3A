# Verification

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-29.

All local, PR, and release verification flows through `Scripts/Verify.ps1 -Tier Fast|PR|Release` (documented in [BUILD.md](../Docs/Build/BUILD.md)):

- **Architecture & governance gates**: `Tests/Architecture/verify-architecture.ps1` (ADR status, living docs, `Tools/Agent/je-query.py` unit tests, foundation governance & boundaries, world vocabulary, Windows/Android module DAG, generated outputs, and C++ public-header/object-access compile contracts).
- **Windows live Vulkan smoke**: `Tests/Integration/vulkan-smoke-windows.ps1` (boot + Filament GPU lifetime/upload probes + `RoomA.jetlevel` capture + 3× resize/minimize/restore reload + optional failure injection).
- **Android packaging & device smoke**: `Tests/Integration/android-package-validation.ps1` (canonical `Binaries/Android/arm64-v8a/{Debug,Release}/JetEngineSandbox.apk`) and `Tests/Integration/android-device-smoke.ps1` (explicit `-DeviceSerial` only; never implicitly picks a device or infers native silicon from cross-compilation or MuMu).
- **Cooked & prototype fixtures**: `Tests/Content/GenerateCookedFixtures.ps1` (`Sandbox` + inline `FixtureAlt`) plus `Tests/Integration/prepare-world-level-prototypes.ps1`, `Tests/Integration/prepare-level-entry-prototypes.ps1`, and `Tests/Integration/prepare-level-startup.ps1`.
- **Diagnostic soak probes**: `Tests/Validation/build-diagnostic-soak.ps1` and `Tests/Validation/Probes/`.

Read the [documentation index](../Docs/README.md) for contracts, architecture rules, and resource budgets.

`Engine/Source/Runtime/Core/Public/Math.h` owns pure C++17/20 STL-only `JetEngine::Math`
(`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `Transform`) with zero external
dependencies. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts.

## Module ownership

TestSupport owns test framework, headless hosts and fake graphics evidence; these are never shipping hosts.

## Module contract

The owning [contract source](../Engine/Tests/TestFramework.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog (`Scripts/Build/JetEngineModules.psd1`).

## Module errors

Failed assertions or missing suites fail acceptance. Unsupported fake capabilities stay Unsupported; a mock is not actual GPU/device evidence. `Failed`, `Deferred`, and `Inconclusive` results are never fabricated or rewritten.

## Module compatibility

Native compilation is separate from device observation. MuMu is identified as translated ARM64 ELF execution, never physical ARM64 hardware. Authority: [accepted decision](../Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md).
