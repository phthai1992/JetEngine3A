# Feature 014 initial component authoring checkpoint

Scope: T021–T025 complete within the initial-authoring checkpoint, 2026-11-07.
Full runtime mutation/lifecycle and feature acceptance remain later tasks.

Initial composition now dispatches component Prepare before owner Prepare and
component Start before owner Start, using parent-first/creation order. Owner Start
can borrow already-started defaults under its exact issuer/candidate ceiling.
Positive-delta updates visit the owner followed by independently enabled
components; default component updates are disabled. Initial close pairs entered
Prepare with Release and successful Start with Stop. Full runtime mutation,
scene-failure containment, retry certification, adapters and Level-v3 remain
later tasks; RequestRemove currently returns Unsupported.

Diagnostics keep stage/code per member and only two World shared detail witnesses.
Every emitted part includes registry domain/session serial; serial survives World
travel and cannot wrap. Parts obey the existing 31/95-byte Core text limits,
16-part group limit and 48-byte UTF-8 payload limit. Loss, missing/conflicting
parts and foreign domains/serials invalidate observation. Copied inspection does
not certify sink export retention.

Sandbox owns reusable health on Player/Destructible. ContentValidation owns
finite duration on Marker/Probe. Their tests use public registration/composition
and checked borrows; no generic engine switch recognizes either type. Timed
expiry/removal and authored codecs are deliberately later story work.

Attempts windows-a1 and windows-a2 Failed during compilation: a1 exposed an
accidentally nested dispatcher declaration; a2 exposed missing abstract test
methods and a missing application limits argument. windows-a3 built successfully,
then GameFramework passed 142/146, Runtime 147/147 and Combined 205/206. The failed
cases identified two low-epoch fixtures requiring counted root invocations, two
diagnostic fixtures using an invalid empty travel name / discarding an injected
cleanup error, and a bridge fixture with an invalid empty startup name. These
attempts remain Failed under ignored Saved/Validation/014/us1.

The separate development-gf-a2 run was launched from the repository root and
failed additional content cases because it lacked the validation harness working
directory. Its log and noninvasive debug stack remain development observations,
not acceptance receipts. The official windows-a3 content controls passed.

## Actual validation

| Selection | Observed result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-a4 | Passed: GameFramework 147/147, Runtime 147/147, Combined 206/206 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: GameFramework 147/147, Runtime 136/136, Combined 195/195 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a2 | Final source Passed: GameFramework 147/147, Runtime 136/136, Combined 195/195 |
| Ordinary public-header controls, Windows and Android | Passed 107/107 on each compiler |
| Focused ModuleDocumentation/Foundation/Governance/GeneratedOutput/ModuleDependencies | Passed on Windows and Android |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a | APK and all native targets built; assertions compiled, no device execution |
| Documentation / whitespace | 354 first-party pages and 21 documentation tests Passed; git diff --check Passed |

Windows validation built both project applications. Release executes the critical
bridge with ordinary Release sampling enabled. Five formerly guarded T015 cases
are now executed: three production-emitter/query cases and two sink/bridge cases.
The final Release source additionally verifies exact UTF-8 detail reconstruction,
oversized detail loss and a copied shared witness key independent of the native
record. The Debug snapshot predates these final detail assertions/key storage;
initial dispatch and project behavior are unchanged. It is retained as its own
scoped observation, not rebound to the final source.

The final executed Windows Release ComponentLayout reports ComponentRecord=160,
alignment=8, SceneMutationRecord=32, owner Record=576, tagged Command=8,
AccessKey=104, adapter=10608, accounted arrays=2851840 and RequestedBytes=2862448.
The metadata cap remains 4194304. These are requested layouts, not allocator or
process peaks. Shared identity/key witnesses are World-owned and accounted through
sizeof(adapter); no per-component text storage or new arena scope was introduced.
Android compiled the same static layout/budget guards; full per-ABI accounting
and device evidence remain later T100/US7 work.

Android's pinned toolchain emitted API-level/SDK XML and upstream ANDROID macro
warnings. The build exited successfully. No toolchain versions or warning policy
were changed for this task.

## Repeat commands and retained provenance

Raw attempts are under ignored Saved/Validation/014/us1. Choose fresh output
paths when repeating; native builds sharing outputs run sequentially.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us1/windows-a4"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us1/windows-release-a2"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform All -OutputDirectory Saved/Validation/014/us1/contracts-a1
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform All -Configuration Debug -Scope Fixtures -CompositionProfile LevelStreaming -Project Sandbox -CheckIds @('ModuleDocumentation','Foundation','Governance','GeneratedOutput','ModuleDependencies') -OutputDirectory Saved/Validation/014/us1/governance-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
~~~

Save-JetValidationSnapshot retained immutable Debug, prior Release and final Release
reports/artifacts before subsequent builds. The final Android APK and selected
GameFramework/Runtime/Combined native binaries are copied to snapshot-android;
android-build-a1.json records their hashes, source identity, selection and explicit
Execution=NotRun. No native test pass is inferred from that manifest.
Pre/post extension inspection found hooks: {}; no hook dispatch was required.
Reviewer checklist markers, accepted ADR history and the existing local spec
clarification were preserved.

SHA-256 values below are original raw receipt/snapshot hashes, not hashes of this
editorial record:

No Android device has been selected or executed for this checkpoint. MuMu and
real ARM64 observations are not implied by compilation.

- windows-a4/Windows-Debug/report.json: `4C29B64C68E1193BC547A243883436BEF31A02FD88FBCF773C67AFA3D76055FE`

- windows-release-a2/Windows-Release/report.json: `5CEFF4AEDE4AF0A54FCC5E80E2977EFE6371997AF6034E487EE6CF05579A91D8`

- windows-a4/Windows-Debug/snapshot.json: `FC0F637B225594D15E6E139442B3DAD8A9154FC33420E3BC09BFEEC3B0B5399A`

- windows-release-a2/Windows-Release/snapshot.json: `DB64DF590974920F1FA86A0F60F0902EEE8022F9AC32C0484EE8FA817BE58827`

- governance-a1/summary.json: `3180E1A695BCC629FD2E39EDE564A1FA92E8F35457A611F0C6DF4DFBDEE58271`

- contracts-a1/Windows-contracts.json: `1B87139C6F3C27FC53009D33043C156F6A3DE3FBF246C35F7EC6954C9997F4F5`

- contracts-a1/Android-contracts.json: `95A993EFA09D5AFC76C7C5DE4D4CE9E70B0D037A812473A371A335D102E9C3B2`

- android-build-a1.json: `91772A5CFD2DBC1D87F757C35F7CBC0ACF44EF005F6F7041AE88532D6532EBFE`
