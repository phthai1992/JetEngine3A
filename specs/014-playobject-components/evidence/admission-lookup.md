# Feature 014 admission and lookup slice

Scope: T013–T020. Component hook dispatch (T022), diagnostics implementation
(T021), mutation/removal and device acceptance remain separate tasks. T015 is
test authoring against those later APIs. Its sources are catalogued, with cases
behind JETENGINE_COMPONENT_DIAGNOSTIC_CONTRACTS until T021 supplies the
emitter/query/bridge and real-emitter test driver. No diagnostic
execution or full US1 acceptance follows from authoring them.

## Behavior

Owner and component registration share the existing type ceiling, including the
automatic SceneComponent root metadata. Owner/root count, byte and sequence
admission checks precede construction. Native admissions are sequential, outside
the ObjectTable binder. A second admission failure returns no owner ref, retains
the provisional owner/charge, and drains it through existing safe points.

OnCompose receives an invocation-limited builder. Initial components copy keys
and settings, duplicate/reserved keys reject without construction, and the
complete initial spatial graph is checked before owner Prepare. Ordinary Add
constructs a Pending component synchronously without lifecycle hooks. Owner and
same-owner component facades provide copied inspection/enumeration and typed
checked borrows; capacity rejection leaves list output unchanged.

Ready predicate tests deliberately control private phases/issuers to isolate
lookup from T022. They do not assert that Prepare/Start ran. Component native
payloads remain Pending in ordinary execution in this slice. Unprepared native
members drain with their owner; entered lifecycles cannot be certified without
Release. Keys/native charges survive until native identity reaping.

## Validation record

Execution is recorded here after the final source-frozen validation run. Raw
attempts remain under ignored Saved/Validation/014/t013-t020. Earlier Failed
receipts retain their actual status and are never overwritten.

Windows attempts a1–a3 are Failed. a1 found declaration/const/binder lookup
compile errors; a2 rejected changed native inputs during validation; a3 compiled
but rejected uncatalogued diagnostic test files during compiler dependency
extraction. The diagnostic sources now belong to their owning verification
targets with explicit test-first case guards. No boundary checker was weakened.

Direct development execution after a3 found an access violation in the new ABA
test: it used the deliberately expired ref to find the record to restore. The
dump was inspected with CDB; the fixture now retains its record directly across
the simulated identity change. This failed run/dump analysis remains separate
from final evidence. Legacy native census/budget assertions now include the
automatic root; their owner hook counts, Entity counts and aggregate caps are
unchanged. Tiny terminal-invocation fixtures reserve root capacity plus Compose
invocations while retaining their original exhaustion/cleanup oracles.

Windows a4 completed compiler/header dependency extraction and executed the
suite: 136/138 Passed. Both failures were old native-census/free-list assertions
after adding counted roots. The old ABA oracle now checks that the stale owner
ref remains Expired when its native slot is occupied by a replacement root;
it retains actual slot reuse and generation-change assertions.

Full Windows Debug/LevelStreaming runs windows-final-a1 and windows-final-a2
Passed, with GameFramework 139/139 and 140/140 respectively. The latter adds
explicit candidate due-boundary overflow controls before either constructor.
Its snapshot was saved before further builds. An attempted a1 snapshot was
unavailable after shared host inputs had already rebuilt; a1 is a scoped prior
observation, not reusable evidence for the final source.

The subsequent nested-sibling control retains the receiver component in its
borrow key while validating the current outer component independently. Ending
the receiver must cancel its saved sibling borrow while the outer component
remains eligible. Final validation below binds this version.

## Final results and limits

Windows Debug/LevelStreaming/Sandbox windows-final-a3 Passed all 26 applicable
native suites; CoreMathTests is the catalog NotApplicable entry because its
cases execute in CombinedTests. GameFramework Passed 141/141, including 15 new
admission/lookup cases in addition to the eight G1 foundation cases. Runtime
Passed 147/147, ObjectRuntime 56/56, World 47/47, SceneFramework 15/15 and
WorldLevelTool 22/22. Both project applications built. The report and exact
observed artifacts were snapshotted before the Android build.

Windows and Android ordinary-header/native-authority compile contracts each
Passed 103/103. Focused ModuleDocumentation/Governance/GeneratedOutput/
ModuleDependencies fixtures Passed on both platforms. Foundation boundary and
its negative controls Passed. Documentation verification Passed 353 first-party
pages and all 21 documentation tests. Generated evidence remains ignored;
reviewer checklists and accepted ADR bodies were not edited. Pre/post hook
inspection found hooks: {}; no dispatch was required.

Android Debug/LevelStreaming/Sandbox ARM64 applications, native test targets and
APK built successfully. Native GameFramework assertions compiled on that graph.
No device was selected, installed to or executed. T015's five diagnostic cases
are authored behind JETENGINE_COMPONENT_DIAGNOSTIC_CONTRACTS and are not counted
in 141/141; T021 must provide the query/emitter/critical bridge and real-emitter
driver before enabling them. No Release/Automation run, separate composition
matrix, full component lifecycle, mutation, Level-v3, production render or device
acceptance is inferred. T021 onward remain unchecked.

## Actual layouts

Windows record/accounting values come from the executed ComponentLayout line;
root/owner native sizes come from the current binary's module-qualified PDB type
inspection with CDB. The first unqualified CDB size query failed symbol resolution;
windows-payload-layout-a2.log contains the successful inspection. Android values
are constants in LLVM IR compiled with the actual native GameFramework compiler,
target, macros and include flags. The isolated probe adds only measurement flags
and returns sizeof/alignof plus the authored accounting functions. Its command,
probe, compiler log, IR and hashes remain in android-layout. This is compile
inspection, not Android execution.

| Quantity (bytes) | Windows MSVC | Android clang ARM64 |
| --- | ---: | ---: |
| PlayObject native base / automatic SceneComponent root | 176 / 304 | 176 / 304 |
| ComponentRecord / alignment | 160 / 8 | 160 / 8 |
| SceneMutationRecord / alignment | 32 / 8 | 32 / 8 |
| ComponentOwnerLinks / owner Record / tagged Command | 12 / 576 / 8 | 12 / 576 / 8 |
| Issued AccessKey | 104 | 104 |
| PlaySessionAdapter | 10320 | 10304 |
| Accounted arrays | 2851840 | 2851840 |
| RequestedBytes | 2862160 | 2862144 |
| Application source / fixed arena | 7736 | 7736 |
| Framework metadata cap | 4194304 | 4194304 |

No budget was raised. The native-cap oracle admits 2048 small owners plus roots
at 983040 requested bytes, or 252 large owners plus roots at 8378496 bytes under
the unchanged 8388608 cap; the next constructor is rejected. Requested native
bytes exclude nested user allocations and allocator overhead as before. These
are scoped requested-byte/layout observations, not process peaks/performance.

## Repeat and receipt provenance

Run from the repository root, choosing fresh output directories to retain earlier
attempts. Native builds sharing generated roots run sequentially.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -OutputDirectory Saved/Validation/014/t013-t020/windows-final-a3
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/t013-t020/headers-android-final
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform All -Configuration Debug -Scope Fixtures -CompositionProfile LevelStreaming -Project Sandbox -CheckIds @('ModuleDocumentation','Governance','GeneratedOutput','ModuleDependencies') -OutputDirectory Saved/Validation/014/t013-t020/governance-final"
~~~

Save-JetValidationSnapshot in Tests/Validation/ValidationReuse.ps1 preserves the
Windows report before another build; load ValidationEvidence.ps1 first in a
PowerShell process using ExecutionPolicy Bypass. Android selected APK/native
artifacts are separately copied and hashed in android-build-report.json. The
measurement helper retained in the raw root derives its command from ninja -t
commands GameFrameworkTests, replaces only input/output/dependency flags and adds
-O2 -mllvm -inline-threshold=1000000 -g0 -S -emit-llvm. It returns 15 distinct
constants, including root/owner payload sizes. No generated product file was
edited as source.

- Revision: b913e8a1f9b7fa1b8f94d250190bad1f199bdd9d (authored changes remain local).
- Shared Windows/Android native-input fingerprint: EBF7B5CB915D889EC594D74AB374217D6EC4DDCDD9331927ABB448CCD132854C.
- Module catalog SHA-256: C42311C5E2E42C15B0D97EDAD0EDCFD89BA5710518D27055C6A211289E9A9D9A.
- Android compiler SHA-256: 7C0960B1C7C552255E734A7EA8BA9D240D8199C0B6632F9C62E0455D2DA2C06C.

Paths below are relative to ignored Saved/Validation/014/t013-t020. The complete
machine-readable inventory is receipt-hashes.json; original attempt reports are
unmodified. Workflow/architecture prose may be reconciled after execution under
the runner's BuildInputs source scope; native inputs remain identical.

| Receipt | SHA-256 |
| --- | --- |
| windows-final-a3/Windows-Debug/report.json | 6F7140E6D65D4EE5E45273487B2CFB911EF5BFFFCBA7132C3340161461B631DE |
| windows-final-a3/Windows-Debug/snapshot.json | 9410E630CBC2DD9B5E980D8B64BA18091C188D3D4214EEA656F3D827D974733A |
| android-build-report.json | DE4D83FE558BA71D212D5272D418F9A1921BC6EF4F6D772B3911AC25BF78256F |
| android-layout/report.json | 832E49F771750AB1F3725A2CC6F60E374A1F75E1988D5F54D6CCBF2B74C9516B |
| headers-android-final/Android-contracts.json | 0B0E4DA733CC0F340D6389F9C797633FFB7302523FA683BE8C5318937FB5FB4C |
| governance-final/Windows-Debug/report.json | 88BEC98F27BCF0B9F2C5406E93425539D40C7A8D498E3981A2B5341936B924D3 |
| governance-final/Android-Debug/report.json | 5C02FC73B657F5EB3AEC6147A939A2EF77424D3EECE82D4CE1E6733675CCF0F1 |
