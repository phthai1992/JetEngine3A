# Feature 014 scene placement and attachment

Scope: T051–T058, 2026-11-07. This extends the
[T048–T050 foundation](reparent-foundation.md) with callable scene APIs and queued
topology. Mesh/camera adapters, Level-v3, production/device acceptance and feature
closure remain later work. Earlier evidence retains its original scope/outcomes.

## Implemented contracts

- T051: @root wraps the owner's Entity/placement; ordinary scene members own
  distinct same-Level Entities. Compose-only SetScenePlacement retains Pending
  forward-graph validation before Prepare. Checked local/world/parent reads copy
  values and leave outputs unchanged on rejection. Same-callback reads compose
  current technical locals parent-first in bounded 64-member stack scratch;
  they allocate no capture or persistent transform store. Logical Ending freezes
  final local/world values for Stop/Release. Root writes use owner validation.
- T052–T053: AttachTo validates same-owner scene parents, root/self/cycles,
  ending state and rule, then reserves the existing shared command allowance.
  BeginFrame freezes/applies work before author hooks; full identities/native
  bindings and graph are checked again. Empty parent means @root.
  One pending operation and one retained outcome per member use the existing
  bounded mutation array. Monotonic operation exhaustion rejects before any
  witness eviction. Owner QueryComponentOperation copies Ending/Retiring outcomes
  without a target borrow; ordinary removed issuers remain invalid.
- T054: existing preflight/commit removal now consumes the applied scene graph.
  RejectChildren is atomic; Cascade includes admitted Pending descendants and
  preserves independent peers/owner. Parent/target Ending cancels queued topology
  before detach/reaping. Certified reaping clears the witness, preserving ABA safety.
- T055: retain World::TryReparent's existing outstanding-capture rejection,
  bounded apply-time settlement, binary64 conditioning/TRS checks and atomic
  parent/local commit. EngineRuntime PrepareWorld fences before apply/return;
  GameFramework queues at the existing managed OnTick without an executor seat.
- T056–T057: all four previously guarded public topology oracles now run normally.
  Six further scene tests cover current transforms, wrong-thread/removed issuer
  rejection, apply-time pose changes, owner close/final values, shared capacity,
  sequence exhaustion and reciprocal queued cycles. The old two-owner oracle
  now preserves each owner's refs across the second Compose. Runtime tests run
  checked reparent from OnTick with 0/1/2 preparation workers and zero-delta follow-up.
  The authored catalog already registers PlacementReparent.cpp,
  EntityReparentTests.cpp, SceneComponent.cpp, SceneComponentTests.cpp and
  TransformSettleTests.cpp on both graphs; no duplicate source registration is added.

KeepWorld's prior numerical oracles remain unchanged: strict rcond > 2^-17,
nonzero pair dot <= 2^-16, exact-zero versus tiny scale, deterministic reflection
and missing axes, reconstruction tolerance, capacity and outstanding-capture
rejection. Legacy SetParent/ClearParent keep their original local-preserving,
more permissive pending-destroy semantics. No affine local storage, forbidden
Forge helper, new module edge, per-component scope or budget increase is used.

## Validation

Raw paths below are relative to ignored Saved/Validation/014/t051-t058.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a2 | Passed: World 60/60, GameFramework 203/203, Runtime 148/148 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: World 60/60, GameFramework 203/203, Runtime 137/137 |
| Windows public-header/expected-failure controls | Passed: 107/107; includes new ordinary scene API calls |
| Android gameplay compile controls, contracts-android | Passed: 11/11; execution is compiler verification only |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a, android-debug-a1 | BuildOnly Passed: APK and World/GameFramework/Runtime targets compiled; child exit 0, Execution=NotRun |
| Foundation boundary and negative fixtures | Passed |
| Windows module dependencies and negative fixtures | Passed; standalone extraction NotRun, native selections provide passing actual compiler include evidence |
| Documentation | Passed: 359 first-party pages, zero failures |

Both Windows builds report zero compiler warnings/errors and build both project
applications. Passed reports, exact binaries, fixture inputs and header evidence
were archived with Save-JetValidationSnapshot before subsequent native builds.
The unchanged numerical suite includes outstanding capture and actual capacity
exhaustion; Framework now executes all 14 scene cases, including the original four.
The Runtime worker control runs all three supported worker counts.

Windows measured ComponentRecord=160 B, SceneMutationRecord=32 B,
arrays=2,851,840 B, adapter requested=2,862,464 B, application=7,744 B against the
unchanged aggregate 4-MiB Framework cap. One World-owned uint64 operation counter
is included through actual sizeof accounting; there is no extra command pool.
The assertions remain in both native graphs.

All three native builds bind input fingerprint
`1439DB0AA4A51982A0DD8135452A93911B28A961AA32C84B8AE4C5D43BDE989C`.
Prose/task/evidence updates do not change native input bytes. Reports retain
their pre-commit source revision and complete original source identity.

Android's capture validates all eight artifact entries as leaf files with hashes,
archives the APK, three suite binaries, build log and build inputs, and verifies
every archived hash. SourceFrozen=true binds the actual successful child exit to
unchanged native inputs. The log compiles the new scene and worker tests; existing
upstream warnings remain. Static layout assertions compile on Android; Windows
runtime sizes above are not presented as an Android runtime measurement.
No device was selected or executed by this slice. Android build/compile success
does not establish MuMu numerical execution, physical ARM64 or a full matrix.

## Repeat commands and receipts

Run native builds sequentially with fresh output directories:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t051-t058/windows-debug-a2"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t051-t058/windows-release-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -GameplayOnly -OutputDirectory Saved/Validation/014/t051-t058/contracts-android
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
python Tests/Documentation/verify-documentation.py
git diff --check
~~~

Original receipt SHA-256 values:

- windows-debug-a2/Windows-Debug/report.json: `BBED63CDD71025B340DFCA74646251A2C4C99BEFF799B79A4EC768CB88759408`
- windows-debug-a2/Windows-Debug/snapshot.json: `F70F72D3CC283A783255ADA682D11A3EC93F0ECF4257F73F7BB59C6194CA421D`
- Windows-contracts.json (archived in both snapshots): `6B74D81E12FD62B7329F62CF2A53CC207196BA10527BAFD00F7582CA9565C051`
- windows-release-a1/Windows-Release/report.json: `DBFEF7FA60D9AA6E96EEF823B397C55E44C405E88E86B8C209B483971068517C`
- windows-release-a1/Windows-Release/snapshot.json: `7C765FC71896DF14C93FE3F1CC5460C8A35C830A8AC21B610C3A02E7108855AC`
- contracts-android/Android-contracts.json: `BD1BF67C40F8925E4339F5749AC61729B5E604D97517F722991D0F5707E81857`
- android-debug-a1.json: `6BB514B3CD5E47F445F00B3B0DCCF776ED882CA7F3DBFE926110C76F507A202F`

## Retained unsuccessful attempts

Raw runs stay under ignored Saved/Validation/014/t051-t058:

- red-a1: Failed before native compilation because test sources changed during
  fixture preparation. It is not accepted build/test evidence.
- red-a2: expected missing QueryComponentOperation compile failures from the
  activated T049 oracles; it also exposed an incorrect aggregate initializer in
  the new worker test. The test now explicitly constructs RuntimeFailureInjection.
- windows-debug-a1: build passed, World 60/60 and Runtime 148/148; overall Failed
  because GameFramework was 202/203. The previously guarded two-owner test let
  its second Compose overwrite the first owner's refs. Fixing that fixture does
  not reinterpret this original failure as Passed.

## Governance and preservation

Pre/post-execution extension inspection found hooks: {}; no dispatch is required.

Constitution I–VII, accepted ADR-0027, maintained runtime layers and the
[scene contract](../contracts/scene-rendering.md) govern this slice. Existing
spec clarification/checklist markers, accepted ADR bodies and historical evidence
are preserved. Generated outputs remain ignored. No physical ARM64, GPU/visual,
frame-time, thermal, full matrix or complete feature acceptance is claimed.
