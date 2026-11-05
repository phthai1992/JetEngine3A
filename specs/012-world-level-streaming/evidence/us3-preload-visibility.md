# US3: Data-only preload and Level presentation

- Date: 2026-11-05 (Asia/Bangkok).
- Scope: Phase 7, T096-T105; full feature closure remains Phase 8.
- Status: Phase 7 complete: T096-T105 verified on the final same-source matrix.
- Authority: accepted ADR-0025 and Constitution 4.0.0; no budget/profile revision.

## Delivered behavior

PreloadLevel requests the minimum Loaded state. Active returns AlreadyAtTarget;
pending Active coalesces without lowering intent. Pending/committed unload
rejects InvalidTransition. Failure latches until an explicit fresh request.

Loaded owns a validated immutable plan, configuration and CPU demands without
native groups, constructors, lifecycle hooks or draws. Its preparation token
survives eviction of terminal request history. Activation borrows the retained
configuration without another preparation/decode. Loading, Loaded, activation
and unacknowledged cancellation share four owners and the same 4 MiB source pool.
Unload discards preparation; World travel/shutdown also drain retained plans. A
cancellation latch survives later Active intent until release acknowledges; the
new target then receives fresh prepared data.

PlayLevel.SetVisible uses the existing checked mutation resolver and queues a
native World gate for the next WorldTransition. Publication, Level visibility
and each member's drawable flag combine at extraction. Member flags, update
permission, transforms, selected viewpoint and lifecycle remain independent.
Wrong thread, idle/cleanup phase and expired views reject through existing
permissions. No hidden-content visible-capture promise is introduced.

Both actual project managers expose W/S for preload/discard and A/D for
hide/show; Space activates. Sandbox uses sandbox.saved_mover with decoded speed;
ContentValidation uses validation.saved_marker with decoded code. Their tests
run actual application factories, production registries and cooked content.

## Task verification

| Task | Evidence |
|---|---|
| T096 | LevelPreloadTests: minimum receipts/staged intent; zero population; retained history eviction; four-owner admission through acknowledgement; failed retry; Loading cancel, pending Active coalescence and Loaded cancellation superseded by Active before acknowledgement. |
| T097 | PlayLevelVisibilityTests: deferred extraction, original hidden member remains hidden after show, exact updates/no extra hooks, retained viewpoint, idle/thread/cleanup/expired rejection. |
| T098 | Queue arbitration and native WorldContext retain a preparation token independent of terminal operation records. |
| T099 | LevelContentSessionTests: immutable repeated polls, no reconstruction, stable charged storage/demands, stale release isolation and exact release. Existing PreparedLevel/PlanDecodeContext already own copied configs/destructors. |
| T100 | Checked PlayWorldState routes public PreloadLevel/status to the existing adapter/runtime; Loaded has no instance to issue. |
| T101 | World queues a generation-bound presentation gate; WorldTransition commits it before simulation/extraction. |
| T102 | PlayLevel setter uses the existing checked resolver; PlayVisuals continues qualifying exact live Level resource scopes. |
| T103 / T104 | Separate real project suites cover Loading cancel, Loaded discard, activation, preload at Active, hide/show, exact population/hook/update census. |
| T105 | Final native/header/compiler/APK/profile/fixture matrix and source/artifact audit below. |

## Incremental observations and limits

[Android Debug increment](../../../Saved/Validation/012p7-increment/ASL/Android-Debug/report.json)
passes 624/624 cases, public-header/compiler include checks and APK inspection.
Execution is on MuMu instance 12, serial 127.0.0.1:16768 through ADB5061.
This predates the final cancellation-latch correction and is retained only as
incremental history. It is excluded from final same-source acceptance counts.

The request-arbitration test first failed on Loaded rejection in the prior
implementation. The first native test harness also needed corrections to its
World descriptor and success-result/namespace spelling; those setup failures
are not counted as behavior failures. The direct Windows incremental suites
then passed; final registered runner receipts supersede those ad-hoc runs.

Native headless suites use NullGraphicsDevice and prove lifecycle, accounting
and extraction, not physical GPU output. Prior US5 real GPU/fence/surface
receipts belong to their earlier source snapshot. This phase does not turn
physical-device or OS native-window-loss acceptance into Passed.

The additional Loaded-cancel-then-Active test reproduced the review finding at
117/118, then passed at 118/118 after the cancellation latch. Its first probe
version asserted while intentionally retaining cleanup, reaching the runtime's
fail-closed destructor path; the process was stopped and the probe changed to
release its injected hold before asserting. That aborted probe is not a pass.
The initial matrix was interrupted before native completion and is excluded.
All final rows below must bind the corrected source snapshot.

## Final same-source matrix

**16 native selections pass 10,402/10,402 case executions.** All native rows pass public compile contracts and actual compiler include verification. Android rows execute compiled arm64 suites on the selected MuMu and pass APK inspection.

| Platform | Project | Profile | Configuration | Cases | Receipt |
|---|---|---|---|---:|---|
| Windows | Sandbox | LevelStreaming | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WSL/Windows-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Release | 655/655 | [Passed](../../../Saved/Validation/012p7-final2/WSL/Windows-Release/report.json) |
| Windows | Sandbox | LevelStreaming | Automation | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WSL/Windows-Automation/report.json) |
| Windows | Sandbox | Legacy | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WSN/Windows-Debug/report.json) |
| Windows | Sandbox | PlayObjects | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WSP/Windows-Debug/report.json) |
| Windows | ContentValidation | LevelStreaming | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WCL/Windows-Debug/report.json) |
| Windows | ContentValidation | Legacy | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WCN/Windows-Debug/report.json) |
| Windows | ContentValidation | PlayObjects | Debug | 677/677 | [Passed](../../../Saved/Validation/012p7-final2/WCP/Windows-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ASL/Android-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Release | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ASL/Android-Release/report.json) |
| Android | Sandbox | Legacy | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ASN/Android-Debug/report.json) |
| Android | Sandbox | PlayObjects | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ASP/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ACL/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Release | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ACL/Android-Release/report.json) |
| Android | ContentValidation | Legacy | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ACN/Android-Debug/report.json) |
| Android | ContentValidation | PlayObjects | Debug | 626/626 | [Passed](../../../Saved/Validation/012p7-final2/ACP/Android-Debug/report.json) |

Windows builds both production projects; the CombinedTests suite uses both actual project application factories and codecs. Android rows retain separate project/profile/configuration native binaries and APKs. Release and Android inventories differ from Windows Debug/Automation as recorded in each receipt.

## Source, profile and artifact binding

- Revision: `f8e196323703ada371b473534283df88d1199c0b` with the existing dirty checkout preserved.
- Native BuildFingerprint: `8D3C419CED66719974F239CFA94A17D3EDA2AB5F4A38BDEBEF601A19381BCC9B`.
- Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Audit](../../../Saved/Validation/012p7-final2/audit.json) verifies 3,139 current artifact/input/profile hash bindings. Two historical build-only Windows application hashes were superseded by later same-source builds; [explicit final target-build receipts](../../../Saved/Validation/012p7-final2/application-rebindings.json) bind their current bytes. Original matrix reports and their historical hashes are preserved; every executed native test binary still matches its original receipt. [Source inputs](../../../Saved/Validation/012p7-final2/source-inputs.json) record the dirty native inputs. Authored prose is reconciled after execution; native build identity remains fixed.

- [Android fixtures](../../../Saved/Validation/012p7-final2/fixtures/Android-Debug/report.json): 16/16 checks pass.
- [Windows fixtures](../../../Saved/Validation/012p7-final2/fixtures/Windows-Debug/report.json): 15/15 checks pass.

Android provenance is MuMu instance 12, Android 15/API35, serial `127.0.0.1:16768`, ADB5061, model ASUS_AI2201_A, reported ABIs x86_64/arm64-v8a/x86 and native bridge libnb.so. This is emulator execution of compiled arm64 code, not physical-device acceptance.

## Reproduction

Run the registered runner with isolated output directories; no custom suite bypass is needed:

```powershell
& ./Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -OutputDirectory Saved/Validation/repeat-us3/WSL

& ./Tests/Validation/run-validation.ps1 -Platform Android -Configuration All -Scope Native -Project ContentValidation -CompositionProfile LevelStreaming -DeviceSerial '127.0.0.1:16768' -AdbServerPort 5061 -DeviceKind MuMu -OutputDirectory Saved/Validation/repeat-us3/ACL
```

Repeat Android for Sandbox, Windows Debug for ContentValidation, and Debug Legacy/PlayObjects for each platform/project. Run `-Platform All -Configuration Debug -Scope Fixtures` separately after native matrices. The [executed driver](../../../Saved/Validation/012p7-run-matrix2.ps1) records the exact serialized selections.

Phase 8 T106-T113 remains unchecked. The read-only requirements checklist remains 16/16. Pre/post implement hooks are absent. No source-generated content, new budget, physical GPU/surface acceptance or full feature closure is inferred from this Phase 7 matrix.
