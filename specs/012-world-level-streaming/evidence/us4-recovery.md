# US4 — failures, requests and stale references

Execution date: **2026-11-05 (Asia/Bangkok)**. Scope: Phase 5, **T065–T078 complete**.
Resource/preload stories and final physical/GPU/fence/surface acceptance remain separate work.

## Delivered behavior and task evidence

| Tasks | Evidence |
|---|---|
| T065 | LevelFailureTests executes 102 deterministic fault trials: seven additive stages × three cohort positions × return/throw; five initial stages × two required Levels × three positions × return/throw. Constructor/setup/Prepare/Start/Ready failures roll back, Stop/Release errors remain safe and local. Exact entered/started pairing, first reasons, Stop-before-Release and failed-revision latching are asserted. |
| T066 | PlayLevelAccessTests covers unissued, wrong-thread/phase, parent and Level generation, candidate ceilings, cleanup epoch, nested visitor and deterministic terminal-reserve/retirement cases. Existing lifecycle/lookup/close suites cover expired object borrows, Pending/Ending/Expired and survivor views. |
| T067 | LevelRequestTests and native recovery probes cover independent slots, coalescing, supersession, cancellation acknowledgement, shared 64-record World/Level exhaustion, terminal eviction, fresh generations and rotation past blocked earlier slots. |
| T068 | LevelSourceRecoveryTests adds deferred null/failed/throwing provisional-source unwind, thrown preflight, safe worldless frames/status, explicit recovery and retained preparation drain. Existing provider/factory and metadata/admission suites retain null/throw/provisional-output/resource-failure coverage. |
| T069–T070 | Additive and certified cleanup errors are reported locally with Recoverable results; first specific ending reasons survive. Whole-population first manager failure is preserved. Parent close now invalidates normal child views; owner-thread validation precedes provider reads and terminal epochs remain reserved. |
| T071–T072 | Candidate intents reserve bounded tokens, wait for commit and run at a later transition; rollback cancels them. Latest desired revisions wait for cancellation acknowledgement, never publish cancelled work and never retry terminal failures automatically. History evicts only terminal records; World and Level operations share 64 records. |
| T073–T074 | PlayGame.OpenWorld(AssetId), StartupStatus and RequestStatus work in safe session-only frames. Destination preflight preserves old publication and blocks old-World Level work. Failure restores committed declarations; success irreversibly closes the old population with all Stop before Release and persistent last. Both real project factories travel to Alternate and perform subsequent additive work using the new World asset. |
| T075–T076 | Uncertified cleanup blocks ordinary frames, traversal, publication, native apply and replacement. Explicit owner RetryContentCleanup drains retained ownership without replaying attempted author hooks. Preparation scopes/providers drain, native pointers clear before reuse and source destruction rejects live sessions/leases. Existing delayed-IO/reset tests preserve generation-qualified cancellation and service drain. |
| T077 | Content.Operation emits bounded domain/World/slot/generation/attempt, target/actual/state/code, stage and elapsed-microsecond records through existing diagnostic retention. Hook failures include native Level membership and retain first error plus bounded secondary counts. No property dumps or new retention service. |
| T078 | Same-source native/compiler/header/APK/profile/fixture results and hash audit below. |

LevelFailureTests also checks that candidate-origin unload remains queued through
its publication frame and is cancelled on rollback. A PlayGame probe observes
worldless failure, rejects World access and recovers through an explicit AssetId.
SceneFramework independently tests declaration restoration and fresh-attempt plan
configuration. Native unsafe-close probes suppress frames until explicit drain.

## Same-source validation

**11 native selections passed: 6,801/6,801 case executions.** Every native row
passed public compile contracts and actual compiler include extraction. Every
Android row passed APK inspection and compiled arm64 execution on MuMu.

| Platform | Project | Profile | Configuration | Cases | Receipt |
|---|---|---|---|---:|---|
| Windows | Sandbox | LevelStreaming | Debug | 647/647 | [Passed](../../../Saved/Validation/012p5-final2/WSL/Windows-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Release | 625/625 | [Passed](../../../Saved/Validation/012p5-final2/WSL/Windows-Release/report.json) |
| Windows | Sandbox | LevelStreaming | Automation | 647/647 | [Passed](../../../Saved/Validation/012p5-final2/WSL/Windows-Automation/report.json) |
| Android | Sandbox | LevelStreaming | Debug | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ASL/Android-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Release | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ASL/Android-Release/report.json) |
| Android | ContentValidation | LevelStreaming | Debug | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ACL/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Release | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ACL/Android-Release/report.json) |
| Windows | Sandbox | Legacy | Debug | 647/647 | [Passed](../../../Saved/Validation/012p5-final2/WSN/Windows-Debug/report.json) |
| Windows | Sandbox | PlayObjects | Debug | 647/647 | [Passed](../../../Saved/Validation/012p5-final2/WSP/Windows-Debug/report.json) |
| Android | Sandbox | Legacy | Debug | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ASN/Android-Debug/report.json) |
| Android | Sandbox | PlayObjects | Debug | 598/598 | [Passed](../../../Saved/Validation/012p5-final2/ASP/Android-Debug/report.json) |

The Windows solution builds both shipping applications; CombinedTests invokes
both independent real saved-startup/additive/travel factories. Windows Release
and Android intentionally have fewer enabled native thread-validation cases than
Windows Debug/Automation; the reports record the actual selected inventories.

[Windows fixtures](../../../Saved/Validation/012p5-final2/fixtures/Windows-Debug/report.json)
pass **12/12**; [Android fixtures](../../../Saved/Validation/012p5-final2/fixtures/Android-Debug/report.json)
pass **14/14**, covering module ownership, Foundation containment, generated output,
source/cook contracts and packaging checks. These are separate from native device execution.

The [final audit](../../../Saved/Validation/012p5-final2/phase5-audit.json) verifies
**13 passing report rows and 3,069 artifact hash bindings**, with no mismatches.
Repeated bindings across build receipts are counted as bindings, not unique files.
[Before](../../../Saved/Validation/012p5-final2/source-before.json) and
[after](../../../Saved/Validation/012p5-final2/source-after.json) snapshots separate
native inputs from later documentation/status reconciliation.

Source revision: `f8e196323703ada371b473534283df88d1199c0b`, with the recorded dirty tree.
Native build fingerprint: `9187FA80820349A408E4AAC307692B109E242488E50034750E4348656E60AE5B`.
Unchanged resource profile: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
No shipping budget was increased.

## MuMu provenance, reproduction and limits

Selected MuMu instance 12, Android 15/API35, serial `127.0.0.1:16768`, local
ADB5061; model ASUS_AI2201_A, kernel aarch64, reported ABIs
x86_64/arm64-v8a/x86 and native bridge libnb.so. These are actual compiled arm64
native executions through MuMu. Lifecycle/render-value probes use NullGraphicsDevice;
APK inspection and native execution do not certify graphical application/GPU behavior.

Use Tests/Validation/run-validation.ps1 with Scope=Native,
CompositionProfile=LevelStreaming, Windows Configuration=All; then Android
Configuration=All for Sandbox and ContentValidation, DeviceKind=MuMu,
DeviceSerial=127.0.0.1:16768, AdbServerPort=5061. Selected eager regressions use
Legacy/PlayObjects Debug on Windows and Android Sandbox. Run selections serially,
then Scope=Fixtures with Platform=All. All final receipts are under the isolated
012p5-final2 root. The Android ContentValidation eager-profile packaging matrix
and final full contribution acceptance remain later phase work.

Exploratory 012p5-red/red2/work/checkpoint/first-final outputs are not final acceptance.
The red source-recovery probe demonstrated missing preparation cancellation after
safe failed startup. An initial test fixture omitted its required native opening
seat; direct runs without the cooked-fixture environment failed unrelated content
cases. Intermediate source changes invalidated a work receipt, and added operation
diagnostics required project witnesses to count their own request events. Those
issues were corrected; only the final same-source rows above count as acceptance.

Per-Level resource reclamation, aggregate budget stress, preload/visibility,
real GPU fences, graphical surface events and physical-device/performance acceptance
remain T079 onward. No such result is inferred from these headless/native receipts.
The requirements checklist remains read-only at 16/16. Pre/post implementation
hooks are absent. Generated outputs remain ignored.
