# Feature 014 runtime mutation checkpoint

Scope: T032–T037, 2026-11-07. This is the US2 implementation checkpoint,
not complete component lifecycle or feature acceptance.

RequestRemoveComponent/RequestRemove preflight the finite target set and reserve
the shared command allowance before Ending. Removal immediately disables ordinary
authority and actual/desired updates, fixes the first cause and cancels Pending
preparation/queued topology. Repetition is AlreadyEnding. No hook runs on an
Add/Remove/Find/Use caller stack. Scene RejectChildren preserves the graph;
Cascade includes current and Pending descendants atomically, preserving peers,
owner and the reserved root. No resource limit or native phase changed.

Idle managed drains also handle component-only endings on live owners. Stop
cascades finish before Release, including peers already visited in a prior pass.
Entered Prepare pairs with Release and successful Start with Stop. Non-root
Entities detach child-first; only owner detach destroys the root Entity. Native
destruction remains queued for existing safe points. Retiring keys/bytes remain
reserved while the native identity still resolves. Reaping verifies the owner
generation and linked membership, then clears commands/topology before pool reuse.
Owners cannot be reaped ahead of their retained component records.

Desired update flags apply at BeginFrame. Updates use the frozen creation sequence
and stable owner-local order, independently of owner updateEnabled; removed peers
are skipped. Zero-delta boundaries still advance lifecycle and native cleanup.

The three previously guarded removal/access oracles now execute unconditionally.
Additional tests cover Pending cancellation, atomic capacity rejection, root
rejection, scene cascades, Retiring key retention before native flush, deferred
update flags, self-removal in Prepare/Start/Update, Stop-induced removal, nested
Borrow.Use exception unwinding and wrong-thread removal. The 100-cycle test checks
real native slot reuse with changed generations, stale Expired refs, unchanged
native bytes/object/Entity census and no owner restart. Constructor exceptions
(ordinary and bad_alloc) and native binder rejection restore key/bytes/commands
without publishing a ref; the binder itself is noexcept, so no throwing binder
is fabricated. Positive/expected-failure ordinary-header probes retain native
and private-binding/destruction-authority exclusions.

## Validation record

Raw attempts remain under ignored Saved/Validation/014/us2-mutation. The initial
windows-red-a1 failed compilation as expected because RequestRemoveComponent was
absent. windows-debug-a1 failed host-tool compilation on private component state
access; windows-debug-a2 failed native compilation on a private Reap call in the
new test. Both access errors were corrected using existing public/private-owner
interfaces. These attempts remain Failed and executed no behavior tests.

dev-tests-a1 independently passed 171/171 with the generated cooked-fixture
environment. It is a development run, separate from official receipts below.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a3 | Passed: GameFramework 171/171, Runtime 147/147, Combined 206/206 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: GameFramework 171/171, Runtime 136/136, Combined 195/195 |
| Windows ordinary public headers and positive/expected-failure controls | Passed: 107/107 |
| Android ordinary public headers and positive/expected-failure controls | Passed: 107/107 |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a, android-build-a3 | APK and all native targets compiled; child process exit=0; Execution=NotRun |
| Foundation boundary and negative fixtures | Passed |
| Module dependencies | Windows and Android Passed; Windows negative fixtures Passed; standalone compiler extraction NotRun |
| Documentation | Passed: 356 first-party pages and 21 documentation tests |

Both Windows selections built both project applications and passed their required
compiler-includes extraction. Every formerly guarded removal test is included
in the 171 GameFramework cases. Reports and their observed artifacts/header logs
were archived with Save-JetValidationSnapshot before subsequent native builds.
Android's APK plus selected GameFramework, public-contract, Runtime and Combined
binaries were copied and hash-verified in snapshot-android-build-a3. The
android-build-a3.json record binds source fingerprint, catalog, build log and
artifacts and explicitly records Execution=NotRun. Android compiled the unchanged
static layout/budget guards; no device-side sizeof output is inferred.

Android build attempts a1/a2 produced complete success summaries and artifacts,
but their outer PowerShell invocation reported exit 1 after SDK warnings on
stderr. They are not used as passing invocation receipts. Attempt a3 explicitly
captured the child LASTEXITCODE=0 before exiting; its raw log, exit record and
artifact record are retained. The SDK XML/API-level and upstream macro warnings
remain visible; no toolchain/build-policy change was made. No Android target was
selected, installed or executed.

Actual MSVC layouts remain ComponentRecord=160, SceneMutationRecord=32, owner
Record=576, Command=8, AccessKey=104 and arrays=2851840. Debug adapter=10616,
RequestedBytes=2862456; Release adapter=10608, RequestedBytes=2862448. Application
is 7744 on both, below the unchanged 4194304 metadata cap. These are accounted
requested bytes, not allocation/process peaks.

## Repeat commands and receipt provenance

Use new output directories; builds sharing generated roots run sequentially.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us2-mutation/windows-debug-a3"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us2-mutation/windows-release-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/us2-mutation/contracts-android-a1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android -CompositionProfile LevelStreaming -Project Sandbox
python Tests/Documentation/verify-documentation.py
python -m unittest discover -s Tests/Documentation -p 'test_*.py'
git diff --check
~~~

SHA-256 values bind the original receipts, independently of later editorial
task/evidence updates. Those updates do not change the native build fingerprint.

- windows-debug-a3/Windows-Debug/report.json: `9F9AA4FBC018345293FB28271A4641E8C2D6D7EBE36EEBA33C9D388CBC583B85`
- windows-debug-a3/Windows-Debug/snapshot.json: `C9F767C85A5518349EE33A52412A55ACF3F65DD9C1A5FFAD5FB84A59F804C1C8`
- windows-release-a1/Windows-Release/report.json: `566A3ABBEE951486477DADDF7B750CBC9337B81644900AF609B41D72C296407F`
- windows-release-a1/Windows-Release/snapshot.json: `152ADF8A8A968CCC6B5DED0C647C9FB48C8944B68807750993D8D6485CF8AFCD`
- contracts-android-a1/Android-contracts.json: `6515B960024DB4188D77F4EB701405C2118DE6756B9E00CA8D80D83D06AC5B5B`
- android-build-a3.json: `68765EC7180A33A0EF398A464F91E7AA7189B147AEC82EC0331CFAC9659A4523`

Pre/post-execution extension inspection found hooks: {}; no hook dispatch was
required. Checklist markers and accepted ADR history were not changed.

## Scope limits

US3 still owns comprehensive startup rollback, hook-failure/unsafe-close retry,
whole-Level/session failure and terminal-exhaustion acceptance. Checked reparent,
mesh/camera adapters, Level-v3, copied component statistics and real production
observations remain their later tasks. Native tests and compilation are not
device/GPU/production evidence. No feature closure or physical ARM64 runtime
acceptance is claimed. Original T026–T031 evidence and authored spec clarification
remain unchanged; generated outputs stay ignored.
