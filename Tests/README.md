# Repository Tests

Cross-layer validation lives under `Tests/Architecture` and
`Tests/Integration`; module-specific C++ tests remain beside their owning
modules. Run the commands below from the repository root with Windows
PowerShell 5.1 or newer.

## Feature012 host capability and prototype seats

The catalog's finite `HostCapabilities.TomlPlusPlus` pin is granted per Windows
HostTool target, never through module public roots or shipping dependencies.
`verify-module-dependencies.ps1 -RunFixtureTests` includes 14 host pin/scope
controls: valid and unused capability, wrong layer/role/platform, ungranted or
public root, unknown grant, feature override, public/ordinary/shared-source
include, host application linkage and altered bytes. Unused capabilities impose
no file dependency on native-only graphs. The unchanged upstream pin and notices
are documented under Framework/ThirdParty/tomlplusplus/v3.4.0.

The Native inventory adds one real-game setup smoke per project on Windows and
Android, plus separate six-case project host parser seats on Windows. Each smoke
uses its own actual project factory/content; the non-rendering host is test-only.
They verify setup of existing behavior, not T007/T008 saved populations or T009
two-consumer proof. Windows output names use the existing permitted Sandbox
binary family, while target names/Android stable output keys stay project-owned.
Legacy/PlayObjects output isolation is preserved; no LevelStreaming selector is
introduced in Phase 1. See the [baseline](../specs/012-world-level-streaming/baseline.md)
and [tasks](../specs/012-world-level-streaming/tasks.md) for actual evidence.

## Android package-only validation

Package self-tests inspect `Renderer/Private/SceneRenderer.cpp`, the current
shader owner, and reject missing source and wrong shader case in both source
and APK entries. Vocabulary fixtures separate code from ban statements in
comments; trailing negation never exempts a declaration.

Shared module/target input is `Scripts/Build/JetEngineModules.psd1` (schema 1).
Every graph consumer calls `Scripts/Build/ResolveJetEngineBuildGraph.ps1` with
`-Platform Windows|Android` and optional `-RepositoryRoot`/`-ManifestPath`.
Resolution reads only the selected platform overlay and never probes tools.
The result preserves Projects/Target/Outputs, adds Modules/NativeSuites and
SHA256 provenance, and rejects empty graphs, omitted targets/suites, cycles,
unknown references/capabilities and duplicate owners. Versioned legacy graph
inputs are restricted to historical checker fixtures.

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
The surface-resume parser recognizes the current production `input.bindings`
stage and validates its resolved/expected count reason; unknown stages remain
errors, and missing actual term-window/recreation evidence remains Inconclusive.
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
suites, three Windows triangle launches, startup/device-reset tests, three
resize/minimize/restore cycles (960x540,1280x720,1024x768 window sizes),
architecture gates, and generated-output validation passing
without Android prerequisites. A host code-integrity policy that rejects the
fresh unsigned Sandbox executable is an environment blocker, not a passing
Windows regression result.

## Accepted remediation verification contracts

Constitution4.0.0 preserves the exact math gateway approvals and adds only the
approved private read-only cooked-byte role. The math-governance validator checks
current/historical approvals separately, independent of CRLF/LF checkout style.
Byte-boundary fixtures now reject IO in Asset/Framework/Projects/public headers,
write modes and private host IO outside `CookedContentByteSource.cpp/.h`.

[Feature010](../specs/010-architecture-remediation/plan.md) supplies the manifest
consumer inventory, NV1/EO1, pending Asset lifecycle and P1 caps. Its shared
resolver, validation inventory/runner and Android host/runtime/headless targets
are implemented. Runtime/GPU/numeric/object slices have changed; the foundation
pin and input producer remain unchanged. Full P1 acceptance stays open.

```powershell
Tests/Validation/run-validation.ps1 -Platform All -Scope Fixtures
Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native
Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu
```

`AssetFormatTests` validates the same generated mesh/texture/material bytes on
both native graphs. `Tests/Content/GenerateCookedFixtures.ps1` writes ignored
DerivedData outputs; deterministic bytes, dependency keys and duplicate IDs have
independent host controls. Receipts bind those data files as well as executables.
Android stages them next to its native test binaries.

Native runs build first, capture toolchain/artifact receipts, execute all declared
targets and require actual MSVC/Clang include extraction. `-SkipBuild` requires
matching source/catalog/configuration and artifact hashes. Reports use schema1
with required suite coverage and explicit applicability rules. Failed, Deferred,
Inconclusive, stale evidence and undeclared NotApplicable return nonzero. P1/P2
and Device scopes conservatively remain non-passing while story/device closure
legs are open; native CPU success alone cannot close them. The standalone
`Tests/Integration/android-runtime-contracts.ps1` uses the same build receipt and
records target hashes, cases, device kind, ABI list and native bridge. The MuMu
exception was explicitly selected by the requester for this run; it makes no
physical native-silicon claim.

Native input uses the unchanged upstream host (ADR0019/0020). FoundationHostTests
cover bounded transport, 10/11 contacts, callback chain/restore, Win32 native
registration conflict and window destruction. Actual input scripts under
Integration run both positive and disconnected-translation controls. Their
Android OS injector is authored in Integration/NativeInput and generated only
under Intermediate/Tests/NativeInput. Use the explicit MuMu serial/device kind;
report its native bridge and do not call it a physical-device execution.


P2 World benchmarking: standalone WorldScaleBenchmark catalog target (both OSes),
separate from ordinary test inventory because it has its own main and allocator
counters. Build helper: Tests/Performance/BuildWorldBenchmark.ps1; Android runner:
Tests/Performance/RunWorldBenchmarkAndroid.ps1 -DeviceSerial 127.0.0.1:16768. Details/curves/limitations are in feature010's
p2-world-measurements.md. The normal P2 milestone runner still rejects incomplete
scheduling/publication/soak gates; a CPU benchmark is not milestone acceptance.

<!-- module-contract-v1 -->
## Module ownership

TestSupport owns test framework, headless hosts and fake graphics evidence; these are never shipping hosts.

## Module contract

The owning [contract source](../Engine/Tests/TestFramework.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Failed assertions or missing suites fail acceptance. Unsupported fake capabilities stay Unsupported; a mock is not actual GPU/device evidence.

## Module compatibility

Inventory distinguishes configurations and source/artifact hashes. MuMu is identified as translated ARM64 ELF execution, never physical ARM64 hardware. Authority: [accepted decision](../Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md).
