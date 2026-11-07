# Feature 014 baseline ? T003

Date: 2026-11-07. Scope: unchanged pre-component behavior after T001?T002/G0.
ADR-0027 approval and maintained target contracts are synchronized. No component
runtime, Level-v3 decoder, measured component layout or device acceptance exists
by virtue of these baseline results. Only T001?T003 are requested in this execution.

## Source and toolchain binding

- Git revision: `b32d4e5ca8211ab38f5082d516af40bb69585718`; existing working changes were preserved.
- Native input fingerprint: `4BC6199D71A80613F1E7A213FACA959B2F53D95843C176D8DF1BA88C8EBF9406`.
- Native-run authored snapshot: `344C7726A79F3D2E3FD08422844AE21185AE024FC7D2259952C6A1FA099BF073`.
- Catalog SHA-256: `9DF4C3D9FFDB2147077D5C7C2F40B26A05170E0E4A1F0449F500D39E4118DBB7`.
- Maintained resource profile SHA-256: `FC8CD3EDEA74D545413E3FB86B033AA31862C276F3919925DD48EDB2149EEA29`.
- Windows validation toolchain key: `C5D8E4F487301870D7CC459FA6E4A6A3A2D99D284ED0E3801B9E1657E0A6EC20`.
- Android validation toolchain key: `C646D2A67F5B4D279B425F474FCF0BF00F579055CBE40CB918B032D091C5E8A9`.

Windows uses MSVC 14.29.30133; Android header contracts use NDK 21.4.7075529
clang. Exact executable/dependency hashes are retained in toolchains.json and the
native receipt/snapshot. The Windows key matches the native run. Documentation
and task-marker reconciliation changes DirtyFingerprint; it does not change the
native BuildFingerprint. source-identity.json records a later same-input snapshot.

## Observed outcomes

| Selection | Outcome | Exact scope |
| --- | --- | --- |
| Windows Debug / Native / LevelStreaming / Sandbox | Passed | Full applicable inventory: 26 Passed, 1 catalog NotApplicable; build was executed, not reused |
| Windows public-header/native-authority contracts | Passed | 98 cases, including 11 expected compiler failures; complete inventory is in the archived Windows-contracts.json |
| Android public-header/native-authority contracts | Passed | 98 cases, including 11 expected compiler failures; compilation only |
| Existing World/Level-v1 cooker | Passed | Both projects; deterministic multi-input closure, dependency-key invalidation and failed-publication preservation |
| Independent World/Level-v1 wire oracle | Passed | Both projects: 7 definitions, 34 catalog entries, 2 shaders each; scalar/semantic-key golden vectors |
| Existing Level-v2 cooker/wire oracle | Passed | Both projects: 4 definitions each, 6/7 catalog entries, 2 shaders; deterministic closure and rejected publication |
| Build-graph compatibility fixture | Passed | 12 Windows/Android ? Legacy/PlayObjects/LevelStreaming ? Sandbox/ContentValidation graph selections; not 12 native executions |
| Windows governance fixtures | Passed | ModuleDocumentation, Governance, GeneratedOutput, ModuleDependencies; Focused selection |
| Android governance fixtures | Passed | Same four checks; Focused host/graph selection, no device access |

Windows CoreMathTests is NotApplicable under the catalog because the same math
sources run in CombinedTests. This is not a skipped failure. SceneFrameworkTests
(15/15) and WorldLevelToolTests (22/22) are included in the native baseline.
Schema 3 remains unsupported at this point; no schema-3 acceptance test was weakened.

Native execution is one Windows Debug/LevelStreaming selection, with both projects'
registered checks and production applications built. It is not the complete
profile/configuration acceptance matrix. Android native binaries/APKs/device/GPU
execution, Release/Automation, physical ARM64, TSan and performance were not run.
Future component/layout gates remain open. Fixture IDs are generated per run;
within-run byte/key/timestamp determinism is tested, not identical random IDs
between executions.

## Repeatable commands

Run from `D:/working/prj/GameEngineNative/JetEngine`. Output directories are fresh
for this execution; choose new names for a rerun and preserve prior attempts.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -OutputDirectory Saved/Validation/014/baseline/native-windows-levelstreaming-debug

powershell.exe -NoProfile -ExecutionPolicy Bypass -Command ". ./Tests/Validation/ValidationEvidence.ps1; . ./Tests/Validation/ValidationReuse.ps1; Save-JetValidationSnapshot -ReportPath './Saved/Validation/014/baseline/native-windows-levelstreaming-debug/Windows-Debug/report.json' -ArtifactDirectory './Saved/Validation/014/baseline/artifacts'"

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/baseline/headers-android *> Saved/Validation/014/baseline/headers-android.log

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/world-level-cooker.ps1 -OutputDirectory Saved/Validation/014/baseline/old-schema-world-windows *> Saved/Validation/014/baseline/old-schema-world-windows.log

python Tests/Integration/WorldLevelWireOracle.py Saved/Validation/014/baseline/old-schema-world-windows/Sandbox-cooked
python Tests/Integration/WorldLevelWireOracle.py Saved/Validation/014/baseline/old-schema-world-windows/ContentValidation-cooked

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/level-centric-cooker.ps1 -Platform Windows -OutputDirectory Saved/Validation/014/baseline/old-schema-level-windows *> Saved/Validation/014/baseline/old-schema-level-windows.log

powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform All -Configuration Debug -Scope Fixtures -CompositionProfile LevelStreaming -Project Sandbox -CheckIds @('Governance','ModuleDependencies','ModuleDocumentation','GeneratedOutput') -OutputDirectory Saved/Validation/014/baseline/governance-fixtures"

python Tests/Documentation/verify-documentation.py
python -m unittest discover -s Tests/Documentation -p 'test_*.py'
git diff --check
~~~

The two wire-oracle outputs/exit codes are retained in oracle-world-v1.log and
oracle-world-v1-results.json. One initial fixture command failed in PowerShell
argument parsing before the runner started (exit 1, missing argument in array
syntax); the corrected command above produced the actual fixture reports. That
shell failure is not a fixture result and is not counted as Passed.

## Receipt hashes and preservation

Paths below are relative to ignored `Saved/Validation/014/baseline/`. Raw reports,
compiler logs, inputs and archived artifacts stay there; only this evidence index
is authored source. The native report's original cache pointers remain unchanged;
snapshot.json maps those original artifacts to 1576 preserved files under artifacts/,
including compiler/header/cached-fixture observations, so later builds cannot
replace the observed bytes. All native builds/checks ran sequentially.

| Raw receipt/input | SHA-256 |
| --- | --- |
| native-windows-levelstreaming-debug/Windows-Debug/report.json | 8CBB447D74E344728D904D69A36CB07BD1202A2BEA4378BAA59BE10FDD65C237 |
| native-windows-levelstreaming-debug/Windows-Debug/snapshot.json | FA859110AA6162BEECFC9DBA5E75ACA6AA0807B98EBD034C998C6B4BE2BE532F |
| headers-android/Android-contracts.json | FF5C6A0A017D208BAFA2594555B6BD076C9ACF018419B1210D0AD259339310DB |
| old-schema-world-windows/report.json | EEF8F8B77803ACA0EFB51426877F76B237FCA527B4F0CA88B2DF11896BA156B4 |
| old-schema-level-windows/report.json | 91F354E444E7B571DB5E79273C12ADEFDB052C832C6F9437B35494AE56D178C6 |
| governance-fixtures/Windows-Debug/report.json | 9C7EAFA2DC56C0C3A0872C8B248B4A1CED01701BE09134FBE032C8C8A247551D |
| governance-fixtures/Android-Debug/report.json | 931E63299D4BD083035ECD4B6057EC9595E70538FBA2DF3D991D1C153B33016B |
| baseline-inputs.json | B02B93B31F7C5ADB7B6F63C40AEA3E03004D0730718E5E7467CDAB908D912800 |
| protected-inputs.json | 922031CFC9BB7413BD55F4CA845C74E193006BB11355FFD50120A01E80C07EE2 |
| toolchains.json | DD60076B78DDBD6A2087DF64FF31E0866F07EEA0B58D1F9E7A407D115128DF90 |

The protected-inputs inventory contains 209 complete tracked/catalog-discovered
historical feature/accepted-ADR/constitution files, independently of search
exclusions; all hashes were rechecked unchanged. Original accepted ADR 0001?0026,
closed feature markers and requirement checklist files were not edited. The
read-only requirements checklist passed 16/16; its pre-approval note remains a
review snapshot, while actual acceptance is recorded in ADR-0027.

Git/ignore setup was verified: existing C++/Python/generated/IDE/log/environment
patterns cover the detected setup and Saved/Validation/014/baseline is ignored.
No Docker/Node publishing/Terraform/Helm setup requires another ignore file.
Extension hooks were empty before implementation and remained empty at the
mandatory post-execution check. Final documentation/source/hash verification is
retained under the same ignored baseline root.
