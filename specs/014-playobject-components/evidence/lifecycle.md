# Feature 014 component lifecycle checkpoint

Scope: T038–T047, 2026-11-07. This is the US3 lifecycle and certified-close
checkpoint. Checked attachment, mesh/camera adapters, Level-v3, production/device
acceptance and feature closure remain later work.

## Behavior and test authority

Initial composition validates the graph before parent-first component Prepare,
owner Prepare, native BeginPlay, parent-first component Start and owner Start.
The existing initial Ready exception remains same-owner/Start-only and does not
publish the population early. Required failure rolls back the population;
dynamic Prepare/Start failure ends the new component. Removing an owner from
a component hook skips owner hooks that have not entered and never invents a
successful owner Start/Stop pair.

Scene Update failure ends the finite admitted subtree, including Pending work;
root failure ends the owner. Independent eligible components continue. Failure
containment uses bounded owner links without allocating or borrowing normal
command capacity. First ending causes remain unchanged.

The existing shared dispatcher performs finite global Stop passes: reverse owner
admission, owner first, then child-first/reverse-creation components. All Stops
finish before any Release. Release is child-first with root last, then owner;
root wrapper cleanup leaves its borrowed Entity for owner detach. Entered
Prepare requires Release; successful Start requires Stop. Hook attempts latch
before entry and survive exceptions and repeated cleanup without replay.

Unsafe native close retains the World, qualified native identities and charges.
The adapter rejects Tick before cohorts, game Frame, updates or staged intent
flush. Runtime-known retained close additionally prevents native Tick, extraction
and deferred flushing. Provider close retains its lease until releaseReady;
safe author errors remain reported after retry. Existing candidate/cleanup issuer
validation, staging, terminal reserves and safe-point disposal are reused rather
than introducing another lifecycle or ownership seat.

The new [lifecycle tests](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp)
cover startup Ready/BeginPlay order, dynamic failure/peer updates, scene failure,
candidate commit/rollback/cancellation and selective Level unload. Root failure
containment has a private fault-route control because the built-in root's hooks
are no-op; the separate low-epoch root Prepare test exercises real failed dispatch
and unpublished rollback. No throwing user-defined built-in root is fabricated.

The new [close/failure tests](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp)
exercise returned and throwing failures in all five component hooks, global
multi-owner Stop-before-Release, forward-parent child-first order/root-last,
native refusal, active visitor retention, retry, borrowed root Entity ownership,
normal terminal reserve exhaustion and owner removal before owner hooks.
Invalid ObjectCloseAccess exercises an actual native disposal refusal. A close
requested through Runtime while a visitor is active verifies that Runtime-known
unsafe close prevents further native Tick/render/release until retry. A direct
Host callback refusal is tested at the adapter boundary without assuming it
changes Runtime's native phase state.

Existing close/manager/limits fixtures additionally check fatal Frame cleanup,
cleanup-only manager authority and exact factory/arena reserve agreement.
The retained-provider test preserves the original Stop error and rejects a new
provider while the old lease remains held. EngineRuntime surface tests verify
the native ObjectTable seat without adding a Framework dependency. Sandbox and
ContentValidation use their actual health/lifetime components to verify identity
and state through surface reload, scoped owner removal, World and session replacement.

## Validation record

Raw attempts remain under ignored Saved/Validation/014/us3; all failed attempts
retain their original status.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a5 | Passed: GameFramework 189/189, Runtime 147/147, Combined 208/208 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: GameFramework 189/189, Runtime 136/136, Combined 197/197 |
| Windows ordinary-header/expected-failure controls | Passed: 107/107 |
| Android ordinary-header/expected-failure controls, contracts-android-a1 | Passed: 107/107 |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a, android-build-a1 | APK and all native targets compiled; child exit=0; Execution=NotRun |
| Foundation boundary and negative fixtures | Passed |
| Module dependencies | Windows/Android Passed; Windows negative fixtures Passed; standalone compiler extraction NotRun |
| Documentation | Passed: 357 first-party pages and 21 documentation tests |

Both Windows selections build both project applications and include actual
Sandbox/ContentValidation surface/component cases in CombinedTests. Required
compiler-includes extraction passed. Save-JetValidationSnapshot archived the
observed reports, binaries, fixture inputs and header evidence before subsequent
native builds. Both final selections bind the same native build fingerprint:
`FCDB4D6263E044039DBC0B883818EBD44AE715A280550CBE970B73BC6E736A2B`.
Prose/task/evidence edits after execution do not change that fingerprint.

Android's APK, GameFramework, public-contract, Runtime and Combined binaries
were copied and hash-verified in snapshot-android-build-a1. android-build-a1.json
binds their hashes to the same native source fingerprint, catalog, build script,
raw log and child exit record. It explicitly records Execution=NotRun. Both
native graphs compiled the unchanged static layout/aggregate-budget guards;
no device-side sizeof execution is inferred. Existing SDK/API-level and upstream
macro warnings remain in the log. No toolchain policy or device setting changed.

Executed MSVC layouts remain ComponentRecord=160, SceneMutationRecord=32,
owner Record=576, Command=8, AccessKey=104 and arrays=2851840. Debug adapter=10616,
RequestedBytes=2862456; Release adapter=10608, RequestedBytes=2862448. Application
is 7744 on both, below the unchanged 4194304 metadata cap. These are accounted
requested bytes, not allocation/process peaks or Android execution measurements.

### Earlier attempts

- windows-red-a1 failed compilation before the new failure-containment seam
  existed; it also exposed two test API mistakes, subsequently corrected.
- windows-debug-a1 failed host-tool compilation on private dispatcher access;
  the component dispatcher now uses explicit private-owner friendship.
- windows-debug-a2 built successfully but its invocation failed the source
  fingerprint check because tests changed during the build. No suite pass is
  attributed to that invocation.
- windows-debug-a3 passed GameFramework 186/186, Runtime 147/147 and Combined
  208/208, with a snapshot archived before further test additions.
- dev-tests-a1 passed 185/185 independently. dev-tests-a2 passed 188/189;
  its extra native-Time assertion incorrectly treated a direct adapter callback
  as a Runtime-known retained close. The corrected test requests Runtime shutdown
  from an active visitor and observes native retention through that public seat.
- windows-debug-a4 passed Runtime 147/147 and Combined 208/208, but its overall
  result remains Failed with GameFramework 188/189. The active-visitor test
  incorrectly expected BeginShutdown success and RenderFrame failure; the
  existing contract reports incomplete close and successfully skips rendering.
  dev-tests-a3 passed the corrected final GameFramework selection 189/189.

## Repeat commands and receipt provenance

Run native builds sequentially and choose fresh output directories.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us3/windows-debug-a5"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('GameFrameworkTests','RuntimeTests','CombinedTests') -OutputDirectory Saved/Validation/014/us3/windows-release-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/us3/contracts-android-a1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android -CompositionProfile LevelStreaming -Project Sandbox
python Tests/Documentation/verify-documentation.py
python -m unittest discover -s Tests/Documentation -p 'test_*.py'
git diff --check
~~~

SHA-256 values bind the original receipts independently of later prose updates:

- windows-debug-a5/Windows-Debug/report.json: `B1E582B95059046144522B81E9EA4D5C3F7E603453141B2BE848054D2894BEBA`
- windows-debug-a5/Windows-Debug/snapshot.json: `86AE2854A0E34C51793D9269833C1D9178B2E865D0077B9E901504811948C9EE`
- windows-release-a1/Windows-Release/report.json: `ACFFA207959B49CAE5497454A5990365401C82CEF071A7C14BE002B8E3127DD5`
- windows-release-a1/Windows-Release/snapshot.json: `0422F8CC3B9F0D2351F4E7348E89CDBCBF4B141B0BD43B76F9315E2AA1AD5DEB`
- contracts-android-a1/Android-contracts.json: `222073775F5B7F244CF2A4E4A6DEDA7CC45DF10C7CAFEFE9D5096652D5977A29`
- android-build-a1.json: `49F1892EEB0B94F1A8FF5B0616222760C1F7F4FFCAC79C01ECD686AC5746DB71`

Pre/post-execution extension inspection found hooks: {}; no hook dispatch was
required. Checklist markers and accepted ADR history were not changed.

## Scope and preservation

Native tests use headless graphics stand-ins. They are not device, GPU, visual,
FPS, physical ARM64 or full feature acceptance. No Android device is implicitly
selected. Existing profiles, native phases, budgets, layout limits and module
edges remain unchanged. Authored spec clarification, checklist markers, accepted
ADR bodies and previous checkpoint evidence remain unchanged. Generated outputs
remain ignored.
