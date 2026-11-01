# Validation

run-validation.ps1 resolves the shared target inventory and writes artifact,
source, catalog, configuration, profile and toolchain evidence under Saved.
Scope Native builds/runs every declared native suite. Windows supports Debug,
Release and Automation; Android supports Debug and Release. Android execution
requires the explicitly authorized device serial and DeviceKind. MuMu evidence
never becomes physical ARM64 evidence.

Examples from the repository root:

```powershell
Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native
Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu
Tests/Integration/input-production-windows.ps1
Tests/Integration/input-production-android.ps1 -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu
```

The production input scripts use the real app/foundation producer and game.
They correlate native source, normalized/committed sample and game-authored
effect, then deliberately drop translation while the same source still fires.
Desktop injection targets the app window; Android injection traverses the OS
InputDispatcher/AInputQueue on the actual app display. Diagnostic environment
or properties are restored. Android uses Debug raw-present diagnostics and
does not claim Release/default-present or Home/surface acceptance.

For a dedicated ADB daemon, set ADB_SERVER_SOCKET=tcp:localhost:5061 before the
native runner and connect the authorized serial through that daemon. The
production Android script accepts -AdbServerPort5061 explicitly. Do not start
competing device-mutating scenarios on the same emulator/device.

-SkipBuild requires the exact source/configuration/artifact/fixture receipt;
it refuses stale results. Real MSVC/Ninja include dependencies are required.
Android shipping CMake caches live under Intermediate/Android/NativeShipping
so generation of another configuration does not erase compiler evidence.
Fixtures, native suites and real device scenarios are separate acceptance legs.
P1/Device scope remains non-passing until every required milestone leg is closed.

Native production content: Tests/Integration/content-production-windows.ps1 and
content-production-android.ps1 -DeviceSerial <serial> -Project Sandbox (or
ContentValidation) -ExerciseLifecycle. Android reports the actual bridge/device
facts, same-process replacement/reset witnesses, APK/profile hashes and a native
capture. MuMu launches the owned test app on display0 to avoid virtual-display
capture ambiguity; display capture uses its mapped physical ID. VisualStatus
stays Pending until the image is inspected. Resource samples are checked against
the fixed CPU/GPU/retiring/upload caps by ContentBudgetEvidence.ps1. Separate GPU
production probes prove pending-fence retention, split upload and exact recovery.

Run fixtures sequentially with generation/builds. Generated-output checks also
require an unchanged authored tree during their snapshot interval. The cooker
host tool is Windows-only metadata even when preparing Android content; its
runtime consumers never link Programs. Package checks require all four common
UnlitColor/UnlitTextured shader stages and the Android cooked-platform profile.

run-validation.ps1 accepts -Project Sandbox or ContentValidation. Windows builds
both application targets in the shared solution; Android selects and inspects
the requested APK. Build receipts record the selected project and SkipBuild
rejects a receipt from another project. Run both Android selections for T079.

Source fingerprints use ordinal path order so Windows PowerShell and pwsh
compute identical build/device bindings. test-evidence.ps1 checks both available
runtimes. Culture-dependent ordering previously rejected otherwise current
Android receipts; this was a harness mismatch, not missing device execution.

-P1/-Device scopes require -MilestoneEvidencePath: a reviewed schema1 bundle
with the current source/profile, every declared story/device leg Passed and
hash-bound evidence files. Referenced JSON reports must pass, match source and
have completed visual inspection when applicable. Missing, deferred, stale or
changed evidence fails; native suite success alone cannot certify P1. P2 uses its own declared P2RequiredLegs and cannot pass through a P1 bundle.

## P2 contribution tools

export-module-views.ps1 generates Mermaid/status Markdown and JSON from the same
catalog used by native builds. Source presence is not behavioral acceptance. The
lint requires resolvable ownership, contract, errors and Accepted-decision-backed
compatibility sections. -RunFixtureTests rejects missing/wrong owner, missing
contract/error/compatibility and broken links; it uses isolated output fixtures.

Probes/DiagnosticSoakProbe.cpp and build-diagnostic-soak.ps1 reproduce bounded
Core retention/export process tests. Pass1800 to run30 wall-clock minutes;0 is
only a smoke run. Android standalone probes use installed NDK29/API31/static
libc++, while catalog tests retain their existing toolchain. Device execution is
only against explicitly selected MuMu12/127.0.0.1:16768 through daemon5061.
Soak CPU probes are not full-frame GPU/thermal/battery or physical ARM evidence.
PreparationRaceProbe records actual sanitizer capability failure separately from
functional/race oracles; never relabel unsupported execution as Passed.

## Live P2 execution

run-validation.ps1 -Scope P2 -Platform All -DeviceSerial 127.0.0.1:16768
-DeviceKind MuMu -P2DurationSeconds 1800 executes Windows then Android live
applications sequentially. Supply spaces between parameter names and values.
A shorter duration is smoke only. run-p2-live.ps1 restores only its own environment/
properties and stops only its own application. assess-p2-live.ps1 evaluates the
saved cadence/GPU/RSS/duration measurements; callback wall can prove a CPU upper
bound when under budget but cannot prove CPU execution exceeded budget when over.
The P2 milestone stays Inconclusive until all required workload/lifecycle/race/
selected-device gates have matching evidence. No old failure is relabeled.

test-p2-live-evidence.ps1 provides nine deterministic synthetic positive/negative
controls and checks input report immutability. Live collectors archive their
actual executable/APK before the run and reject existing report directories;
the P2 driver also refuses to replace an existing summary. Negative controls use
an unauthorized serial/missing bundle to prevent device work even if guards regress.
With -MilestoneEvidencePath, Scope P2 checks
a reviewed current-source/profile bundle with every P2RequiredLegs entry and
immutable evidence hashes; raw live capture alone remains partial. Historical
Failed/Inconclusive reports are supporting limitations, never Passed gate input.
Optional bundle Artifacts bind supporting raw bytes independently of their
historical status. Changed supporting data rejects the bundle; only explicit
Passed reviewed leg reports satisfy gates. test-evidence.ps1 covers this guard.
