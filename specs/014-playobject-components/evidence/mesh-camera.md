# Feature 014 mesh and camera adapters

Scope: T059–T069, 2026-11-08. This is a focused native/compile checkpoint;
it does not claim feature closure, production visuals or device execution. Earlier
[scene evidence](scene-attachment.md) retains its original scope and outcomes.

## Implemented slice

StaticMeshComponent stores a whole-mesh/material pair, local visibility and
bounded last visual observation in its native payload. Constructor settings
are checked before author Prepare. Pair changes reject atomically; convenience
setters require the opposite selection. Hiding preserves selection and showing
restores World render content before drawable. Owner visibility gates every
mesh without changing child/local flags. Legacy root visual is separate.

Legacy and all mesh selections share the existing 64 unique-tuple ceiling,
including hidden/retiring selections. Asset readiness queries use the owner's
existing qualified scope/service. No component Asset scope, renderer graph,
material slot, shader format or native public pointer is added.

CameraComponent stores checked finite perspective settings. Public SetCamera
requires a Ready camera and valid current pose; it replaces the explicit legacy
owner/lens lane. Adding/configuring never selects. Both clear APIs clear either
lane. Candidate/cleanup ceilings reject public global view changes. A private
Host helper can stage only a fully started main camera before publication;
the authored key/provider integration remains T075–T076. Ending, unpublished
or invalid camera targets clear to an empty view without fallback. Surface
reload and owner/local mesh visibility preserve camera identity/selection.

Renderer and native ViewpointDesc/RenderScene/RenderItem contracts are unchanged.
The catalog registers both adapters and their tests on Windows and Android
through the existing GameFramework edges. Fixed ComponentRecord and mutation
array layouts/caps are unchanged; camera selection is World-owned copied data.

## Verification scope

New cases cover pair kinds/incomplete settings, exact 64-tuple admission,
deduplication, hidden reservations, local/owner visibility restoration, root
coexistence, lens intervals/nonfinite values, singular poses, explicit lane
replacement, Pending/candidate/cleanup/thread rejection, active removal and
surface identity. Lower suites cover four-part extracted values, foreign/empty
view scopes and exact shared claims/packet pins/incomplete submitted fences.

Fake visual observations prove query identity/state mapping only. Synthetic
Runtime content has no catalog/upload backing: its render rejection and full
four-item extraction are separate expected observations. Neither establishes
physical rendering or display readiness.

The combined managed scenario observes four extracted parts, then three after
part removal, then an empty frame after selected-camera removal. Logical Ending
clears drawable immediately; subsequent owner hide/show cannot restore it.
Constructor-selected visuals start with NotRequested even when the first status
read is a final cleanup read, without an earlier provider query.

## Actual validation

Raw paths below are relative to ignored Saved/Validation/014/t059-t069.
All final native selections bind input fingerprint
`3C5B3EB35035EFCF87B1949BEB94CC59F0073E59CEBD66E6E758B9B3DC6F0EC7`.
Their original pre-commit revision is
`0bc521d94d31a58ae2d44ded4a2e3b672650f172`; receipts retain the actual dirty/source
identity rather than claiming that the future commit already existed.
The current identity helper inventories unstaged/untracked paths relative to
the index. An initial pre-commit guard therefore rejected the fingerprint after
staging; repeating it before staging matched the exact native fingerprint above
(precommit-source.json). No native bytes changed between validation and commit.

| Selection | Actual result |
| --- | --- |
| Windows Debug / LevelStreaming / Sandbox, windows-debug-a3 | Passed: World 61/61, RenderCore 18/18, Renderer 15/15, GameFramework 216/216, Runtime 149/149 |
| Windows Release / LevelStreaming / Sandbox, windows-release-a2 | Passed: World 61/61, RenderCore 18/18, Renderer 15/15, GameFramework 216/216, Runtime 138/138 |
| Windows Debug / Legacy / Sandbox, windows-legacy-debug-a1 | Passed: World 61/61, RenderCore 18/18, Renderer 15/15, GameFramework 216/216, Runtime 149/149 |
| Windows ordinary-header/expected-failure controls | Passed: 109/109, including both new headers and public adapter calls |
| Android gameplay compile controls, contracts-android | Passed: 11/11; compiler execution only |
| Android Debug / LevelStreaming / Sandbox / arm64-v8a, android-debug-a1 | BuildOnly Passed: APK plus World/RenderCore/Renderer/GameFramework/Runtime test targets compiled; child exit 0, SourceFrozen=true, Execution=NotRun |
| Foundation boundary and negative fixtures, foundation-boundary-final.log | Passed |
| Windows module dependencies and negative fixtures, module-dependencies-windows-final.log | Passed; standalone CompilerExtraction=NotRun; native selections separately pass actual compiler-include validation |
| Documentation | Passed: 360 first-party pages, zero failures |

Windows builds compile both project applications with zero warnings/errors.
Each passed report, exact binary, fixture inputs and compiler evidence was
archived with Save-JetValidationSnapshot before later native builds. Android's
capture verifies all ten artifact entries as leaf files with SHA-256 hashes,
archives the APK, five suite binaries, catalog/build inputs and raw log, and
verifies every archived hash. Existing upstream Android macro warnings remain;
no Android runtime measurement or execution is inferred from compilation.

Windows measured ComponentRecord=160 B, SceneMutationRecord=32 B,
arrays=2,851,840 B, adapter requested=2,862,528 B, application=7,744 B against the
unchanged 4-MiB Framework cap. The copied camera target adds 64 B to the adapter
relative to the prior scene checkpoint. Component/mutation arrays and 8-MiB
native requested-byte semantics are unchanged. Both toolchains compile the
aggregate layout and identity-size assertions; Windows sizes are not presented
as Android runtime measurements.

Legacy and LevelStreaming execute the existing visual/lens compatibility cases
alongside the new adapters. PlayObjects-specific composition, Automation, Android
Release, device/production execution and the complete matrix remain later tasks.
No MuMu/physical ARM64/GPU screenshot/FPS/thermal/TSan acceptance is claimed here.
The private startup helper is compiled; authored camera-key/provider integration
and its runtime acceptance remain T075–T076.

## Repeat commands

Run native builds sequentially and use fresh output directories:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','RenderCoreTests','RendererTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t059-t069/windows-debug-a3"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Release -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('WorldTests','RenderCoreTests','RendererTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t059-t069/windows-release-a2"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile Legacy -Project Sandbox -SuiteIds @('WorldTests','RenderCoreTests','RendererTests','GameFrameworkTests','RuntimeTests') -OutputDirectory Saved/Validation/014/t059-t069/windows-legacy-debug-a1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -GameplayOnly -OutputDirectory Saved/Validation/014/t059-t069/contracts-android
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -CompositionProfile LevelStreaming -Project Sandbox -RunFixtureTests
python Tests/Documentation/verify-documentation.py
git diff --check
~~~

Use new directory names to repeat these commands; existing reports remain
immutable. Original SHA-256 receipt values:

- windows-debug-a3/Windows-Debug/report.json: `D2C7A0B63BF7F5569C605CCE9DCA5B7DAF4308D4B40EDF01AE7DB6105C3AB0E3`
- windows-debug-a3/Windows-Debug/snapshot.json: `BF5BBFAE7B8A31EAE33DC52BCAC0444EA0E1FECA4F0EC0ECE2D4174EF262D493`
- windows-release-a2/Windows-Release/report.json: `E24BD2E360D4D933F2E5B638ED36004B78660AE0E4EF910C86596A700D92CA09`
- windows-release-a2/Windows-Release/snapshot.json: `64FE65619DD9388BB3AEF071AACBF1FB50E4DEB046964790CBDD357DC3B6334F`
- windows-legacy-debug-a1/Windows-Debug/report.json: `0F7D2493CA88F191656D0822BA43BEF96247E2B86FC6699359DC08E982D22816`
- windows-legacy-debug-a1/Windows-Debug/snapshot.json: `1E2CCC5D2CAAE61AAC0B0427899E27DF1993FFA9594927412586792E4CD71A76`
- Windows-contracts.json (included in Windows snapshots): `FDA95465DF9F840541FCEE72A3E5CBF8E40BC87B503FC130F7CDE4C6C66F8B17`
- android-debug-a1.json: `79EB7CFA307AC05A2E3C9DD271AB2F44CB84C8EC81B7BD17E695AC1354AB05F8`
- contracts-android/Android-contracts.json: `23FADF0ACB424517F962CAEBE25FA546D11C9B560E06337D563A0876A1CC4854`

## Retained earlier attempts

- windows-debug-a1: Failed, GameFramework 209/210. The original lens test
  incorrectly included valid near/far choices in a rejection loop; it changed
  the lens before its unchanged-state assertion. The corrected test enumerates
  invalid values independently for each field. The original report/log remain.
- Development logs under Saved/t059-t069-development-* retain a failed MSBuild
  target selection (RuntimeTests was not the solution target name), the corrected
  passing solution build and an initial Runtime 148/149 result. That new test
  incorrectly expected rendering success for synthetic content without backing
  catalog/upload data; it now separately checks expected render rejection and
  complete extraction. These are development observations, not final receipts.
- windows-debug-a2 and windows-release-a1: Passed and archived for the prior
  input fingerprint `C69F8A6FA06F1E32015CF6A0BFE6D9EE715B9D9534F9AF96B830D0D7B51224CC`.
  Subsequent cleanup review added the unqueried final-status and Ending hide/show
  fixes plus the combined four-part/camera oracle. Final-source runs above were
  executed again; prior successful records are not relabeled or reused as proof
  of the later fixes.

## Governance and preservation

Pre/post-execution extension inspection found hooks: {}; no dispatch was required.
Constitution I–VII, accepted ADR-0027 and the maintained runtime layers govern
this slice. There are no new module edges, Forge capabilities, public native
pointers, per-component scopes or raised budgets. Existing checklists, accepted
ADR bodies and historical evidence remain intact. The pre-existing spec.md
Windows/MuMu clarification is preserved outside this task commit. Generated
packages, logs and snapshots stay ignored. Feature 014 remains open for T070 onward.
