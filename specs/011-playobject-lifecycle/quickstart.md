# Quickstart: Validate PlayObject and PlayWorld

Date: 2026-11-02. Read [plan.md](plan.md), [API](contracts/gameplay-api.md), [integration](contracts/runtime-integration.md) and [validation](contracts/validation-contract.md).

## Availability

GameFramework, both managed project sources, isolated PlayObjects builds, native
targets and managed production probes are implemented. The commands below are
runnable. Full feature acceptance still requires the recorded final matrices,
production runs and separate capture inspection; implementation alone is not
runtime/device evidence. The [authoring walkthrough](../../Framework/Source/GameFramework/README.md)
explains results, callbacks, borrows, root lifetime and cleanup limits.

Existing Legacy validation entry points below currently exist. Their post-change runs remain regression evidence, not proof of managed shipping adoption.

### Pre-implementation baseline (T003)

Captured on 2026-11-02 at `Saved/Validation/011-baseline/6b2209a13fb5430eb973163346eefeb4/`.
`baseline-index.json` binds the leg summaries; each report and copied build receipt
records source/catalog/toolchain/artifact/fixture identities. Windows native
Debug/Release/Automation passed 424/402/424 cases. Android native Debug/Release
passed 397/397 cases on MuMu `127.0.0.1:16768` through ADB5061 (API35,
`x86_64,arm64-v8a,x86`, native bridge `libnb.so`). Windows/Android fixtures
passed 9/12 checks. Earlier histories are preserved. This source snapshot
precedes implementation and supplies no managed gameplay or visual acceptance.

## Prerequisites

- ADR-0024 acceptance is recorded for 2026-11-02; owning contracts and registered targets are synchronized.
- Existing Windows C++17/v142 prerequisites and pinned unmodified Foundation.
- Android authored NDK21.4.7075529, JDK17, SDK/API31+ prerequisites and explicit authorized target.
- Existing selected MuMu example: serial127.0.0.1:16768 through ADB daemon5061. Reconfirm the intended running target at execution; record ABI/native bridge and do not claim physical-device evidence.
- New native/header targets registered in both inventories and Android Outputs maps.
- Managed source metadata, isolated paths and profile-bound receipts implemented.
- No concurrent authored edits during fixture fingerprinting or parallel device-mutating scenarios.

### Validation-machine fixtures and source identity

Windows screen captures require a per-monitor-DPI-aware V2 PowerShell caller
so Win32 client bounds and CopyFromScreen both use physical pixels. Set the
calling thread with SetThreadDpiAwarenessContext(-4), invoke the probe in that
same process, then restore the prior context. The final evidence stores the
exact wrapper and hash. This changes no machine display scaling.

This machine's RTX5060Ti (PCI10de:2d04) is absent from the pinned Windows GPU
database. Release's existing preset policy rejects that unknown GPU. Release
live evidence uses a separately hashed, ignored gpu.data fixture adding that
device with the existing conservative low preset. The pinned Foundation and
product GPU rules are unchanged. Stage it after building, since staging copies
the original database. Debug/default and fixture-backed Release evidence are
labeled separately; do not infer support for another unknown GPU.

Receipts bind revision, native/build/test-input fingerprint, profile, selected
factory/header, generated selection, toolchain, native/APK and cooked hashes.
The complete authored dirty fingerprint is retained for audit. Workflow and
architecture prose may be reconciled after a run without claiming a binary
rebuild; native/code/tooling changes invalidate the build-input binding.
Historical missing-profile receipts are rejected. Each run stores its own
receipt copy before shared stable output paths can be overwritten.

## Absolute workspace and fresh evidence

```powershell
$jetRepo = 'D:\working\prj\GameEngineNative\JetEngine'
$jetEvidence = Join-Path $jetRepo ('Saved/Validation/011-' + [guid]::NewGuid().ToString('N'))
Set-Location -LiteralPath $jetRepo
```

Do not delete or relabel earlier reports.

## Current planning-path check

Available now, read-only resolution:

```powershell
& (Join-Path $jetRepo '.specify/scripts/powershell/check-prerequisites.ps1') -PathsOnly -Json
```

Expected feature: specs/011-playobject-lifecycle. Actual reused Git branch: codex/010-architecture-remediation-p1. Workflow paths use feature.json, not a forced branch rename.

## Legacy regression

These entry points/parameters currently exist. Run against implemented source with fresh outputs:

```powershell
$jetWindows = @{
    Platform = 'Windows'
    Configuration = 'All'
    Scope = 'Native'
    Project = 'Sandbox'
    OutputDirectory = (Join-Path $jetEvidence 'legacy-windows-native')
}
& (Join-Path $jetRepo 'Tests/Validation/run-validation.ps1') @jetWindows

$jetFixtures = @{
    Platform = 'All'
    Configuration = 'Debug'
    Scope = 'Fixtures'
    OutputDirectory = (Join-Path $jetEvidence 'fixtures')
}
& (Join-Path $jetRepo 'Tests/Validation/run-validation.ps1') @jetFixtures
```

Expected: all applicable declared suites/headers/fixtures/compiler-dependency gates pass. New headless Framework suites are discovered after registration. Record actual case counts, not the historical402 total.

Android Legacy native execution:

```powershell
$env:ADB_SERVER_SOCKET = 'tcp:localhost:5061'
$jetAndroid = @{
    Platform = 'Android'
    Configuration = 'All'
    Scope = 'Native'
    Project = 'Sandbox'
    DeviceSerial = '127.0.0.1:16768'
    DeviceKind = 'MuMu'
    AdbServerPort = 5061
    OutputDirectory = (Join-Path $jetEvidence 'legacy-android-native')
}
& (Join-Path $jetRepo 'Tests/Validation/run-validation.ps1') @jetAndroid
```

Bind source/toolchain/ABI/bridge facts. A native unit pass is not visual acceptance.

## Managed build and native profile

CompositionProfile accepts Legacy (default) or PlayObjects. Source selection is explicit; missing managed factory metadata fails rather than falling back.

```powershell
$jetManagedWindows = $jetWindows.Clone()
$jetManagedWindows.CompositionProfile = 'PlayObjects'
$jetManagedWindows.OutputDirectory = Join-Path $jetEvidence 'managed-windows-native'
& (Join-Path $jetRepo 'Tests/Validation/run-validation.ps1') @jetManagedWindows

$jetManagedAndroid = $jetAndroid.Clone()
$jetManagedAndroid.CompositionProfile = 'PlayObjects'
$jetManagedAndroid.OutputDirectory = Join-Path $jetEvidence 'managed-android-native'
& (Join-Path $jetRepo 'Tests/Validation/run-validation.ps1') @jetManagedAndroid
```

Expected: profile-bound receipts; isolated Build/Windows/PlayObjects and Android managed cache/staging/output roots; both new Framework test targets in every applicable configuration. Repeat selected Android builds with Project=ContentValidation.

Direct generation/build:

```powershell
& (Join-Path $jetRepo 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1') -CompositionProfile PlayObjects

$jetManagedBuild = @{
    RepositoryRoot = $jetRepo
    Project = 'ContentValidation'
    Configuration = 'Debug'
    CompositionProfile = 'PlayObjects'
}
& (Join-Path $jetRepo 'Scripts/Build/Android/BuildJetEngineAndroid.ps1') @jetManagedBuild
```

Raw generation/build creates artifacts; run-validation creates the checked source/profile/artifact receipts required by production probes. Repeat Windows native validation with Project=ContentValidation before its probe, and do the same for each selected Android package.

## Actual managed app evidence

These probes require PlayObjects provenance, check artifact hashes before launch
and use the existing Launcher. Run matching native validation for each project
immediately before its probe; Android package selection is serialized.

```powershell
foreach ($jetProject in @('Sandbox','ContentValidation')) {
    $jetWinProbe = @{
        Project = $jetProject
        Configuration = 'Debug'
        OutputDirectory = (Join-Path $jetEvidence ($jetProject + '-managed-windows'))
    }
    & (Join-Path $jetRepo 'Tests/Integration/playobject-production-windows.ps1') @jetWinProbe

    $jetAndroidProbe = @{
        Project = $jetProject
        Configuration = 'Debug'
        DeviceSerial = '127.0.0.1:16768'
        DeviceKind = 'MuMu'
        AdbServerPort = 5061
        SurfaceCycles = 20
        OutputDirectory = (Join-Path $jetEvidence ($jetProject + '-managed-android'))
    }
    & (Join-Path $jetRepo 'Tests/Integration/playobject-production-android.ps1') @jetAndroidProbe
}
```

Run sequentially. Debug permits explicit witnesses. Release uses its own shipping artifact and no debug instrumentation; record functional/visual evidence separately.

Expected scenarios:

1. Project opens through ApplicationFactory/source with a fresh session/World and automatic hooks.
2. Input mover responds to committed keyboard/touch input; time target changes placement without input.
3. Static objects do not update; update/visibility toggles do not restart lifetime.
4. Ordinary manager creates/finds/removes outside PlayObject callbacks.
5. Removal gives Ending, no later update, one required Stop/Release and eventual safe native disposal.
6. Same-level replacement/reset expires old access; surface recreation preserves it.
7. Sandbox submits194 visuals, ContentValidation132. Wait for actual display eligibility, capture and separately inspect frames.
8. Errors include identity/stage/reason; wrong profile, missing completion, invalid scope and unsafe close fail explicitly.

## Headless scale and safety

GameFrameworkTests must cover the complete validation contract, including:

- 1000 objects/10000 steps;30/60/120 movement partitions.
- 100 World changes,20 resets and20 surface cycles.
- Raw/initialized native admission, caught factory/constructor exceptions, allocation-free noexcept binder false rejection and native destroy bypasses; both recoverable admission failures unwind without lifecycle callbacks.
- Nested visitors, outer input validity and phase/thread/epoch expiry.
- Exact Inspect/Find result/state/borrow matrix: successful same-World Pending/Ending/Expired without borrow, compatible Ready with borrow, explicit invalid/foreign/live-type/scope errors and no stale-slot substitution.
- Accepted RequestDestroy then returned/throwing OnUpdate failure: Removed remains stable, the update error is independently reported, required Stop/Release run once and peers continue; control without prior removal yields UpdateFailed.
- Ready failure, candidate transition rollback and checked close/shutdown retention.
- Object/command/arena/visual/byte limits, generation saturation and terminal epoch reserves.
- Read-only observation matched to scope/device/surface; mocks prove only contract ordering.

The inventory runner discovers these targets. Do not use ad hoc passing binaries outside its source/artifact receipts.

## Signoff

Bind reports to final source/catalog/profile/artifacts. Separate Legacy regression, managed native logic, shipping input/content/lifecycle, visual inspection and resource retirement. Failed/Inconclusive/deferred legs never become Passed through a summary.

The baseline section records only pre-change executions. Final evidence must
name its actual source/profile/project/configuration and observed device facts.
Debug probes verify callback/input/content/scope witnesses. Shipping Release
omits debug diagnostics: its native suites verify behavior, while its live leg
records launch, OS actions, fresh capture and exit/process facts with counters
explicitly unavailable. Android force-stop is not evidence of final root cleanup;
replacement/reset and native checked-close tests supply their respective legs.
