# Level-centric management: executable quickstart

The implementation is available under accepted ADR-0026. Phases 1-8 are verified;
Phase 9 records final same-source acceptance separately. Run commands from the
repository root in PowerShell. Use fresh ignored output directories; receipts and
generated packages are immutable evidence, not authored content.

## Startup and packaging

Both shipped projects use Project.psd1 schema 3 and this startup form:

```ini
[Levels]
GameDefaultLevel=Content/Levels/DefaultEntry.jetlevel
```

EditorStartupLevel is optional and independently validated. AdditionalLevelRoots
packages manually selectable Levels, including those initially unloaded. A direct
Level package has manifest schema 2, StartupLevel/LevelRoots and zero required
WorldDocument records. Never put a Level ID into a World-named identity field.
Level-v1/explicit World-root compatibility and eager Legacy/PlayObjects remain.

Cook and check the actual project package without modifying authored inputs:

```powershell
$repo = (Get-Location).Path
$out = 'Saved/Quickstart/Sandbox'
Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot $repo -Project Sandbox -Platform Windows -OutputDirectory "$out/reference"
$checker = Scripts/Build/BuildAssetCooker.ps1 -Target SandboxLevelStreamingContentCheck
& $checker "$out/reference" --level-roots-only
```

Changing only GameDefaultLevel and recooking selects another screen. Missing,
excluded or conflicting defaults fail explicitly, without a fallback population.
The normal launcher still creates one native World; users need no World wrapper.

## One Level, no extra Common asset

This isolated starter uses the real project's technical inputs/metadata, with one
new main Level and no authored World/Common Level. Original project files remain
untouched. Run after the preceding cook, using a fresh `$out` directory.

```powershell
$starter = "$out/starter"
New-Item -ItemType Directory -Force "$starter/Content" | Out-Null
Copy-Item Projects/Sandbox/Content/Source "$starter/Content" -Recurse
$metadata = [IO.File]::ReadAllText((Resolve-Path Projects/Sandbox/Project.psd1))
$metadata = [regex]::Replace($metadata, 'AdditionalLevelRoots\s*=\s*@\([^)]*\)', 'AdditionalLevelRoots=@()')
[IO.File]::WriteAllText((Join-Path (Get-Location) "$starter/Project.psd1"), $metadata)
$manifest = Get-Content "$out/reference/manifest.json" -Raw | ConvertFrom-Json
$mesh = @($manifest.Assets | Where-Object Kind -eq 1)[0].Id
$material = @($manifest.Assets | Where-Object Kind -eq 3)[0].Id
$tool = Scripts/Build/BuildWorldLevelTool.ps1
& $tool create-starter --project-root $starter --mesh-id $mesh --material-id $material
& $tool validate --project-root $starter
Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot $repo -Project Sandbox -ProjectRoot $starter -Platform Windows -OutputDirectory "$out/starter-cooked"
& $checker "$out/starter-cooked" --level-roots-only
```

The starter has its explicit camera and visual; an empty Level has neither. New
projects supply their own normal module/factory metadata. This example copies
Sandbox's metadata solely to exercise its real codecs in an isolated tree. The
registered `documented starter` native cases open each project's sole cooked Level
through its actual factory, proving no extra World/Common asset is needed.

Create an empty selectable screen, then edit only the copied INI to select it:

```powershell
& $tool new-level --project-root $starter --path Content/Levels/Empty.jetlevel --name Empty
[IO.File]::WriteAllText((Join-Path (Get-Location) "$starter/Config/DefaultEngine.ini"), "[Levels]`nGameDefaultLevel=Content/Levels/Empty.jetlevel`n")
Scripts/Build/CookLevelStreamingContent.ps1 -RepositoryRoot $repo -Project Sandbox -ProjectRoot $starter -Platform Windows -OutputDirectory "$out/empty-cooked"
& $checker "$out/empty-cooked" --level-roots-only
```

## Use the same manager from either gameplay base

Acquire `GetLevelManager()` inside each supported PlayGame or PlayObject callback.
Retain inert request tokens/snapshots, and observe results on later callbacks:

```cpp
// One supported callback, once when this intent is needed:
auto levels = GetLevelManager();
auto request = levels.PreloadStreamLevel(roomAsset);
if (!request) return request.result;
pending_ = request.operation;

// A later callback reacquires access:
auto current = GetLevelManager();
PlayLevelStatus status;
auto result = current.RequestStatus(pending_, status);
if (!result) return result;
if (status.state == PlayContentState::Succeeded) {
    // Advance the game's own state once; do not issue a frame-by-frame open loop.
}
```

LoadStreamLevel activates retained configuration without decoding again;
UnloadStreamLevel discards Loaded data or closes only the target additive cohort.
Preload creates no gameplay population, never demotes Active/pending Active and
rejects pending unload. GetLevel has no instance view for Loaded data. SetLevelVisible
queues the existing extraction gate; hidden members keep updating and retain their
individual visibility flags. OpenLevel replaces every old population in a fresh
World, including same-main reopen; session game state survives ordinary main opens.

The manager expires at outer callback return and never rebinds to a new World.
Cleanup/Configure/construction/outside-invocation access rejects. Candidate commands
stage until publication or cancel on rollback; lookup/visibility are own-only.
Safe worldless game frames support explicit opening recovery and copied status.
The ordinary compiler contracts instantiate every operation for both bases; real
project suites exercise the same manager through W/S/Space/A/D controls.

## Guarded migration of a World-root project

The shipped projects are already migrated. This runnable integration scenario
creates separate old-mode copies, uses fresh entry destinations, performs dry-run,
staged real-codec validation and guarded apply, then checks rejection/recovery while
preserving original source Worlds and leaf IDs:

```powershell
Tests/Integration/level-migration.ps1 -OutputDirectory Saved/Quickstart/migration
```

Its saved per-project mapping, plan, stage/validation.json and journal are reviewable.
The real CLI protocol executed by the helper is shown below; the variables refer
to its isolated paths, not to an instruction to replay a committed journal:

```powershell
& $tool migrate-project --project-root $legacy --mapping $mapping --dry-run --out $plan
$validation = Scripts/Build/PrepareLevelMigration.ps1 -Project Sandbox -ProjectRoot $legacy -Plan $plan -OutputDirectory $stage
& $tool migrate-project --project-root $legacy --mapping $mapping --apply --plan $plan --validation $validation --journal $journal
```

Recovery is explicitly `--resume <journal>` or `--rollback <journal>` with the
project root. Conflicting user edits stop recovery. Missing/stale validation or
changed preimages reject before source publication. No source World/Common/leaf
file is implicitly deleted by this workflow.

## Native, package and production verification

Repeat these commands for Sandbox/ContentValidation and all three profiles
(Legacy, PlayObjects, LevelStreaming), serially. Windows All means
Debug/Release/Automation; Android All means Debug/Release on the selected MuMu.

```powershell
Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -OutputDirectory Saved/Quickstart/native-windows
Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -DeviceSerial 127.0.0.1:16768 -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory Saved/Quickstart/native-android
Tests/Validation/run-validation.ps1 -Platform Windows -Scope Fixtures -Project Sandbox -CompositionProfile LevelStreaming -OutputDirectory Saved/Quickstart/fixtures-windows
Tests/Validation/run-validation.ps1 -Platform Android -Scope Fixtures -Project Sandbox -CompositionProfile LevelStreaming -OutputDirectory Saved/Quickstart/fixtures-android
```

After matching LevelStreaming Debug build receipts exist, run real production
workloads and separate lifecycle captures; repeat Android for ContentValidation:

```powershell
Tests/Integration/level-streaming-production-windows.ps1 -OutputDirectory Saved/Quickstart/production-windows
Tests/Integration/level-streaming-production-android.ps1 -Project Sandbox -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu -AdbServerPort 5061 -OutputDirectory Saved/Quickstart/production-android-Sandbox
Tests/Integration/level-streaming-production-windows.ps1 -Lifecycle -OutputDirectory Saved/Quickstart/lifecycle-windows
Tests/Integration/level-streaming-production-android.ps1 -Lifecycle -Project Sandbox -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu -AdbServerPort 5061 -OutputDirectory Saved/Quickstart/lifecycle-android-Sandbox
```

The scripts manage diagnostic controls and restore flags. Lifecycle mode captures
real preparation/play render-target reloads, same-process session reset, rejection
of old manager/token access and checked shutdown. It uses an application-root-owned
negative-access probe, never a gameplay singleton. These mechanisms do not claim
physical hardware or an OS TERM/INIT event. Resource caps stay unchanged.

Final acceptance requires archived matching source/catalog/profile/package hashes,
all scenarios/oracles and actual observations. Earlier phase receipts and successful
compilation alone do not replace final native/production/lifecycle runs.
