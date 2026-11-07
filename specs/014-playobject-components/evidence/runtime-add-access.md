# Feature 014 runtime-add and access checkpoint

Scope: T026–T031, 2026-11-07. This is a partial US2 checkpoint, not feature closure.

Ordinary component Add uses the shared owner/component command buffer and
creation/boundary counters. Admission reserves before constructors and copies the
key/settings. Delayed candidate work retains its reservation until a permitted
published boundary. The managed OnTick freezes the eligible sequence/boundary,
then advances ordinary component Prepare/Start before game OnFrame. Callback-created
work waits for a later cohort. Zero-delta ticks advance lifecycle without updates;
owners are not restarted. Scene additions bind separate parented Entities at Prepare.
No EngineRuntime phase, module edge, Forge capability or resource ceiling changed.

Reference/GetOwnerRef/GetKey copy bound identities/keys without command authority.
FindOwner remains Ready-only, including during initial component Start. Component
World/Level/input/manager facades and their derived Level/owner borrows preserve
the receiver's identity and callback epoch. Validation intersects captured and
outer component/owner identities, plus every active nested borrow issuer. Private
call-stack guards retain those intersections without heap allocation, TLS or new
arena scopes. Wrong-thread checks precede mutable provider access.

T026 and T027 tests were written before implementation. Their active cases cover
cohorts from Prepare/Start/Frame/Update, constructor-free rejection, shared delayed
command reservation, dynamic scene parent/child binding, Pending owner lookup,
Ending component/owner authority, nested visitors, derived facades, expired epochs,
forged hints/identities and wrong-thread use. Source registration was advanced from
T036 only as needed to compile/run these checkpoint tests. T036 remains incomplete.

Three authored removal oracles remain under JET_COMPONENT_REMOVAL_CONTRACT_TESTS:
self/peer invalidation without cleanup on the visitor stack; retained keys and
100 same-key Ready/use/remove/reap cycles with stale refs and final census; public
self-removal followed by saved/reacquired owner/game/World/Level/input/manager use.
T032–T034 must implement removal/reaping and T036 must enable these cases. They
are not executed or counted as Passed here. Active access tests use explicit
private Ending-state controls, not a simulated public removal success.

RequestRemove remains Unsupported. Complete runtime removal/reaping, update
traversal, candidate rollback/failure/close containment and US2 acceptance remain
T032 onward. No device execution or complete component-runtime acceptance follows
from this checkpoint.

## Validation record

Raw attempts are retained under ignored Saved/Validation/014/us2-slice.
windows-red-a1 and windows-a1 failed compilation of the new wrong-thread test on
the pinned MSVC 14.29 nested-capture path. The thread body was moved outside the
nested visitor; no toolchain/build policy was changed. These remain Failed and
did not execute behavior tests. dev-build-a2 then built and dev-tests-a2 passed
156/156 with the harness cooked-fixture environment. dev-build-a3 also compiled
the additional derived-facade and owner-identity controls. Development runs do
not replace the official validation receipts below.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a2 | Passed: GameFramework 158/158, Runtime 147/147, Combined 206/206 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: GameFramework 158/158, Runtime 136/136, Combined 195/195 |
| Ordinary public headers / positive and expected-failure controls | Passed: Windows 107/107; Android 107/107 |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a | APK and all native targets built; static layout/budget assertions compiled; Execution=NotRun |
| Foundation boundary and negative fixtures | Passed |
| Module dependencies | Passed for Windows and Android; Windows negative fixtures Passed; standalone compiler extraction NotRun |
| Documentation and whitespace | 355 first-party pages, 21 documentation tests and git diff --check Passed |

Both Windows selections built both project applications. Their compiler-includes
extraction also Passed; the standalone dependency checks above do not claim that
extraction. The three guarded removal cases are excluded from the 158 executed
GameFramework cases. Windows Debug/Release reports and exact observed artifacts
were archived with Save-JetValidationSnapshot before subsequent builds. Android's
APK and selected GameFramework/Runtime/Combined/ordinary-contract binaries were
copied and hash-verified in snapshot-android; android-build-a1.json binds their
source/build log and explicitly records Execution=NotRun. A failed first attempt
to construct that snapshot command parsed no script and changed no artifacts;
the corrected process-local PowerShell command completed and verified every copy.

Actual MSVC layouts: ComponentRecord=160, SceneMutationRecord=32, owner Record=576,
Command=8, AccessKey=104 and arrays=2851840 on Debug and Release. Debug adapter=10616
and RequestedBytes=2862456; Release adapter=10608 and RequestedBytes=2862448.
Application=7744 on both configurations. The metadata cap remains 4194304. These
are requested/accounted bytes, not process/allocation peaks. Android compiled the
same static upper-bound guards; no device-side size printout is inferred.

Android emitted the existing SDK/API-level and upstream ANDROID macro warnings.
No toolchain version, build policy, resource profile or limit was changed. No
Android target was selected, installed or executed. MuMu/physical ARM64 runtime,
production graphics, complete mutation cycles and full US2 acceptance remain
outside this checkpoint.

## Repeat commands and receipt provenance

Use fresh output paths; native builds sharing generated roots run sequentially.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us2-slice/windows-debug-a2"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us2-slice/windows-release-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/us2-slice/contracts-android-a1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android -CompositionProfile LevelStreaming -Project Sandbox
python Tests/Documentation/verify-documentation.py
python -m unittest discover -s Tests/Documentation -p 'test_*.py'
git diff --check
~~~

SHA-256 values below bind original receipts/snapshots, not this editorial file.
Their native sources match the implemented checkpoint; later task/evidence marker
updates do not rebind the original reports to a new source fingerprint.

- windows-debug-a2/Windows-Debug/report.json: `05A412876B721DDA6E994BBA85652CF035F11B55B47B721CDBF618EFEB6C94EE`
- windows-debug-a2/Windows-Debug/snapshot.json: `B6F14CA5EBC098E8DD8505FDEFAB6F8B00436D939AD0507AEAFEE172216C7916`
- windows-release-a1/Windows-Release/report.json: `617EE70CB204FDA18F690F8FBC31DB93C6FA7E921E08617957553714026E1441`
- windows-release-a1/Windows-Release/snapshot.json: `70C884C006D1DF6270D4908806FD67AA8FFF7586B0C8BEFC98D2EF418842CD86`
- contracts-android-a1/Android-contracts.json: `E107BF101247FE101DCDDE82D46483FBA1864C3AD2F6394214C733A2F6EC0BB9`
- android-build-a1.json: `B0C8B086EAD2F1A8B67E2C2E1D10CF3F798682E60D364DF4BA86EC07B076A0C9`

Pre/post-execution extension inspection found hooks: {}; no hook dispatch was required.
The existing local spec clarification, checklist markers and accepted ADR history
are preserved. Generated logs/build artifacts remain ignored.
