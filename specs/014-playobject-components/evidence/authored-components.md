# Authored components and guarded Level upgrade

Scope: T080-T085, 2026-11-08. Implementation and focused validation for US6;
this record does not close Feature 014 or claim component production/device acceptance.

## Implemented behavior

WorldLevelTool supports explicit --schema 3 new-level/create-starter; no-flag
schema-2 behavior remains supported. V3 starter uses declared mesh/camera members,
explicit dependencies and an owner/key camera target.

LevelUpgradeV3 uses operation-isolated schema-2 plans, real-codec receipts and
journals. Dry-run records full authored inputs and exact before/after bytes without
changing source. Apply rechecks source/sidecar identity, deterministic conversion,
preimages and checked artifact/codec hashes. Resume and rollback use the existing
file/hash/locking/publication primitives only after operation-specific validation.
World/schema-1 entry points reject schema-2 records and vice versa. Existing World
source/destination/new-ID guards remain enforced.

Conversion keeps Level AssetId/sidecar bytes, owner UUIDs/custom data and opening
references. It maps old visual/viewpoint records to legacy_visual/legacy_camera
with identity local placement. Existing dependencies retain their order; missing
visual mesh/material IDs append in first object appearance order, mesh before
material, deduplicating exact IDs. Conflicting keys, unsupported versions,
modified preimages/after-images or user edits reject before unsafe publication.

Sandbox registers sandbox.health v1 with integer maximum in 1..10000;
ContentValidation registers validation.lifetime v1 with finite seconds in (0,60].
Each real application and checker uses the same project-owned descriptor. Decode
stores pure charged settings; construct copies them. Host checker validation now
shares production PreparedLevel graph/camera/type/native-admission logic and
reports gameplayConstructors=0. Roots and declared components count toward native
and aggregate admission; no new pool, module edge or raised budget is introduced.

## Repeatable validation

Raw reports/packages/logs remain under ignored
Saved/Validation/014/authored-components. Final source-bound outcomes and hashes
are recorded below. Native receipts bind their actual base revision
and dirty build fingerprint, never a future commit. Documentation changes are
outside that native fingerprint. Original failed attempts stay intact.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-cooker.ps1 -Platform Windows -OutputDirectory Saved/Validation/014/authored-components/cooker-windows-fresh
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-cooker.ps1 -Platform Android -OutputDirectory Saved/Validation/014/authored-components/cooker-android-fresh
python Tests/Integration/WorldLevelWireOracle.py
python Tests/Documentation/verify-documentation.py
```

The fixture runs the registered SceneFramework/WorldLevelTool and both project
codec controls through run-validation.ps1 before cooking isolated project copies.
It checks deterministic bytes/timestamps, structural/semantic negative cases,
real custom descriptors and a real-checker-certified explicit migration. Native
preload/activation/cancel controls are headless Windows host observations; Android
cooked bytes and compilation are separate from Android runtime execution.

## Retained development attempts

- red: Failed because native inputs changed while the first runner was active;
  no suite result from that report is claimed as a passing gate.
- windows-debug-a1: pre-final focused validation Passed: SceneFramework 25/25,
  WorldLevelTool 28/28, both project codec/entry suites 2/2 and both existing pure
  content checkers 1/1. Subsequent changes add a dependency/custom-data preservation
  oracle and factor shared receipt artifact checks without weakening protocol gates.

- cooker-windows-a1: Failed because the fixture incorrectly expected generic cook
  to reject undeclared codec dependencies. The real checker owns that rejection;
  the fixture now tests structural atomic failures and semantic rejection separately.
- cooker-windows-a2: Failed because the unsupported-version mutation did not change
  CRLF source. The control detected this instead of publishing a false pass;
  the final fixture handles both newline forms.
- cooker-development-a1: Failed on unrelated Config/README.md and migration metadata
  being subjected to output-path grammar. Inputs now compare against the complete
  inventory; only outputs use the narrower selected-Level path guard. Unit fixtures
  include those unrelated Config files.
- cooker-development-a2: DevelopmentPassed for isolated cooker/helper assertions;
  Native=NotRun/DevelopmentOnly. It is not substituted for the final registered run.

## Final observed outcomes

| Selection | Actual outcome |
| --- | --- |
| Windows Debug / Sandbox / LevelStreaming native | Passed: SceneFramework 25/25, WorldLevelTool 29/29, SandboxLevelEntry 2/2, ContentValidationLevelEntry 2/2; build 0 warnings/errors |
| Windows host Release tools and both real checkers | Passed through both isolated fixture runs; gameplayConstructors=0 for valid and migration candidate preflight |
| Windows cooked component fixture | Passed for both projects; 2 structural and 4 semantic negative controls per project; deterministic bytes/timestamps; real-codec certified migration journals Committed |
| Android cooked component fixture | Passed for both projects with Android-tagged keys/bytes, independent wire oracle and the same real Windows host codec checks; no device execution |
| CLI defaults / explicit schema 3 | Passed for new-level and create-starter, with validate; default schema remains 2 |
| Android Debug / Sandbox / LevelStreaming | BuildOnly Passed, exit 0, SourceFrozen=true; APK and native test targets compiled, including both project codec controls and SceneFramework; execution NotRun |
| Architecture / documentation | Current foundation and module source audits Passed; earlier negative fixture controls Passed; native report separately records actual compiler include extraction |

V1 retains original parse/wire vectors and upgrades without a local viewpoint;
v2 retains default starter/local-view meaning and in-place visual/lens conversion;
v3 exercises declared mesh/camera/forward parents plus sandbox.health and
validation.lifetime using real project descriptors. Missing dependencies, bad
project values and unknown type/dataVersion are codec failures; generic successful
cook alone does not certify them. Native controls measure zero construction for
Loaded preload/cancel and retained-config activation separately from host checking.

Migration controls cover source/sidecar/UUID stability, custom data and opening
references, dependency order/deduplication, exact preimages, tampered after-images,
wrong-operation plans/receipts/journals, interruption/resume/rollback and user edits.
V2 rollback also checks its sealed receipt's protocol/source/plan binding before
using verified backups; recovery does not require old build artifacts to remain
available. Resume rechecks the actual checked artifacts/codecs. Schema-1 World
migration retains its original operation-specific guards and native controls.

Final native base revision: `2ae0edf64067e03df91342c53bbbda5be2276f0d`.
Windows execution and Android compilation share build fingerprint
`2516ECF4822945BCE1C6F3C839C133A6D5A9BC837F67FE5D6CE8880CA586F718`.
The Windows native snapshot, both fixture receipts/packages/codec sources and
Android APK/test/log artifacts have 1,780 archived file records rehashed successfully
in delivery-hashes.json. CLI and standalone source-audit receipts are listed below.

| Raw receipt relative to Saved/Validation/014/authored-components | SHA-256 |
| --- | --- |
| cooker-windows-final/report.json | `EBA86491D8F84F48A1F553A349236572B54042B24127B749CFBC96EDE8CD6659` |
| cooker-windows-final/native/Windows-Debug/report.json | `2E549DF68FBC01E63A707A1615B378697FFA905159BEAFB8D83C946781E17FB4` |
| cooker-windows-final/native/Windows-Debug/snapshot.json | `E011355D72001BEF57CA26E3B73C76AEF4DC35E6902E46EC8DCCCEF75F6696EA` |
| cooker-android-final/report.json | `58EBCFA996ED7CF65F3FB6F6E0B246DBA327CB44F11727B722F6837BD0F48A31` |
| android-debug-final/report.json | `72F25B8EF1FE775C9C7C9A497950985AA3F7ECB5325E809F0D150CC35BCAD3D3` |
| fixture-archives.json | `66518FB976E6534BDAF5D25C9748F26452049EF5C996619208ED16EE74FBEA04` |
| delivery-hashes.json | `EEA2DBAAF1A7DFEA4C24C7C5B4560978E6DE56EDD86B280C2A5087AE3A672CE7` |
| cli-final/report.json | `4A534A951CB869383DA3AAD343E270D84326B6B4884265D601A435C68A0FE05D` |
| foundation-final.log | `CB80616549256D3B5166642E7F17D1F52CA472FF1C50D5D8BFD8DA1FBBBBECB1` |
| module-dependencies-final.log | `57E21B76D1C421CADC41027E237417DBA6AC99984038E40231B648FF27832795` |

Fixture inventory selection resolves Windows/Fixtures/ComponentCooker and
Android/Fixtures/ComponentCookerAndroid to the authored runner. Documentation
verification passes after reconciliation; generated outputs remain ignored.

This is focused US6 evidence. Full configuration/profile matrices, real component
production/render/resource observations, MuMu execution and Feature 014 closure
remain T086 onward. Android clang/APK success and Android cooked-byte validation
are not MuMu or physical ARM64 execution results. No FPS/thermal/TSan/total-process
peak claim follows, and no production source was automatically migrated.
