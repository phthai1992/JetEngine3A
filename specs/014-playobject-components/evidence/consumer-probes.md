# Independent consumer tests, census and opt-in scenarios

Scope: T086–T092, 2026-11-08. This checkpoint implements consumer tests,
actual copied census, bootstrap selection and two project-owned scenarios. It
does not close US7 or Feature 014. T093–T098 retain production assessors/runners
and platform/device acceptance; no physical GPU, MuMu or ARM64 pass is inferred
from headless execution or compilation.

## Implementation

Sandbox tests use SandboxHealthComponent on SandboxPlayer and SandboxDestructible:
default maxima, clamped damage events, 100 add/Ready/remove/reap/key-reuse cycles,
default/root-inclusive per-owner and World count rejection, surface survival and
scoped owner close. ContentValidation tests use ValidationLifetimeComponent on
ValidationMarker and ValidationProbe: duration bounds, independent updates,
zero-delta lifecycle, self-removal, key reuse, surface/World/session boundaries and
owner-local close. A later public component Update observes Ending before the
next Frame sees Expired; no native-phase delay is invented by the test.

PlayContentStatistics appends components, pendingComponents, endingComponents,
retiringComponents and componentCommands. PlayWorldState scans occupied records
and tagged commands, including roots and retained native records. Prepared counts
as pending. The existing manager delegates through the same checked adapter as
PlayGame, so neither path supplies project counters. Old resource fields retain
their meanings. Deterministic controls cover every component phase, retained
Retiring ownership, shared owner/component commands and certified reaping.

SourceBootOptions appends componentProbe=false. FoundationHost reads
JETENGINE_COMPONENT_PROBE / debug.jetengine.component_probe under its existing
diagnostic-build guards. Bootstrap and both project factories reject simultaneous
resource/component probes before factory work. The component opt-in requires
Level-root LevelStreaming and selects its separately cataloged ComponentsEntry.
Default Levels, Legacy/PlayObjects selection and World migration inputs retain
their authored choices. All new source/test files are registered immediately in
the existing module catalog; the later T096 assessor/runner integration remains.

Both probes use public refs/borrows and operations. Sandbox exercises health
events and explicit removal; ContentValidation enables short lifetimes and waits
for actual self-removal. Their two real owner classes retain their default refs.
A project-owned witness counts actual Prepare/Start/Stop/Release, separately from
actual store census. Each scenario performs 100 cycles, four mesh parts, explicit
camera replacement/removal, streamed custom population unload and host surface
survival. It waits for observed readiness, a changed surface generation and
resource/packet/fence drain; a bounded timeout returns failure.

Required probe records fit 31/95-byte stage/message caps and use the existing
critical sink bridge through optional PlayGame::RecordDiagnostic(..., true).
Ordinary callers keep default sampling. Core capacities and loss meanings do not
change. Final census retains the authored main's members and excludes the probe's
destroyed owners/components; logical close alone does not certify GPU completion.

Successful Content.Operation and Play.Census context formerly exceeded the Core
message cap. Only in component-probe sessions, EngineRuntime retains that complete
ASCII context as Probe.ContextPart groups (domain + session-monotonic serial,
zero-based index/count, payload at most 48 bytes, at most 12 parts). The protocol
stage names its separate namespace from Component.Part failure groups; World
travel does not reset either serial. Unrepresentable context or exhaustion emits
Probe.ContextLoss. Ordinary observer callbacks and non-component probe protocols
retain their original bytes. Native tests reconstruct every context group against
the observer's original message and require no global critical drop/truncation.

The new version-3 Levels declare each project's real custom codec, a forward scene
parent and an explicit camera target. Sidecar IDs and AdditionalLevelRoots are
authored inputs; the ordinary cooker supplies both platform catalogs. The existing
startup fixture adds the sample to its isolated Level-root catalog so native
scenario controls use the real production factories and cooked bytes.

## Retained development attempts

Raw output remains under ignored Saved/Validation/014/consumer-probes.

- project-tests-a1: 212/213 CombinedTests passed. The new expiry test incorrectly
  expected Ending in the following Frame; a public later-Update observer now
  verifies that state before reaping.
- windows-debug-a2/a3: host generation rejected incomplete authored sample
  object transforms/flags. The samples now supply the required explicit fields.
- windows-debug-a4: test compilation rejected implicit list conversion to the
  explicit RuntimeFailureInjection constructor. Production incremental linking
  also rejected COMDAT cache data; removing only the two generated .ilk files and
  relinking succeeded without a source/compiler-option workaround.
- development-a5: 215/217 CombinedTests passed. Both probe controls reached the
  graphics stand-in's incomplete surface description; test surface metadata is
  corrected before accepting scenario observations.
- development-a6/a7: both scenarios remained at visual readiness because the
  resource stand-in skipped frame acquisition. Its new opt-in frame delivery
  exercises the existing renderer/resource path; other resource tests keep the
  default skipped-acquire behavior and explicit fence control.
- development-a8/a9/a10: both scenarios completed all 100 cycles, camera, surface
  and Level cleanup observations, but critical retention correctly failed for
  overlong existing context records. ContentValidation's probe stage was also
  shortened to fit 31 bytes. The bounded opt-in context groups above resolve the
  remaining seven truncated records without increasing Core capacity.
- development-a11: 217/217 CombinedTests passed; both scenarios retained 534
  component-probe records, 603 total critical records, zero critical drop and zero
  critical truncation. This development execution precedes the final source-bound
  runner and its strengthened context-group reconstruction controls.
- windows-debug-final: compilation rejected a test's attempted registry-domain
  getter on the public read-only ObjectAccess. The control now obtains the domain
  from the original observed operation and checks reconstructed groups against it.
- development-a12: 217/217 CombinedTests passed, including exact complete context
  reconstruction and unchanged global no-drop/no-truncation assertions.
- android-debug-final: BuildOnly Failed with SourceFrozen=true because the
  in-process capture wrapper promoted an SDK XML warning from Gradle to a
  terminating PowerShell NativeCommandError. The unchanged official build entry
  runs in a separate process for android-debug-final-a2; its real exit code is
  checked. The original failed receipt remains intact.

## Verification

Run from the repository root; each report directory is fresh and immutable.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('CombinedTests','GameFrameworkTests','FoundationHostTests') -OutputDirectory Saved/Validation/014/consumer-probes/windows-debug-final-a2"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('CombinedTests','GameFrameworkTests','FoundationHostTests') -OutputDirectory Saved/Validation/014/consumer-probes/windows-release-final"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
python Tests/Documentation/verify-documentation.py
```

| Selection | Actual result |
| --- | --- |
| Windows Debug, LevelStreaming/Sandbox, focused native | Passed: GameFramework 217/217, Combined 217/217 (both project scenarios), FoundationHost 67/67; public compile contracts and compiler-include check Passed; solution build 0 warnings/errors |
| Windows Release, same focused selection | Passed: GameFramework 217/217, Combined 206/206 (configuration-applicable cases), FoundationHost 67/67; critical witness completeness/reconstruction and no critical drop/truncation remain enforced under Release sampling; solution build 0 warnings/errors |
| Android Debug, Sandbox/LevelStreaming, arm64-v8a | BuildOnly Passed, exit 0, SourceFrozen=true, same native fingerprint; APK and all declared native test targets compiled (22 hashed artifacts, including both project probe sources/tests); device execution NotRun |
| Android ordinary gameplay compile contracts | Passed: positive authoring/manager/component probes and expected rejection controls; android-contracts-final.log |
| Both Android-tagged project catalogs, real Windows-host checker | Passed: each has 0 Worlds, 6 Levels, 3 declared components, 33 catalog records and gameplayConstructors=0; Sandbox uses packaged composition bytes, ContentValidation uses its separate freshly cooked catalog; no Android execution inferred |
| Foundation boundary and negative fixtures | Passed, foundation-final.log |
| Module ownership/dependencies and negative fixtures | Passed, modules-final.log; 18 modules, 43 targets, 371 files; native reports separately bind actual compiler include extraction |
| Documentation and whitespace | Passed: 363 first-party pages, zero documentation failures; git diff --check |

Native report base revision: 76d8de7c2af9e9151a1215f3d0fbe3605f3f8873.
Final native build fingerprint:
74B8D58D64B23C7598CD345D121F0D985F228EB177B027042630F4F585D537F4.
The reports bind their actual base revision and dirty native inputs, never the
future commit. Each selected suite's binary/fixture/execution receipt is verified,
including any reported cache reuse. These are focused checks, not T097's matrix.

Debug report SHA-256:
659BA9EAFF1541AE6400DE720995DDCBFD630C4EFC2C83F19D2A6A7CC3EE20BC.
Release report SHA-256:
59636C153BCBF76F0BDB2B128BF326D72E1F342ADA3BB87CD3D279B0B6DA8DB5.
Android BuildOnly receipt (android-debug-final-a2/receipt.json) SHA-256:
58632A0A1FEA6DB57FEF8517511E2E2336411C8C54157289AA7A9F817623194A.
Android gameplay compile-contract log SHA-256:
AA529B215ED73BF9922B7ECF65B30DFAD6D656B34BECAA4D2869DF24D66620CA.
ContentValidation Android manifest SHA-256:
3750BB0C5097685A8DC6FED8901C6E6584F51B1B65A11CC1FFA751B8C855A4FC.
The Android build retains existing SDK/NDK compatibility warnings; no profile,
toolchain or platform graph was changed to suppress them. Build/cooked-byte and
headless results do not satisfy the later production/MuMu/physical-device gates.
Development attempts above retain their original non-passing outcomes and are
not substituted for these final source-bound reports.
