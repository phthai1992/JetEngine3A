# Quickstart and Validation: Authored Worlds and Additive Levels

- Status: saved-startup MVP implemented and validated; reconciled 2026-11-05
- Scope: implemented US1 startup; later additive/recovery/resource/preload recipes remain conditional
- Related: [validation matrix](contracts/validation-contract.md), [source/CLI](contracts/authoring-format.md),
  [runtime](contracts/runtime-integration.md), [resources](contracts/resource-lifetime.md)

## What exists now

The repository contains accepted authority, the two concrete consumer proofs and
shared foundations, plus the saved-startup MVP: WorldLevelTool, semantic codecs,
constructor configuration, deferred atomic initial publication and the explicit
LevelStreaming profile. Both projects own Default/Alternate Worlds, Common,
RoomA/RoomB, sidecars and INI. Default starts Common + RoomA; Alternate starts
Common + RoomB. Additive controls, preload and final resource/device acceptance
remain later tasks. See [tasks](tasks.md), [foundation validation](foundation-validation.md)
and [US1 evidence](evidence/us1-startup.md) for actual completion and receipts.

This existing command checks the planning feature without requiring tasks:

```powershell
Set-Location 'D:/working/prj/GameEngineNative/JetEngine'
$env:SPECIFY_FEATURE_DIRECTORY = 'specs/012-world-level-streaming'
& ./.specify/scripts/powershell/check-prerequisites.ps1 -Json
```

Expected: feature 012, plan and Phase 0/1 documents are found. This is not a native
test pass. Local link/traceability checks and review of [requirements quality](checklists/requirements.md)
check documentation only; native acceptance is recorded separately in US1 evidence.

## Build prerequisites

- ADR-0025 accepted and the generated [tasks.md](tasks.md) implemented separately.
- Existing Windows toolchain and Android JDK/SDK/NDK prerequisites selected through
  their authored build graph; no dependency on Android tools for Windows generation.
- LevelStreaming profile/suites registered in both shared build/validation catalogs.
- WorldLevelTool built as a Framework host program with pinned toml++ notices;
  source/cooked examples validated through real project registries.
- Both projects have their own starter/config/assets and separate profile evidence.

## Author/cook scenario

Build the host tool with Scripts/Build/BuildWorldLevelTool.ps1. The sample already
has authored content: run validate. Use create-starter only in an empty project.
From the repository root:

```powershell
$worldTool = 'Binaries/HostTools/WorldLevelTool.exe'
# The populated sample uses validate; create-starter is for an empty project.
& $worldTool validate --project-root Projects/Sandbox
```

Expected: Config/DefaultEngine.ini selects Default.jetworld; Common provides its
explicit viewpoint, RoomA visible starter content, RoomB starts unloaded. Existing
destinations are rejected rather than overwritten. Repeat with ContentValidation's
own mesh/material identities. A project already populated by implementation fixtures
uses validate only; create-starter is not a destructive repair operation.

Build tooling cooks mesh/texture/material first, then invokes WorldLevelTool cook
with that manifest and merges definition/dependency records. Use multiple LevelStreamingCookSources/--asset-set namespaces and both shader recipes
to prove no fixed-output overwrite; preserve old single-source profile outputs.
Use at least nine bounded technical sets for the distinct-combination fixture
when needed: nine mesh/material choices plus definition assets still fit the
64-file package cap. Validate twice with
unchanged source to check byte/key/timestamp stability; corrupt source must leave
the previous successful package intact. The authoritative field/CLI definitions
are in [authoring-format.md](contracts/authoring-format.md); wire expectations are
in [cooked-content.md](contracts/cooked-content.md).

## Native/profile commands

These entry points accept LevelStreaming and isolate generated profile outputs.
Android binary/APK paths include the selected project. Intermediate/CMake paths
use LS/S and LS/C aliases for Sandbox/ContentValidation to fit Windows/Ninja limits.
Existing Legacy/PlayObjects selections keep their own factories and behavior.

```powershell
& ./Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile LevelStreaming

$levelWindows = @{
    Platform = 'Windows'; Configuration = 'All'; Scope = 'Native'
    Project = 'Sandbox'; CompositionProfile = 'LevelStreaming'
}
& ./Tests/Validation/run-validation.ps1 @levelWindows

$levelAndroid = @{
    Project = 'Sandbox'; Configuration = 'Debug'
    CompositionProfile = 'LevelStreaming'
}
& ./Scripts/Build/Android/BuildJetEngineAndroid.ps1 @levelAndroid
```

Repeat native/packaging checks for ContentValidation, Android Release, and existing
Legacy/PlayObjects profiles. Per-profile output paths and receipts must stay
isolated. Use the validation catalog's registered suites, not ad-hoc shell scripts
that can bypass header/ownership checks. Runtime/header migrations require both
native compiler graphs, even when a local headless test passed.

## Saved startup and later end-to-end observations

1. **V01..V04 / implemented startup**: Select default then alternate World in INI. Observe
   session initialized separately from World Ready; required initial levels start
   together. Invalid default reports failure without opening a different map.
2. **V05..V08 / later additive increment**: Keep Common Player reference/state. Load RoomB while A
   plays, explicitly choose placement/viewpoint if desired, unload A. Common and B
   continue with the same World. A's dynamic population also ends; persistent
   unload is rejected.
3. **V09..V11 / preload and presentation**: Preload B with zero constructors/hooks,
   activate, hide/show without stopping update or rewriting member visibility.
   Preload during an Active/pending Active load does not downgrade it.
4. **V12..V16, V22..V26 / recovery**: Inject bad type/config, late completion,
   constructor/hook/ready error and retained unsafe cleanup. Verify exact callback
   pairing, no automatic failure retry, per-slot intent and stale-view matrix.
   In worldless safe failure, session status and explicit World recovery work.
5. **V17..V21 / resources**: Hold an old packet and a real incomplete GPU fence;
   remove A while B shares content. Run >=100 cycles across >64 historical tuple
   combinations with <=64 catalog entries. Final trim/drain leaves exactly the
   Common fixture's declared retained resources; caps never reset prematurely.
6. **V19..V20 / packaging/surface**: Inspect full PC/APK dependency closure,
   including RoomB. Recreate the Android surface during preparation/play and
   observe unchanged gameplay identities but new display qualification.

Store timings, current/peak reservations, generations, request/callback census,
profile hashes and package membership with evidence. Mark unavailable hardware,
unobserved surface recreation or incomplete fence evidence explicitly, not Passed.

## Current foundation evidence

[Foundation validation](foundation-validation.md) records T007–T026 completion and actual native execution on user-selected MuMu instance 12 (Android15, API35, serial127.0.0.1:16768, ADB5061). The existing runner prepares project prototype binaries before suites. Run generated-output Fixtures separately from native build matrices. Phase 3 registers LevelStreaming for saved startup; the remaining additive/recovery/resource/preload scenarios above still require their later increments.
