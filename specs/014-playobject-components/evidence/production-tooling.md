# Component production assessment and runners

Scope: T093–T096, 2026-11-08. This checkpoint provides assessment and execution
tooling, not US7 or Feature 014 closure. T097's complete selected matrices and
T098's two-project production/device acceptance remain unchecked.

## Implementation

[ComponentEvidence.ps1](../../../Tests/Integration/ComponentEvidence.ps1) assesses
each of the 100 ordered Pending/Ready/Ending/Expired cycles and its once-only
Prepare/Start/Stop/Release checkpoint. It rejects reused identities, conflicting
owners/domains, repeated/omitted hooks, reordered census blocks and an incorrect
final root-inclusive population. Native submitted/completed serials and actual
resource samples are assessed separately from component counts.

Component.Part groups retain their full registry-domain/session-failure-serial
key, zero-based indices/count, UTF-8 byte limits and versioned length-delimited
payload. Identical native sequence/content re-exports may be deduplicated;
conflicting duplicates, mixed scopes/domains/serials, incomplete groups, serial
reuse/exhaustion and explicit loss reject the observation. Probe.ContextPart has
its separate namespace and is reconstructed against original observer bytes.
Windows uses the complete Core critical export, rather than treating the bounded
ordinary observer ring as a complete record. Critical loss/export failure makes
the runner Inconclusive. Android assesses the PID-scoped original observer stream;
its diagnostic build does not provide the Windows host Core export.

The [Windows runner](../../../Tests/Integration/component-production-windows.ps1)
defaults to Debug and both projects, or accepts a single named project. It
validates the selected LevelStreaming build receipt, resource profile, component
Level and cooked manifest, then copies/hash-checks an isolated native runtime and
the selected cooked tree. It starts the actual application, retains its native
process handle/exit code, requests a real host render-target reload after stream
unload, and requires graceful native shutdown. Original staging lifecycle files
and previous attempt directories remain intact. Process environment is restored
even after failure.

The [Android runner](../../../Tests/Integration/component-production-android.ps1)
requires explicit DeviceSerial, DeviceKind and a nonzero AdbServerPort before any
ADB call. It archives the selected APK, checks its exact cooked inventory/bytes
and arm64-v8a library, runs the existing package inspector, and records package,
Activity, ABI/API, kernel and native-bridge facts. It installs/launches only that
package on that target, captures the selected PID from its launch timestamp,
requests the same real host reload and certified shutdown, and restores every
modified debug property. It does not clear global logcat or infer physical
hardware from an emulator/bridge. Partial property-setup failure also restores
the original values.

Both runners reject an existing output directory, preserve failed/inconclusive
reports and hash original logs/artifacts. Source/profile/build/cooked/artifact
bindings are rechecked after execution. Release disables native probe selection;
these runners report it Inconclusive before launch, while Release native coverage
remains a separate required matrix leg. Native diagnostic loss, transport loss
and an incomplete observation window do not become Passed.

The assessor requires actual submitted four-mesh and empty-view observations as
well as the native incomplete-fence/upload witnesses. Render.Content's existing
observer emits every 30 frames, so a brief camera-removal interval can lack a
sample; the result then remains Inconclusive. A done marker or final logical
census cannot substitute for missing GPU/view evidence. Visual inspection, OS
TERM/INIT, physical ARM64 and performance/thermal claims remain separate.

## Catalog integration and controls

The module catalog retains one owner for each project's production component
probe, consumer tests and probe tests, already registered by T086–T092. The new
fixture controls verify that registration and add no duplicate native source or
target. ComponentWindowsEvidence and ComponentAndroidEvidence are host-only
synthetic controls applicable to both platform selections. They launch neither
game nor device; existing PlayObjectEvidence and LevelStreamingEvidence behavior
and applicability remain unchanged.

Controls include both project stages and desktop/Android observation shapes;
duplicate/incomplete hooks/cycles; identity rebinding; incorrect final census;
resource-profile/source/artifact drift; critical drop/truncation/export loss;
UTF-8 chunk/field byte bounds; identical re-export versus conflicting duplicates;
cross-domain/cross-serial mixing; World-scope serial reuse and counter exhaustion;
missing native fence/upload/empty-view observations; APK ABI/inventory/byte drift;
fresh output; environment/property restoration on failure and partial setup; and
explicit device/bridge selection. Actual entry-point rejection controls preserve
Release Inconclusive and missing-device-selection Failed reports.

## Verification

Commands run from the repository root; generated receipts remain under ignored
Saved/Validation/014/production-tooling. Synthetic fixtures are distinct from a
real native application observation. Earlier attempts remain intact.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform All -Scope Fixtures -CompositionProfile LevelStreaming -Project Sandbox -CheckIds @('ComponentWindowsEvidence','ComponentAndroidEvidence','PlayWindowsProductionEvidence','PlayAndroidProductionEvidence','LevelStreamingWindowsEvidence','LevelStreamingAndroidEvidence') -OutputDirectory Saved/Validation/014/production-tooling/fixtures-final-a3"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds CombinedTests -OutputDirectory Saved/Validation/014/production-tooling/windows-debug-a1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -RunFixtureTests
python Tests/Documentation/verify-documentation.py
```

| Selection | Observed result |
| --- | --- |
| Windows and Android focused fixture selections, LevelStreaming/Sandbox | Passed: both new component controls and all four existing PlayObject/LevelStreaming evidence controls on each platform selection; synthetic host execution only |
| Windows Debug focused CombinedTests | Passed: 217/217, including both project component probe scenarios; solution build 0 warnings/errors, ordinary compile contracts and compiler includes Passed |
| Foundation boundary and negative fixtures | Passed |
| Module graph/ownership and negative fixtures | Passed: 18 modules, 43 targets, 371 files; native report separately records compiler extraction |
| Documentation and whitespace | Passed: 364 first-party pages, zero documentation failures; git diff --check |
| Real Windows Debug/Sandbox runner smoke | Failed; original attempt retained as described below |
| Android real production/device execution | NotRun in this tooling checkpoint; no target was selected or contacted |

The native report binds base revision
6080986a37664ca5e9b43b4d216a6479f73e616f and native-input fingerprint
BFEAF7243BBC81919EC829EC21E67DC18730497E3FC02163488AD2677CDDAA1D.
It precedes the final text-parser refinement for failure payloads containing their
own stage field. C++/catalog inputs are unchanged by that refinement; the final
fixture selections bind the refined tooling fingerprint
43F189686EA37E0537CAA6BC61E460C1933BF19F49CFF789094742B73916CE40.
No report is relabeled as belonging to the future commit.

Original report SHA-256 values:

- fixtures-final-a3/Windows-Debug/report.json:
  53144A3295A46F2F9DDCE94B4E565A861F949A52A687F1363225B28729570C71.
- fixtures-final-a3/Android-Debug/report.json:
  37145518C17F92797EABFF24E161A2FDA161133D99AC1B958575B8ED9D3AC91D.
- windows-debug-a1/Windows-Debug/report.json:
  63E0D0758B8EB6311B8C1605A4CA4E6344653B47E41087A74E972719FCC042D8.

## Retained real Windows attempt

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-production-windows.ps1 -Project Sandbox -TimeoutSeconds 45 -OutputDirectory Saved/Validation/014/production-tooling/windows-runner-smoke-a1
```

The runner bound/copied the real selected artifact and cooked content, observed
all 100 cycles, explicit camera changes, stream unload and a requested real
RenderTargetChange reload with surface generation 2. The native probe then emitted
owners_closing but never final/fences/done; its own bounded Frame window failed
with `Probe did not progress within its bounded observation window`. The process
exited before probe completion, so the runner preserved Failed with its original
stdout/stderr, isolated lifecycle export, input hashes and SourceFrozen=true.
This is an unresolved real production observation for T098, not an assessor pass
or a reason to weaken final drain requirements. No runtime/dispatcher change is
made by T093–T096 to conceal or bypass it.

The export reports zero critical drops/truncations and diagnosticsInconclusive=false;
ordinary ring eviction is recorded separately. Native fence/upload probes emitted
Success, but these do not complete the missing final component/resource census.
The original staged application/lifecycle files remain untouched.

- windows-runner-smoke-a1/report.json SHA-256:
  22D6571C21414C7423B0C97885C04B3F39A587F6843D79A34DBC985CBF8930E8.
- windows-runner-smoke-a1/Sandbox/stdout.log SHA-256:
  7467CD62AF667304FEED8DE1A37CCA8B890C640BC0AF3D6F29BC0AF502A109D3.
