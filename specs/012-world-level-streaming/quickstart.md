# Quickstart and Validation: Authored Worlds and Additive Levels

- Status: complete; Phase 8 Windows/MuMu acceptance closed 2026-11-05 under the requester's confirmed scope
- Scope: US1/US2/US3/US4/US5 implemented and accepted on Windows/MuMu; physical hardware is not required
- Related: [validation matrix](contracts/validation-contract.md), [source/CLI](contracts/authoring-format.md),
  [runtime](contracts/runtime-integration.md), [resources](contracts/resource-lifetime.md)

## What exists now

The repository contains accepted authority, the two concrete consumer proofs and
shared foundations, plus the saved-startup MVP: WorldLevelTool, semantic codecs,
constructor configuration, deferred atomic initial publication and the explicit
LevelStreaming profile. Both projects own Default/Alternate Worlds, Common,
RoomA/RoomB, sidecars and INI. Default starts Common + RoomA; Alternate starts
Common + RoomB. Both projects have a Common Player and distinct authored RoomB
content. Declared-slot additive controls and session-level World recovery are implemented;
US5 resource/package and selected Windows/MuMu GPU observations are validated;
preload/visibility are implemented; the requester confirmed MuMu completes Android acceptance. See [tasks](tasks.md), [foundation validation](foundation-validation.md)
and [US1 evidence](evidence/us1-startup.md), [US2 evidence](evidence/us2-additive.md)
for earlier increments. Final same-source results are [Windows](evidence/native-windows.md),
[Android/MuMu](evidence/native-android.md), [quickstart/production](evidence/quickstart.md),
[measurements](evidence/performance-memory.md) and [traceability](evidence/traceability.md).
See [feature closure](closure.md): T113 is complete; physical-device testing is not required by the requester.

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
On Windows PowerShell with scripts disabled, start a process with
`powershell -NoProfile -ExecutionPolicy Bypass -File <script> ...`; no machine-wide
execution-policy change is required.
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

# Execute arm64 native suites on the explicitly selected MuMu (not a phone).
& ./Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -DeviceSerial '127.0.0.1:16768' -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory Saved/Validation/repeat-012/ASL
```

Repeat native/packaging checks for ContentValidation, Android Release, and existing
Legacy/PlayObjects profiles. Per-profile output paths and receipts must stay
isolated. Use the validation catalog's registered suites, not ad-hoc shell scripts
that can bypass header/ownership checks. Runtime/header migrations require both
native compiler graphs, even when a local headless test passed.

## Saved startup, additive play and later observations

1. **V01..V04 / implemented startup**: Select default then alternate World in INI. Observe
   session initialized separately from World Ready; required initial levels start
   together. Invalid default reports failure without opening a different map.
2. **V05..V08 / implemented additive increment**: Keep Common Player reference/state. Load RoomB while A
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

[Foundation validation](foundation-validation.md) records T007–T026 completion and actual native execution on user-selected MuMu instance 12 (Android15, API35, serial127.0.0.1:16768, ADB5061). The existing runner prepares project prototype binaries before suites. Run generated-output Fixtures separately from native build matrices. Phase 3 registers LevelStreaming for saved startup; Phase 4 adds declared-slot additive/selective-close behavior; recovery/resource/preload
scenarios are recorded in their respective evidence summaries.

## Additive sample controls (LevelStreaming)

Both real project profiles keep a Player and its state in Common. On a published
World, the sample Player interprets these physical key presses through the normal
committed input snapshot:

| Key | Operation |
|---|---|
| W | Preload RoomB data without constructing gameplay objects. |
| S | Cancel/discard or unload RoomB. |
| A / D | Hide/show RoomB at a later WorldTransition, preserving member flags and updates. |
| Space | Activate retained RoomB data or load RoomB alongside Common and RoomA. |
| Down | Create a pending dynamic RoomA child, then queue RoomA unload. |
| Up | Reload RoomA as a fresh instance. |
| Left | Explicitly create/select a RoomB viewpoint. |
| Right | Unload RoomB; its selected viewpoint clears, with no automatic replacement. |

Requests take effect at a later WorldTransition. Common Player identity, score
and World time survive the additive operations. Diagnostic action rows record
Player identity/state and the request result. Rejected interactive requests stay
local. Default/Alternate now both have actual room content; Legacy/PlayObjects
still select their own eager game factories.

## Saved World recovery (US4)

Inside PlayGame.OnFrame, StartupStatus(out) reports Preparing/Ready/Failed even
when GetWorld() is empty. RecordDiagnostic and OpenWorld(includedAssetId) are
available in that safe session-only scope; RequestStatus(token,out) polls both
World and Level requests. Successful request receipt means queued intent.
A failed revision stays latched until a new explicit request.

OpenWorld takes a packaged World AssetId, validates all destination initial plans
while the current population keeps running, then closes the old World before
constructing the replacement. Old-World Level requests reject during preflight.
A safe preflight failure preserves that World and reopens its Level request seat.
A failure after irreversible close cannot restore the old population.

Candidate-origin requests wait for commit and a later WorldTransition; rollback
cancels their tokens. Normal views expire at logical close; cleanup views expire
on callback return. No copied value pins provider/source ownership.

If native cleanup cannot certify release, ordinary frames and publication stop.
The native session owner calls RetryContentCleanup explicitly after correcting
the blocking condition. Retry drains ownership and skips author hooks already
attempted; it never substitutes a successful request receipt for release safety.

The deterministic native suites cover local author errors separately from retained
cleanup, source/factory failures, stale access, request saturation and real cooked
travel in both projects. They use NullGraphicsDevice; GPU/fence/surface and
physical-device acceptance remain separate from these lifecycle checks.

[US4 validation evidence](evidence/us4-recovery.md) records the completed Phase 5
Windows/MuMu matrix, source/profile hashes, failure dispositions and remaining
resource/device limits. US5 and US3 delivery is recorded below; Phase 8 final acceptance remains separate.

## Shared resource/package validation (US5)

Both projects include nine technical sets and a Resources packaging World, keeping
the default INI and ordinary play unchanged. Each selected catalog has 34 entries
and two shader recipes. Build the LevelStreaming profile, then run the two
project-owned LevelStreamingContentCheck executables against a cooked root (or
the native runner's JETENGINE_COOKED_FIXTURES environment). They use actual codecs
without constructing gameplay.

After matching native build receipts exist, run
Tests/Integration/level-streaming-production-windows.ps1 and
Tests/Integration/level-streaming-production-android.ps1. Android selects Project,
DeviceSerial, DeviceKind=MuMu and AdbServerPort=5061. These diagnostic-only workloads
run 120 cycles/81 combinations, retain two real packet leases and explicitly trim
to Common. They set/restore their listed debug properties and do not repoint
Legacy/PlayObjects. The source/fence/surface/package/native receipts and exact
reproduction scope are in [US5 evidence](evidence/us5-resources-packaging.md).

MuMu's observed surface mechanism is real Foundation RenderTargetChange, not a
claim about OS ANativeWindow TERM/INIT or physical devices. Those remain unobserved
limitations outside the approved Windows/MuMu acceptance scope, not closure gates.
Preload/visibility is implemented and validated through T105; see the Phase 7 evidence.

## Data-only preload and presentation (US3)

Use W, wait for LevelStatus(room_b)=Loaded, then Space to activate or S to
discard. Loaded retains charged validated configuration and definition/dependency
demands without native entities or gameplay hooks; GetLevel cannot issue an
instance view. A repeated preload returns AlreadyAtTarget at Loaded/Active, joins
a pending Active request with Coalesced, and rejects pending/committed unload.
Activation reuses the retained configuration without another codec decode.

A/D queues RoomB visibility. Extraction observes the change at the next
WorldTransition; individual member visibility, update counts, transforms and
lifecycle are preserved. Viewpoint selection remains explicit. Native tests
distinguish extracted items from actual GPU rendering; MuMu evidence identifies
emulator provenance. Phase 7 receipts are recorded in
[US3 evidence](evidence/us3-preload-visibility.md). Final contribution acceptance
is recorded in [Phase 8 evidence](evidence/traceability.md) for the approved Windows/MuMu scope.

## Full contribution matrix and production commands

Run configurations for each profile/project serially: host tool outputs are shared.
Use a fresh evidence root; never overwrite an existing production receipt. Windows
builds both applications, but Android must build/execute each project selection.

```powershell
foreach ($project in @('Sandbox','ContentValidation')) {
    foreach ($profile in @('Legacy','PlayObjects','LevelStreaming')) {
        & ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native -Project $project -CompositionProfile $profile -OutputDirectory "Saved/Validation/repeat-012/Windows-$project-$profile"
        if ($LASTEXITCODE -ne 0) { throw 'Windows validation failed' }
    }
}
# Only after Windows completes, repeat all six selections on MuMu.
foreach ($project in @('Sandbox','ContentValidation')) {
    foreach ($profile in @('Legacy','PlayObjects','LevelStreaming')) {
        & ./Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -Project $project -CompositionProfile $profile -DeviceSerial '127.0.0.1:16768' -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory "Saved/Validation/repeat-012/Android-$project-$profile"
        if ($LASTEXITCODE -ne 0) { throw 'Android validation failed' }
    }
}
& ./Tests/Validation/run-validation.ps1 -Platform All -Configuration Debug -Scope Fixtures -CompositionProfile LevelStreaming -OutputDirectory Saved/Validation/repeat-012/fixtures

& ./Tests/Integration/level-streaming-production-windows.ps1 -OutputDirectory Saved/Validation/repeat-012/production/windows
& ./Tests/Integration/level-streaming-production-android.ps1 -Project Sandbox -DeviceSerial '127.0.0.1:16768' -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory Saved/Validation/repeat-012/production/android-sandbox
& ./Tests/Integration/level-streaming-production-android.ps1 -Project ContentValidation -DeviceSerial '127.0.0.1:16768' -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory Saved/Validation/repeat-012/production/android-contentvalidation
```

Registered fixture checks execute authoring/default/invalid-config/identity,
deterministic cook/closure/atomic-failure and real-codec checks without editing
the populated projects. Native suites inject recovery, unsafe close, delayed
completion, reset/shutdown and preload/visibility cases. Production probes exercise
real backend uploads, held packets/fences and 120 cycles/81 combinations. Their
receipts include monotonic request/prepared/outcome timings, plan/native/metadata
samples, CPU/GPU/IO service peaks and packet storage. Post-prepared time includes
activation/settlement/plan release; sampled maxima are not process-heap peaks.

An Android Foundation RenderTargetChange is not OS native-window TERM/INIT.
The required MuMu surface/reset/shutdown events have actual receipts. The requester
confirmed MuMu is sufficient, so physical hardware and a separate OS TERM/INIT
event are not closure prerequisites for this delivery. They remain unobserved,
never relabelled Passed. Compilation or installation alone cannot replace the
required actual observations. The read-only checklist describes requirement quality only.
