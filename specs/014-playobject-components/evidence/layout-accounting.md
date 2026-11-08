# Feature 014 G1 layout and accounting

Scope: T004–T012 component foundation. Native component admission, lifecycle,
lookup, scene mutation and Level-v3 remain later tasks. G1 compilation/layout is
separate from component runtime and Android device acceptance.

## Accounting model

One PlayWorldState owns fixed arrays of ComponentRecord, SceneMutationRecord,
component creation order and owner links. Keys live inside ComponentRecord; shared
diagnostics do not clone FailureSummary into every member. Native settings and
transforms belong to the later charged native payload/World implementations.
Every potential component has a bounded scene-mutation slot, including behavior
capacity; there is no uncharged sparse map. Root capacity is included, with native
owner/root transactional admission still scheduled for T017–T018.

ArrayBytes includes all component and existing owner/order/type/tagged-command
arrays with alignment. RequestedBytes adds aligned adapter storage. Content
admission additionally checks provider-reported metadata plus the application
source and ContentSessionLease before invoking its factory. The fixed application
arena (64 KiB ceiling), plan pool (4 MiB), requested native bytes (8 MiB) and
per-native-object request (64 KiB) retain their separate existing meanings.

All work shares 4096 commands. Component creation uses the shared creation and
boundary counters; creation/operation sequence helpers reject before exhaustion
can wrap. Component phase Prepared maps to public Pending. Keys remain reserved
while occupied, including Ending/Retiring; only certified reaping may clear them.
Actual component admission/reaping remains future story work.

Both application-factory and arena validation compute checked
R = 2*(maxObjects+maxComponents)+8+3*maxLevels. At defaults R=20536. The arena
prepays all configured Level cleanup additions; acquiring/recycling a Level
does not charge them again. maxLevels defaults to the existing ceiling of 16.
Old tiny eager-only epoch fixtures explicitly select zero component/Level
capacity; their original saturation/cleanup assertions remain in force.

## Execution record

Windows Debug/LevelStreaming full native inventory passed: 26 applicable suites
Passed and one catalog NotApplicable (CoreMathTests executes inside CombinedTests).
GameFramework passed 126/126, including eight new foundation cases. Other current
compatibility coverage includes SceneFramework 15/15, WorldLevelTool 22/22,
ObjectRuntime 56/56, World 47/47 and Runtime 147/147. Both projects' applications
were built. This is one configuration/profile selection, not a feature matrix.

Android Debug/LevelStreaming/Sandbox ARM64 native targets and APK built through
the authored build script. The native GameFramework test source compiled both
record/scene bounds and the default aggregate-size assertion. No device was
selected, installed to or executed. Its runtime test assertions are unexecuted.

Both platforms' ordinary-header/native-authority compiler contracts passed
103/103, including 11 expected compiler failures each. The five new public headers
are included automatically through the existing catalog public-root inventory.
Focused ModuleDocumentation/Governance/GeneratedOutput/ModuleDependencies fixtures
passed for Windows and Android; Foundation boundary and its negative controls
also passed. The 209-file baseline protected-history inventory remains unchanged.

## Actual native layouts

All values are bytes at default 2048 owners/8192 components/4096 shared commands.
Windows values come from the executed GameFrameworkTests ComponentLayout line.
Android values come from constant return values in native ARM64 LLVM IR using
the actual GameFrameworkTests compiler/target/macros/include flags. The probe
includes the authored accounting implementations; only measurement optimization
and output flags differ. It evaluates ArrayBytes/RequestedBytes themselves,
without executing an Android binary. Raw probe, command, compiler log and IR are
retained under android-layout-a3 in the ignored evidence directory.

| Quantity | Windows MSVC | Android clang ARM64 |
| --- | ---: | ---: |
| ComponentRecord / alignment | 160 / 8 | 160 / 8 |
| SceneMutationRecord / alignment | 32 / 8 | 32 / 8 |
| ComponentOwnerLinks | 12 | 12 |
| Existing owner Record | 576 | 576 |
| Tagged Command | 8 | 8 |
| Issued AccessKey | 104 | 104 |
| PlaySessionAdapter | 10320 | 10304 |
| All accounted arrays | 2851840 | 2851840 |
| RequestedBytes (adapter + aligned arrays) | 2862160 | 2862144 |
| Application source / fixed arena | 7736 | 7736 |
| ContentSessionLease | accounted via sizeof | 24 |
| Framework metadata ceiling | 4194304 | 4194304 |

The aggregate includes 1605632 bytes for component records/mutations/order and
24576 bytes for owner links, not an 8192-fold clone of the large owner record.
Content providers additionally reserve their reported metadata and the aligned
source/lease costs before invocation. A provider exceeding that remainder,
including a SIZE_MAX report, is rejected before CreateSession is called. Existing
exact-boundary no-content admission tests and unchanged default content startup
tests passed. No resource ceiling was raised or silently lowered.

The eight new cases cover key syntax/copy/output preservation and defaults;
key reservation in every phase/owner generation; shared tagged commands and
finite sequence/boundary/cohort controls; aligned/overflow accounting; checked
terminal cleanup through saturation and Level recycling; provider/lease admission;
captured/current component-issuer rejection, nested owner narrowing and thread
checks; and invalid configured ceilings. They do not replace later functional
component admission/removal/lifecycle tests.

Initial Windows runner attempts a1/a2 failed during host-tool generation because
the new headers named a nonexistent ownership header. Core::Owned is provided
by RuntimeResult.h; the redundant includes were removed. The failed reports are
retained under Saved/Validation/014/g1/windows-levelstreaming-debug-a1 and a2;
they are not passing evidence.

The first two Android measurement extractions compiled successfully but failed
to extract ArrayBytes because normal optimization did not fold all accounting
calls to constants. Their IR/logs remain under android-layout and android-layout-a2.
The third extraction raises the measurement-only inline threshold and records
actual constant results. These extraction attempts are not Android native-test
execution or failures of the layout assertions.

## G1 outcome and scope

G1 Passed on 2026-11-07 for T004–T012. Windows Debug Legacy and PlayObjects
focused GameFramework/dependent selections each passed all 16 selected suites;
both applications built in each profile. The source/native input fingerprint is
unchanged across these runs. Android old profile combinations are covered by
the existing build-graph/governance fixtures, not extra APK/device executions.
No Release/Automation, component runtime, render/device, peak/process-allocation
or performance acceptance is inferred. T013 onward and final T100 accounting
remain unchecked. The foundation methods documented as declarations are not
advertised as implemented runtime authoring APIs.

Documentation verification passed 352 first-party pages with zero failures;
all 21 documentation tests passed. git diff --check passed. Existing ignore
rules cover C++/Python/IDE/log/environment outputs and the entire raw evidence
root; no additional Docker/Node-publishing/Terraform/Helm setup was detected.
The requirements checklist remains read-only and passed 16/16. Pre/post extension
hook inspections found hooks: {}; no dispatch was required. Original accepted
ADRs, baseline reports and reviewer checklist markers were preserved.

## Repeatable commands

Run from the repository root with fresh ignored output directories; preserve
prior attempts. Native builds sharing generated roots run sequentially.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -OutputDirectory Saved/Validation/014/g1/windows-levelstreaming-debug-final

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Android -OutputDirectory Saved/Validation/014/g1/headers-android-final

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile Legacy -Project Sandbox -Module GameFramework -OutputDirectory Saved/Validation/014/g1/windows-legacy-debug-final

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile PlayObjects -Project Sandbox -Module GameFramework -OutputDirectory Saved/Validation/014/g1/windows-playobjects-debug-final

powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& ./Tests/Validation/run-validation.ps1 -Platform All -Configuration Debug -Scope Fixtures -CompositionProfile LevelStreaming -Project Sandbox -CheckIds @('ModuleDocumentation','Governance','GeneratedOutput','ModuleDependencies') -OutputDirectory Saved/Validation/014/g1/governance-final"

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
python Tests/Documentation/verify-documentation.py
python -m unittest discover -s Tests/Documentation -p 'test_*.py'
git diff --check
~~~

Snapshot each successful Windows report before another build, using
Save-JetValidationSnapshot from Tests/Validation/ValidationReuse.ps1 after dot
sourcing ValidationEvidence.ps1 and ValidationReuse.ps1. Snapshot manifests below
bind original artifacts to preserved copies; original reports are unmodified.
Android APK, native GameFramework test/contract executables and generated CMake
input are separately copied/hashed in android-artifacts.json.

To repeat the compile-only Android measurement, obtain the real compiler command
for PlayComponentLimitsTests.cpp with ninja -t commands GameFrameworkTests in the
generated NativeTests/Debug directory. Replace its input/output/dependency flags
with a probe including the authored Private/PlayComponentState.cpp,
PlayWorldState.cpp and PlayApplication.cpp. Return sizeof/alignof of the table's
types plus PlayWorldState::ArrayBytes(PlayLimits{}) and
PlaySessionAdapter::RequestedBytes(PlayLimits{}) from distinct extern C functions.
Keep target/macros/include flags; append -O2 -mllvm -inline-threshold=1000000 -g0
-S -emit-llvm. Inspect the constant ret i64 values. The exact native and derived
commands, probe bytes, compiler hash and IR are preserved in android-layout-a3;
the local repeat helper is measure-android-layout.py in the raw evidence root.
This compile inspection never requires a device serial.

## Source and immutable receipt binding

- Git revision: b32d4e5ca8211ab38f5082d516af40bb69585718; pre-existing local work retained.
- Native input fingerprint: A47863547E1085FEF0A02DD205986CB42CBF2B1CDC388F1B57E7A91E1DCAC074.
- Module catalog SHA-256: 11709B65165F38B41002FEBABEA7CEF6BC9C3D0625175862CBE81D2951F7C606.
- Unchanged resource-profile SHA-256: FC8CD3EDEA74D545413E3FB86B033AA31862C276F3919925DD48EDB2149EEA29.
- Windows validation toolchain key: C5D8E4F487301870D7CC459FA6E4A6A3A2D99D284ED0E3801B9E1657E0A6EC20 (MSVC 14.29.30133).
- Android compiler SHA-256: 7C0960B1C7C552255E734A7EA8BA9D240D8199C0B6632F9C62E0455D2DA2C06C (NDK 21.4.7075529, aarch64 Android API 30 native-test target).

All paths below are relative to ignored Saved/Validation/014/g1/. Windows header
contracts/logs/compiler inputs are included by the archived report/snapshot;
Android compiler contracts are retained directly. receipt-hashes.json duplicates
this machine-readable hash inventory.

| Receipt / input | SHA-256 |
| --- | --- |
| windows-levelstreaming-debug-final/Windows-Debug/report.json | 07BEFB4ED107BE0FC7B8485B348130385BF97B54E17F00ED9BD4575CFB3AA91B |
| windows-levelstreaming-debug-final/Windows-Debug/snapshot.json | 329EE9050D46565E7D6AE80C05AC13B45DA1F0A55D9CEED7A7CA510BDFF1987A |
| windows-legacy-debug-final/Windows-Debug/report.json | 72598E8EF619E8022BB3C08E0D23DBDABC052AC3537B1E6F864B0899431039AE |
| windows-legacy-debug-final/Windows-Debug/snapshot.json | 5FBFFE1600BD8D060906AC528DF482232A20CBB81738A958AADC1C0CA3E43B21 |
| windows-playobjects-debug-final/Windows-Debug/report.json | 128FC819C3E78A0321464A85FA516A3DFD1F88500D551657755015D6A18D18AB |
| windows-playobjects-debug-final/Windows-Debug/snapshot.json | 07D3D6266EA014A819967330031FD3DFAC2305082CBE948F7A4FF6F3B0E764AE |
| android-build-report.json | 724EC22792E4C1A2E5F506B4262361B66DAF21D2EDEF4C14FE39AF55D1A27A49 |
| android-artifacts.json | 21B078652FD3FE24282781BE10AD1F687FB8621FAA9EA3E8D1560010562875A1 |
| android-graph.json | 8DC13B7820D6B16DC764FAB5F93736E2BC228DAE8A06424B332157DE387C5686 |
| android-layout-a3/report.json | BA37845F191A351A42C5102AF240479C095C3627BF84AAFAFEF2585F624E818F |
| android-layout-a3/layout.ll | 6632BBA9960803F10C86585C5DB0CAF0DEF6632036FBE1B8743767D59BAFE46E |
| headers-android-final/Android-contracts.json | BF2139086C538B789348BDC7474E8F3E97AAE81D18884E0F3A9114A0BE345AE2 |
| governance-final/Windows-Debug/report.json | 1821DB382228B0C10974B6C2DE215B72AF52CE64FB24111156495C76AB06966B |
| governance-final/Android-Debug/report.json | 24B5B4C6FB9E2EEBF0D3DA735DF8683F556D554473DF851BB44F975D3B5BD11B |
| foundation-boundary-final.log | 5B31542815FFE55091D6955C554B23B03C014C6E91EE1A84E614D78030EB414D |
| protected-history-check.json | F4360272246CAAF83C3D07B53AABB933D3A7DD3A4ED46F4A7029236A800B9201 |

## Final implementation accounting (T100)

This final table is measured by actual native GameFrameworkTests executions in
[the complete platform matrix](platform-matrix.md). It supplements the original
G1 measurements above without changing their historical values or hashes.

| Quantity | Windows MSVC | Android clang / selected MuMu |
| --- | ---: | ---: |
| ComponentRecord / alignment | 160 / 8 | 160 / 8 |
| SceneMutationRecord / alignment | 32 / 8 | 32 / 8 |
| ComponentOwnerLinks | 12 | 12 |
| Owner Record | 576 | 576 |
| Tagged Command | 8 | 8 |
| Issued AccessKey | 104 | 104 |
| PlaySessionAdapter | 10768 | 10752 |
| Aligned arrays | 2851840 | 2851840 |
| RequestedBytes: adapter + arrays | 2862608 | 2862592 |
| Application source / fixed arena | 7744 | 7744 |
| Metadata ceiling | 4194304 | 4194304 |

Windows original native log: `Saved/Validation/014/completion/final-matrix-a1/cells/Windows-LevelStreaming-Debug-Sandbox/0383b00d/Windows-Debug/GameFrameworkTests.log`; SHA-256 `DC5232C6D74AF9DBDE5619A23F444072820ACFCA2B0B4EA28A481BB29DFA3EC1`.

Android original native log: `Saved/Validation/014/completion/final-matrix-a1/cells/Android-LevelStreaming-Debug-Sandbox/a8df73c0/Android-Debug/GameFrameworkTests.log`; SHA-256 `92A6D46AE2DF225B74E03DC3AC923BCFAB46F8FDE44AB9D2505CB98D7FD0FFB1`.

The counted allocation includes keys, owner/component order/indices/links,
scene operations, tagged commands and shared type/diagnostic bookkeeping. The
application admission additionally charges source/provider/lease metadata before
factory invocation. Native owner/root/component payloads share 8 MiB requested
bytes and 64 KiB per native object; nested user allocations and allocator
overhead are not claimed as part of that requested-size counter.

## Observed final production census

Values below come from the actual store/resource observations in the original
[production reports](production.md), not counters inferred from the probe loop.
The authored main remains alive with four components including its root.

| Platform / project | Components | Pending / Ending / Retiring / commands | Native requested | Plan current | Framework metadata | Tuples / claims / held / retiring GPU |
| --- | ---: | --- | ---: | ---: | ---: | --- |
| Windows / Sandbox | 4 | 0 / 0 / 0 / 0 | 1216 | 0 | 2940280 | 0 / 0 / 0 / 0 |
| Windows / ContentValidation | 4 | 0 / 0 / 0 / 0 | 1216 | 0 | 2940280 | 0 / 0 / 0 / 0 |
| Android / Sandbox | 4 | 0 / 0 / 0 / 0 | 1200 | 0 | 2940272 | 0 / 0 / 0 / 0 |
| Android / ContentValidation | 4 | 0 / 0 / 0 / 0 | 1200 | 0 | 2940272 | 0 / 0 / 0 / 0 |

Final GPU allocated/resident and surviving main demands are not required to be
zero while that main remains open. Each report separately records them and actual
fence completion; subsequent certified shutdown drains the session. Sampled
resource values and named high-water counters are not total-process heap peaks.

## Configuration, capture and independent limits

- Native admission includes roots in 8192/World and 64/owner; default ceilings
  and aligned aggregate fit are checked, and independently lowered count,
  shared-command, byte/type and counter limits reject before construction or
  partial publication. No simultaneous arbitrary 64-KiB payload guarantee.
- The unique 4-MiB plan pool charges immutable configs, graph/descriptors,
  destructor/alignment overhead and created-ref maps. ComponentCompositionTests
  observes retained multi-megabyte plan use, independent expansion rejection,
  zero-constructor Loaded preload/cancellation and complete release. Blocks stay
  within 16 KiB/depth 8 and owner+component data shares 512 KiB/Level; document
  bounds remain 1 MiB/depth 16/131072 nodes.
- Scene entities share the existing 4-MiB capture/settlement bound. Native
  checked-reparent capture-budget exhaustion preserves logical placement;
  sparse-capture integration verifies captured bytes below 4096 for its named
  workload. No new per-component capture pool or unmeasured peak is inferred.
- The arena remains fixed and shared, with checked terminal reserve
  R=2*(maxObjects+maxComponents)+8+3*maxLevels; all normal/terminal counter
  exhaustion controls execute. Level groups/history and L3 scopes/demands,
  tuple/file and recipe limits retain their prior meanings.

Named exact controls and native execution are linked in
[traceability](traceability.md) and [case inventory](native-cases.md). The profile
description was synchronized with implemented admission, while both normative
table hashes and all limit values remain unchanged. The profile checker retains
the original L3 baseline and separately verifies the accepted component table.
