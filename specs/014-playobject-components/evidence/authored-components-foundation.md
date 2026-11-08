# Authored component foundation

Scope: T070-T079, 2026-11-08. This checkpoint covers Level-v3 codec registration,
pure preparation, initial composition, source normalization and wire compatibility.
It does not close US6 or Feature 014. T080 onward retains explicit starter/migration,
project checker extensions, cooker fixtures, production and device acceptance.

## Implemented behavior

ComponentTypeCodec descriptors copy stable ASCII type keys and borrow process-life
ClassInfo/functions. Component and owner registrations are distinct and share 128
descriptor entries; runtime classes use the existing shared native type budget.
Built-ins jet.scene/jet.mesh/jet.camera use dataVersion 1. Custom decode/dependency
callbacks receive only pure charged configuration storage; constructors copy settings.

V3 rejects legacy object.visual, malformed/reserved/duplicate keys, unsupported
versions, foreign/dangling/cyclic or non-spatial parents, undeclared component assets,
invalid built-in lenses and undeclared/non-camera saved targets. Source parsing is
structural; selected real codecs perform semantic preflight before constructors.
TRS/camera fields normalize to exact binary32 values; arbitrary custom data retains
its original scalar type/value. V1/v2 defaults, key vectors, JETCOOK2 definitions,
JETCOOK1 technical assets and project/manifest formats retain their meanings.

Prepared plans copy canonical bytes and charge descriptors/configuration, graph
indices and mutable created-owner/component mappings to the existing 4 MiB pool.
Each block remains <=16 KiB/depth 8, combined custom data <=512 KiB/Level, and the
canonical value <=1 MiB/depth 16/131072 nodes. Admission counts declared members and
one mandatory root per owner exactly once, including native requested bytes.
Arbitrary user OnCompose additions are checked at actual admission, not predicted.

Host ComposeObject runs before owner OnCompose. Members admit in source order
under the root; a second builder pass binds declared forward parents. The codec
boundary requires exactly one fresh admission matching returned ref, owner, key and
ClassInfo. Invalid/pre-existing/foreign/wrong-type refs, extra admissions and failure
after admission abort initial composition through ordinary certified rollback.
Saved camera selection resolves its copied key after Start and before publication.
Old providers delegate to Populate/PopulationRequirements through compatible defaults.
Loaded preload retains plans and constructs zero gameplay owners/components.

## Validation

Raw paths below are relative to ignored `Saved/Validation/014/t070-t079`.
Final native input fingerprint is
`9D4CA4E5A78067E88567CBB36CE1D5B4D31A13126B8DC2DA31A80D3C7C74EC26`.
Reports retain their actual pre-commit revision
`ad3dc34cdc17cd48c94ef3d41c86a32edd916895` and dirty input identity. They do not
claim that the later commit existed at execution time. Markdown reconciliation
is outside the native build fingerprint; code/build/test bytes remain frozen.

| Selection | Actual result |
| --- | --- |
| Windows Debug / Sandbox / LevelStreaming | Passed: SceneFrameworkTests: 24/24, WorldLevelToolTests: 23/23, GameFrameworkTests: 216/216, AssetFormatTests: 28/28, RuntimeTests: 149/149 |
| Windows Release / Sandbox / LevelStreaming | Passed: SceneFrameworkTests: 24/24, WorldLevelToolTests: 23/23, GameFrameworkTests: 216/216, AssetFormatTests: 28/28, RuntimeTests: 138/138 |
| Windows ordinary headers and expected-failure controls | Passed: 110/110 |
| Foundation boundary and negative fixtures | Passed: foundation-compat-final.log |
| Windows module dependencies and negative fixtures | Passed: module-dependencies-compat-final.log; standalone CompilerExtraction=NotRun, native reports separately validate actual compiler includes |

Both Windows selections build both production applications with zero warnings and
errors, execute the named suites and archive exact binaries/reports/compiler/fixture
inputs through Save-JetValidationSnapshot before another build. The new bridge's
legacy delegation test covers retaining the input viewpoint, explicitly clearing
it, and preserving output on failure. The source camera test inspects the actual
session viewpoint after publication; adding a code-only camera does not select it.

The independent wire oracle retains exact semantic-1/2 key vectors and adds
semantic-3 and nested canonical/corrupt vectors. A separate manually authored
fixture under manual-v3-cook-a1 uses a v3 mesh/camera/forward-parent graph and a
v2 initial stream. Its actual cook and independent oracle pass (two definitions,
four catalog entries, two shader recipes). Repeated cook preserves bytes and
timestamps. This is a generic structural/wire observation, not certification by
the later project component checkers or a graphics/device observation.

Android Debug / Sandbox / LevelStreaming / arm64-v8a: BuildOnly Passed,
child exit 0 and SourceFrozen=true. The APK and SceneFramework/GameFramework/Runtime/
Asset test targets compiled, and nine leaf-file artifacts (including build inputs
and raw log) were archived with verified SHA-256 hashes. Android ordinary headers
and expected-failure controls pass 110/110. Execution=NotRun; no MuMu/physical
ARM64/production rendering observation is inferred from these compiler results.
Existing upstream Android macro warnings remain separate from Windows' zero-warning
builds. All 3,045 archived file records across the selected Windows/Android snapshots
were rehashed successfully (delivery-hashes.json).

Final raw receipts:

| Receipt | SHA-256 |
| --- | --- |
| windows-debug-compat-final/Windows-Debug/report.json | `65C7784A879343BEC0EC1A4A14A766D1993464872F2A777860A048D321A38E16` |
| windows-debug-compat-final\Windows-Debug\snapshot.json | `1FF812D81C4741395BDF4806C20A164A6897EBF1385AD9CFF29B0A2704FA8E6B` |
| windows-release-compat-final/Windows-Release/report.json | `4BFE424D8B2EFBDD49B2FE8A43677505A84AAEB7D03BDDC8282C7709F2970E44` |
| windows-release-compat-final\Windows-Release\snapshot.json | `A780D9E879D7DF75B0049DD20973A93153C9ADBFBA9ED722D9B0EEF9A0C6B15F` |
| android-debug-a1.json | `A6954692ED0328EA86F6651DD837C30293D3E62E3809B59B3CB05144E9CF752F` |
| contracts-android/Android-contracts.json | `C90D00211D71931A0DC951065FD7B8F3F1D04CE87D5DF72C955311F177F90CB9` |

The final manual repeat-receipt is manual-v3-cook-a1/final-repeat-receipt.json;
its tool hash binds the final rebuilt host cooker and its outputs remain byte-
and timestamp-identical. Documentation verifies 361 first-party pages with no
failures. Source/profile/receipt scope stays focused; Automation, other profile/
project selections, project v3 checkers and device/production acceptance remain
later tasks. No feature closure or new numerical/GPU performance claim follows.


## Repeat commands

Run native builds sequentially with fresh output directories:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('SceneFrameworkTests','WorldLevelToolTests','GameFrameworkTests','AssetFormatTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t070-t079/windows-debug-compat-final"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('SceneFrameworkTests','WorldLevelToolTests','GameFrameworkTests','AssetFormatTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t070-t079/windows-release-compat-final"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/t070-t079/contracts-android
python Tests/Integration/WorldLevelWireOracle.py
python Tests/Documentation/verify-documentation.py
git diff --check
```

Existing report directories are immutable; use new names when repeating. The
manual fixture retains exact source/sidecars/technical inputs and repeat-receipt.json
under its ignored directory. Its source follows the grammar in the Level-v3
contract; the authored native/source tests provide checkout-reproducible controls.

## Retained development attempts

- windows-debug-a1: selection rejected before execution because AssetTests was
  not a registered suite ID; subsequent selections use AssetFormatTests.
- windows-debug-a2/a3: Failed at host-tool generation while the initial mapping
  implementation used unavailable PlayLevelRef comparison operators. The final
  mapping compares all qualified fields explicitly. Original report/wrapper logs
  remain; the host builder's transient build.log is its normal reused output.
- windows-debug-a4: Failed native build because the new runtime test used an
  ambiguous failure-injection argument; it now names RuntimeFailureInjection.
- windows-debug-a5/a6 and windows-debug-final: Passed for their earlier source
  fingerprints, with archived snapshots. They are not reused as final-source proof.
- windows-release-final: Failed source-freeze guard when the legacy delegate fix
  changed inputs during validation. Its build/report/log remain; only the new
  compatibility-final selections above bind the accepted current source.


## Governance and preservation

Constitution I-VII and accepted ADR-0027 govern this slice. No new module edge,
Forge capability, public native pointer, per-component Asset scope or budget increase
is introduced. Generated artifacts remain ignored. The pre-existing spec.md
Windows/MuMu clarification is preserved outside this task commit. Checklists and
historical approval/evidence records are unchanged. Pre-execution extensions had
hooks: {}; post-execution inspection also found hooks: {}, so no hook dispatch
was required.
