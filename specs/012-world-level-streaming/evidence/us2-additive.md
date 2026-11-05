# US2 — additive Level lifecycle

Execution date: **2026-11-05 (Asia/Bangkok)**. Scope: Phase 4, T051–T064.
**T051–T064 complete.** The native/header/compiler-include/APK matrix and
generated-output fixtures below passed. Later phases remain separate work.

## Behavior and task evidence

| Tasks | Result |
|---|---|
| T051–T053 | Native no-restart/no-partial-extraction probe; managed selective lifecycle, pending child, survivor view and Ready rollback probes; real cooked declared-slot provider probe. |
| T054 | Fixed 16-slot intent queue, four retained preparation owners and 64 operation records; coalescing/AlreadyAtTarget, independent revisions, fresh attempt generations, rotating advancement and one activation per transition. |
| T055–T056 | Later slot/asset-qualified scoped reads and independent plans; public LoadLevel/UnloadLevel/GetLevel/LevelStatus/RequestStatus translate values to the native owner. Rejected outputs remain unusable. |
| T057 | Candidate-only setup/Prepare/Start/Ready and placement settlement while the same native World remains Playing; one whole-Level publication gate. Candidate failure rolls back only its members. |
| T058–T059 | Logical close at WorldTransition; affected views expire, same-Level reverse Stop completes before Release, first ending causes survive. DeferredRelease flushes native objects/entities/transforms and the CPU scope before group/arena reuse. Uncertified safety blocks traversal/publication/replacement. |
| T060–T061 | Explicit Level-targeted creation, GetLevel child ownership, existing native cross-Level attachment rejection, expired generations and fresh plan bindings on reload. Additive loading changes no global viewpoint; closing the selected owner's Level clears it before extraction. |
| T062–T063 | Separate Sandbox/ContentValidation games and Player state; different authored RoomB object UUIDs/codecs/configuration. Real factories exercise RoomB load, RoomA pending dynamic child/unload/reload, state continuity and explicit RoomB viewpoint removal. |
| T064 | Final native/header/compiler-include/APK and eager-profile matrix below. |

Existing native World group close/release and extraction gates are reused; no
additional World, ObjectId/EntityId/ClassInfo layout, Core service, GC/RC,
reflection or Forge boundary is introduced. Scene plans/configs remain borrowed
only during construction and use the unchanged source-owned 4 MiB reservation.

## Same-source validation

All **13 selections passed: 7,620/7,620 case executions**. Every row passed
public compile contracts and actual compiler include extraction. Every Android
row passed APK inspection and actual arm64 execution on the selected MuMu.

| Platform | Project | Profile | Configuration | Cases | Receipt |
|---|---|---|---|---:|---|
| Windows | Sandbox | LevelStreaming | Debug | 618/618 | [Passed](../../../Saved/Validation/012p4-final/WSL/Windows-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Release | 596/596 | [Passed](../../../Saved/Validation/012p4-final/WSL/Windows-Release/report.json) |
| Windows | Sandbox | LevelStreaming | Automation | 618/618 | [Passed](../../../Saved/Validation/012p4-final/WSL/Windows-Automation/report.json) |
| Android | Sandbox | LevelStreaming | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ASL/Android-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Release | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ASL/Android-Release/report.json) |
| Android | ContentValidation | LevelStreaming | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ACL/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Release | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ACL/Android-Release/report.json) |
| Windows | Sandbox | Legacy | Debug | 618/618 | [Passed](../../../Saved/Validation/012p4-final/WSN/Windows-Debug/report.json) |
| Windows | Sandbox | PlayObjects | Debug | 618/618 | [Passed](../../../Saved/Validation/012p4-final/WSP/Windows-Debug/report.json) |
| Android | Sandbox | Legacy | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ASN/Android-Debug/report.json) |
| Android | Sandbox | PlayObjects | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ASP/Android-Debug/report.json) |
| Android | ContentValidation | Legacy | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ACN/Android-Debug/report.json) |
| Android | ContentValidation | PlayObjects | Debug | 569/569 | [Passed](../../../Saved/Validation/012p4-final/ACP/Android-Debug/report.json) |

The Windows solution builds both shipping applications. CombinedTests invokes
both actual saved-startup/additive factories, with separate configuration,
authored content and Player state. Each Windows build receipt records both
projects and includes a separate ContentValidation production artifact receipt.

[Final audit](../../../Saved/Validation/012p4-final/phase4-audit.json) binds the
same native build identity and verifies 1,285 native executable, production,
composition, cooked-input and compiler-evidence artifacts, with no mismatches.
The [before](../../../Saved/Validation/012p4-final/source-before.json) and
[after](../../../Saved/Validation/012p4-final/source-after.json) snapshots keep
native build identity separate from later documentation/status reconciliation.

[Generated-output/source/cook fixtures](../../../Saved/Validation/012p4-final/fixtures/summary.json)
passed on Windows and Android. This includes current module ownership, public
boundaries, deterministic profile generation, source/cook/wire checks and package
contracts; it is separate from the actual native device executions above.

Source revision: `f8e196323703ada371b473534283df88d1199c0b`, with the recorded dirty
tree. Native build fingerprint:
`5D3A4B0A509DE991AF41A0ACF8633EF717860F455A9FCB6323AC9AF99883D87B`.
Unchanged resource profile:
`7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
Documentation/status reconciliation does not change that native build identity.

MuMu instance 12, Android 15/API35, serial `127.0.0.1:16768`, local ADB5061;
model ASUS_AI2201_A, kernel aarch64, reported ABIs x86_64/arm64-v8a/x86 and native
bridge libnb.so. These are actual compiled arm64 native test executions through
MuMu, using NullGraphicsDevice for the lifecycle/render-value probes. APK
inspection is recorded separately from graphical application/GPU acceptance.

## Reproduction and limits

Use the existing validation entry point with CompositionProfile=LevelStreaming,
Platform=Windows, Configuration=All, Scope=Native. For Android select Project,
Configuration=All, DeviceKind=MuMu, DeviceSerial=127.0.0.1:16768 and
AdbServerPort=5061. Run platform selections serially, followed by old profiles and
generated-output fixtures. The sample controls are in
[quickstart](../quickstart.md#additive-sample-controls-levelstreaming).

Initial failed/superseded runs remain under Saved/Validation/012p4-*. The first
native probe had an invalid startup descriptor, an early direct run selected the
wrong fixture directory, and MSVC required an explicit RuntimeFailureInjection
constructor argument in both new project tests. These are not acceptance passes.
The existing 1,000-packet concurrent consumer test could exceed its old 15-second
limit when Windows rounds 50-microsecond sleeps to 15.6ms. Its timeout is now 60
seconds; packet count, lease/value/backpressure assertions and production code
are unchanged. Final selected rows alone count as acceptance.

World travel replacement is exercised through the existing native World request
seat; managed whole-population close separately verifies reverse declaration
order, persistent last and every Stop before any Release after reloading A.
Public saved-World recovery/preflight, the exhaustive fault/cancellation/access
matrix, preload/visibility, per-entry resource reuse, real GPU fences, graphical
surface events and physical-device/performance evidence remain later phases.
No such result is inferred from this US2 matrix.

The requirements checklist remains read-only (16/16). No extension hook file or
registered pre/post-implement hook exists. Generated outputs remain ignored.
