# Feature 014 technical reparent foundation

Scope: T048–T050, 2026-11-07. This checkpoint adds the World operation and authors
the US4 graph tests. It does not complete component attachment, topology dispatch,
adapters, Level-v3, device acceptance or Feature 014.

## Implemented behavior

World owns `ReparentRule` and `TryReparent`; no Framework identity or new module
edge enters World. KeepLocal preserves local TRS exactly. KeepWorld uses current
placement settled through the existing 4-MiB capture/prepare/apply path, binary64
partial-pivot inversion, linear infinity-norm rcond > 2^-17 and normalized pair
dot <= 2^-16. Translation is excluded from conditioning. Reconstructed local and
actual binary32 world matrices must each meet the per-element 2^-16 tolerance.

Only exact zero column lengths are missing. Tiny nonzero columns still undergo
shear checks; unrepresentable nonzero scales reject rather than becoming zero.
Reflection sign uses the largest scale axis with X/Y/Z ties; missing axes use a
deterministic least-aligned coordinate basis. Quaternion sign is canonical.
Parent/local values change only after all checks succeed. Settlement can refresh
derived caches on rejection. Empty parent detaches; stale/closing/pending-destroy
participants cancel. Cross-Level parenting and cycles reject. Outstanding capture
and capture-capacity failures retain their distinct results.

The [World tests](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp)
cover policies, current poses/descendants, shear, strict conditioning threshold,
uniform magnitudes/large translation, reflections, all eight zero-axis patterns,
explicit least-aligned tie results, tiny scales, half-turn sign, nonfinite and
unrepresentable results, stale/foreign/closing participants, outstanding capture
and actual capture budget exhaustion. Existing EntityHierarchyTests are unchanged,
including permissive legacy parenting of alive pending-destroy participants.

## Graph test status

The [scene tests](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp)
add four executed cases covering borrowed root/distinct Entity ownership,
Pending forward graph and pre-Prepare cycle rejection, invalid parent admission,
and atomic RejectChildren/Cascade including Pending descendants.

Four additional public-API cases are authored under
`JETENGINE_TEST_SCENE_ATTACHMENT`: root/foreign/self/cycle rejection, queued and
terminal outcomes/conflicts/eviction, apply-time shear failure, and parent-close /
target-removal cancellation plus stale-token rejection after reaping/replacement.
They remain pending T051–T054 and are not counted as passing. Forced MSVC compile
with `/DJETENGINE_TEST_SCENE_ATTACHMENT` fails at the absent owner
`QueryComponentOperation` API (exit 2), recorded in scene-future-red.log. Enable
and execute these oracles when implementing those tasks; do not remove the guard
by substituting private topology-state assertions for public outcomes.

Source/test registration is included now in the authored catalog so this slice
can build on both native graphs. That does not complete T057's later integration.

## Validation

Raw attempts stay under ignored `Saved/Validation/014/t048-t050`.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a1 | Passed: World 60/60, GameFramework 193/193, Runtime 147/147 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a1 | Passed: World 60/60, GameFramework 193/193, Runtime 136/136 |
| Windows public-header / expected-failure controls | Passed: 107/107; compiler include extraction also Passed |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a | APK and native targets compiled; child exit 0, Execution=NotRun; verified capture android-debug-a2.json |
| Foundation boundary and negative fixtures | Passed |
| Windows module dependencies and negative fixtures | Passed; standalone compiler extraction NotRun (the native selections above include required compiler evidence) |
| Documentation | Passed: 358 first-party pages, zero failures |

Both Windows selections build both project applications. Their passed reports,
suite binaries, fixture inputs and header evidence were archived using
Save-JetValidationSnapshot before subsequent native builds. Android's APK,
World/GameFramework/Runtime binaries, build log and authored build inputs were
copied and hash-verified in snapshot-android-debug-a2. Its receipt validates every
artifact as a file and binds the original child exit/log to the frozen source.
New helper, World tests and scene tests appear in the actual Android compilation
log. Existing upstream macro/API-level warnings remain unchanged.

All three builds bind native fingerprint
`4AAD237D2BA513D703DF9A34E47C05B48982DF07BC25EC66A8CFD2438D7A6C6A`.
Subsequent prose/task/evidence edits do not change native input bytes. Android
compilation is not device execution, numerical runtime evidence or a full matrix.

Earlier attempts retain their original meaning:

- world-red-build.log: expected compilation failure before ReparentRule and
  TryReparent existed.
- dev-debug-build-a1.log: World/GameFramework compiled, but the command incorrectly
  used validation suite ID RuntimeTests as an MSBuild target; overall Failed.
- world-dev-a1.log: 50/58; the test helper compared SIMD proxy objects directly.
  Explicit float comparisons corrected the oracle; world-dev-a2.log is 59/59
  before the additional least-aligned-axis case.
- framework-dev-a1.log: 185/193, including all four new scene cases passing.
  This direct invocation omitted the validation runner's content-fixture
  environment and failed eight existing content/visual cases. It is not a suite
  pass; the official selection supplies its declared fixture inputs.
- android-debug-a1.json: the native build passed, but its first archive helper
  used the validation name RuntimeTests instead of stable Android output key
  JetEngineRuntimeTests. It produced a non-file/null-hash entry and is not accepted
  as artifact evidence. The original receipt/archive remain untouched. The a2
  capture corrects the selection, rejects missing/non-file/hashless artifacts,
  verifies every archive hash and binds the same successful build without rerunning it.

## Repeat commands and provenance

Run native builds sequentially and use fresh output directories.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t048-t050/windows-debug-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t048-t050/windows-release-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
python Tests/Documentation/verify-documentation.py
git diff --check
~~~

Original receipt SHA-256 values:

- windows-debug-a1/Windows-Debug/report.json: `783907ADDF5FA6BB7456AF35321F984D9680152B597BD2C4BFF8A5A2B120F450`
- windows-debug-a1/Windows-Debug/snapshot.json: `BD4ED27E37AFF6DBD14C52E0A3D8F747DA06BC6E9253E6258AC834D6D3B3E750`
- windows-release-a1/Windows-Release/report.json: `B52A6BCB3FDCF874DB720E7B4E649965064DEAD8AB04FC1971BCABC5E34B7D74`
- windows-release-a1/Windows-Release/snapshot.json: `8A085ADDE2D41C312B9215CBEADB51931EC52AEACD414F6C4B31310023C29131`
- Windows-contracts.json: `012C7DD1B5CEFD8B937F3E4795F0212196D54F715937440BB62B0C4A41513276`
- android-debug-a2.json: `04BF430FB819DF6E065F876FC993BFD5CCA108746AEF24D504D1167CDAB74330`

Pre/post-execution extension inspection found hooks: {}; no dispatch was required.

## Scope and preservation

Governance: Constitution I–VII, accepted ADR-0027, runtime layers, World ownership
and the Feature 014 scene/rendering contract. No Forge helper, affine local storage,
new dependency, public native pointer or budget increase is introduced.
Generated outputs remain ignored. Existing spec clarification, checklist markers,
accepted ADRs and prior evidence remain unchanged. No physical ARM64, GPU, visual,
FPS, thermal or full US4/feature acceptance claim follows from this checkpoint.
