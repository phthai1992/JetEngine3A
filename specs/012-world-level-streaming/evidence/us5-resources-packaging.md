# US5 — shared resources and reproducible shipping

Execution date: **2026-11-05 (Asia/Bangkok)**. Scope: Phase 6, **T079–T095 complete**.
This closes the selected Windows/MuMu implementation and production execution.
Unobserved physical-device/OS-window-loss observations remain **Open**, not Passed;
P2 preload/visibility and final contribution acceptance remain T096 onward.

## Task and behavior evidence

| Tasks | Implemented behavior and verification |
|---|---|
| T079 / T084 | LevelAssetScopeTests proves cross-scope IO/capture coalescing, closed-demand suppression and cancellation charge through acknowledgement. SceneFramework reserves Level definition/config dependency demands before constructors. Releasing plans leaves resident demands; releasing A cannot drop B. The resident-demand test expects the actual direct visual dependencies, not only two definition records. |
| T080 / T085 | LevelResidencyTests separates mesh/material/texture resources from draw tuples, shares a textured material across meshes and a mesh across materials, preserves held pins/serials, reconciles absent claims, rejects stale scope observations and exercises 120 visits covering 81 combinations with <=64 tuple slots. Explicit trim leaves exactly one fixture Common tuple/mesh/material. |
| T081 / T086 | A multi-scope packet pins exact lower entries/generations through discard, lease return and submission fences, without native Level handles. L4 configures the builder's lower-scope table; World only emits technical ordinals and keeps its existing dependency direction. Renderer/query/Framework validate live Level claim, content generation, device and surface. Feedback stays within 64 records plus one rejection witness/32 KiB. Unused binding/pipeline groups retire. |
| T082 / T088 / T089 | Both projects have nine explicit technical input sets and an included Resources World declaring the full bounded resource closure. Each selected catalog has 34 assets, three packaged Worlds and two deduplicated shader recipes, including initially unloaded RoomB. Cook stages validated output and atomically publishes complete packages; unchanged bytes preserve timestamps. Duplicate set keys/AssetIds, invalid data, stale hashes, missing closure and case-colliding paths reject. Runtime staging replaces only a checked generated Cooked directory; each project has its own staged Catalogs manifest. Android retains isolated IDs/roots and compiles/stages both recipes. |
| T083 / T087 | LevelBudgetTests covers exact/over aggregate memory values, 16/17 declarations, four/five required initial plans, four retained preparation owners including cancellation and 120 scope/generation cycles. Shared 64-operation/three-packet bounds remain tested. Pool allocations/scratch/alignment/destruction use the existing 4 MiB reservation. Native class storage, Framework metadata and source reservations reject over-cap values before construction; RHI/Asset/host caps remain unchanged. |
| T090 / T091 | SandboxLevelStreamingContentCheck and ContentValidationLevelStreamingContentCheck register the exact production codecs. They inspect all cooked World/Level/technical bytes, identity/digest/closure, schema/data/viewpoint and aggregate initial admission, destroy configuration and invoke zero gameplay construction functions. Each checker passes three Worlds/four Levels/34 assets. Filesystem implementation is available only to explicit host targets. |
| T092 | Bounded production evidence assessment correlates source/profile, cycles, distinct combinations, stable Common identity, held packets, actual submission/fence/upload records, final trim and resource caps. Self-tests reject missing/invalid evidence. Live stdout is read only as complete events, including Android's duplicate text/JSON diagnostic framing. |
| T093 / T094 | Real project games opt into the diagnostic-only resource probe. Both Windows applications and both Android/MuMu APKs execute 120 cycles/81 combinations with two real CPU frame leases, scoped shared resources and real backend fence/upload probes. Android triggers actual Foundation render-target unload/load during preparation/play and observes requalified display generations without replacing Common. Exact mechanism and Open legs are recorded below. |
| T095 | Native/compiler/header/cooker/content-check/APK/profile/fixture and real production observations below pass on the fixed final snapshot. No resource cap was increased. |

A single uniquely owned residency service now supports live scopes and held packets.
Ensure validates the caller's live scope and records its claim; an explicit technical
upload scope owns copied CPU/upload work until release/cancellation acknowledgement.
It does not silently substitute a World-lifetime claim. Mesh/material/texture keys
include AssetId/ContentKey/kind/device epoch. Tuple generations and actual submitted
serials prevent premature slot reuse; old packet pins remain valid after gameplay
scope closure. Native backend tracking still controls physical free.

Current/retiring logical tuples are bounded; historical visits are not a lifetime
quota. Prepared/activation-held/cancelling owners share four seats. Source plan
current/peak/reserved values fit the same 4 MiB pool carved from the existing Asset
allowance. Native object counters describe admitted C++ class storage, including
type padding; game-owned nested allocations and platform allocator/process overhead
are separate categories, not certified total process heap measurements.

## Same-source native/compiler/package matrix

**11 native selections pass: 6,976/6,976 case executions.** Every row passes public
compile contracts and actual compiler include extraction. Android rows additionally
pass APK inspection and compiled arm64 execution on the explicitly selected MuMu.

| Platform | Project | Profile | Configuration | Cases | Receipt |
|---|---|---|---|---:|---|
| Windows | Sandbox | LevelStreaming | Debug | 664/664 | [Passed](../../../Saved/Validation/012p6-final4/WSL/Windows-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Release | 642/642 | [Passed](../../../Saved/Validation/012p6-final4/WSL/Windows-Release/report.json) |
| Windows | Sandbox | LevelStreaming | Automation | 664/664 | [Passed](../../../Saved/Validation/012p6-final4/WSL/Windows-Automation/report.json) |
| Android | Sandbox | LevelStreaming | Debug | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ASL/Android-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Release | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ASL/Android-Release/report.json) |
| Android | ContentValidation | LevelStreaming | Debug | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ACL/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Release | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ACL/Android-Release/report.json) |
| Windows | Sandbox | Legacy | Debug | 664/664 | [Passed](../../../Saved/Validation/012p6-final4/WSN/Windows-Debug/report.json) |
| Windows | Sandbox | PlayObjects | Debug | 664/664 | [Passed](../../../Saved/Validation/012p6-final4/WSP/Windows-Debug/report.json) |
| Android | Sandbox | Legacy | Debug | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ASN/Android-Debug/report.json) |
| Android | Sandbox | PlayObjects | Debug | 613/613 | [Passed](../../../Saved/Validation/012p6-final4/ASP/Android-Debug/report.json) |

Windows builds both shipping applications and CombinedTests invokes both actual
project factories/codecs. The two host content checkers execute separately. Release
and Android have fewer enabled thread-validation cases than Windows Debug/Automation;
the reports record the actual inventories. Selected eager regressions certify
Legacy/PlayObjects Debug on Windows and Android Sandbox; the final complete
contribution/profile matrix remains later work.

[Windows fixtures](../../../Saved/Validation/012p6-final4/fixtures/Windows-Debug/report.json)
pass **15/15** and [Android fixtures](../../../Saved/Validation/012p6-final4/fixtures/Android-Debug/report.json)
pass **16/16**: ownership/containment, generated outputs, source/wire/namespace,
deterministic/atomic cook, package contracts and evidence assessment. Independent
wire oracles cover seven definition documents and the 34-entry catalog, plus the
37-entry extra-input fixture. Host recipe checks and native shader compilation
remain distinct observations.

## Actual production GPU and reclamation observations

Final GPU columns are tuple/mesh/material/texture counts. Final CPU columns are
scope/demand/request counts. Zero plan bytes and zero retiring GPU bytes are
required at the explicit final trim barrier. Counts include persistent Common;
they are not inferred from a mock fence or successful installation.

| Platform | Project | Cycles / combinations | Final GPU | Final CPU | Native fence | Receipt |
|---|---|---:|---|---|---|---|
| Windows | Sandbox | 120 / 81 | 1/1/1/0 | 3/1/1 | Passed | [Passed](../../../Saved/Validation/012p6-final4/production/windows/report.json) |
| Windows | ContentValidation | 120 / 81 | 1/1/1/1 | 3/1/1 | Passed | [Passed](../../../Saved/Validation/012p6-final4/production/windows/report.json) |
| Android / MuMu | Sandbox | 120 / 81 | 1/1/1/0 | 3/1/1 | Passed | [Passed](../../../Saved/Validation/012p6-final4/production/android-sandbox/report.json) |
| Android / MuMu | ContentValidation | 120 / 81 | 1/1/1/1 | 3/1/1 | Passed | [Passed](../../../Saved/Validation/012p6-final4/production/android-contentvalidation/report.json) |

All four actual cases preserve one Common ObjectId/domain/generation across the
cycles. The diagnostic boot mode retains two real frame leases inside the existing
three packet slots. Operation/retirement logs expose held unclaimed entries and
observed serial obligations. The backend's native lifetime probe observes an actual
pending fence, retained allocation through completion and resolved discard. Its
upload probe observes partial progress under the unchanged per-frame allowance and
final residency. These hardware probes are distinguished from deterministic fake
fence ordering tests; no CPU lease return is used as physical completion proof.

Android is **MuMu instance 12**, Android 15/API35, serial `127.0.0.1:16768`,
ADB5061, model ASUS_AI2201_A, kernel aarch64, reported ABIs x86_64/arm64-v8a/x86
and native bridge libnb.so. Both APKs execute compiled arm64 code through that
bridge and use the actual graphics backend for production observations. Native
headless suites use stand-ins separately.

Each Android report records **two Foundation RenderTargetChange commands**, one
with Preparing/pending work observed. This is actual render-target/swapchain
unload/load and display requalification from surface **2 to 3**, with the same
Common identity and one persistent startup-ready callback. It does **not** certify
OS ANativeWindow TERM/INIT events or physical hardware: those legs are explicitly
**Open**. Windows resize was requested, but its recorded cycle surface set is only
1; no unobserved Windows surface event is marked Passed. No FPS/thermal guarantee
or total-process-memory measurement is inferred.

## Identity, audit, reproduction and limits

[Final audit](../../../Saved/Validation/012p6-final4/phase6-audit.json) verifies
**13 native/fixture report rows, three production reports (four project/platform
cases) and 5,574 artifact hash bindings**, with no mismatches. Bindings may repeat
across receipts; this is not a unique-file count. [Before](../../../Saved/Validation/012p6-final4/source-before.json)
and [after](../../../Saved/Validation/012p6-final4/source-after.json) snapshots
separate fixed native inputs from later documentation/status reconciliation.

Source revision: `f8e196323703ada371b473534283df88d1199c0b`, with the recorded dirty tree.
Native build fingerprint: `2D5287D5F97CC891C4211420B1094ED31C2058069F0573628CDD2930E4D4D935`.
Unchanged profile: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

Reproduce with Tests/Validation/run-validation.ps1, Scope=Native,
CompositionProfile=LevelStreaming: Windows All, then Android All for Sandbox and
ContentValidation with DeviceKind=MuMu, DeviceSerial=127.0.0.1:16768 and
AdbServerPort=5061. Run selected Legacy/PlayObjects Debug regressions and
Platform=All Scope=Fixtures serially. The two level-streaming-production scripts
consume the matching build receipts; Windows handles both projects, Android takes
Project/DeviceSerial/DeviceKind/AdbServerPort. Production probes set and restore
only their listed debug/environment properties. Their reports retain the exact
source/profile/artifact/device bindings and raw logs.

Exploratory 012p6-work/first-final/final2/final3 receipts are not final acceptance.
A RenderCore fixture initially imported a higher-layer boot helper; its catalog
reader is now Asset-only. An empty compatibility pin originally retained its
technical scope; last-pin return now closes it. The dependency-edit fixture was
corrected to mutate both projects' vertex counts, and old startup fixtures now
own technical input catalogs instead of reading deleted cook scratch. Header
compilation caught the host-only filesystem guard; ordinary headers now compile
without exposing that implementation. A resident-demand assertion was corrected
to include RoomA's two direct visual dependencies. Live/Android text/JSON log
boundaries were fixed without treating truncated events as measurements. Stale
fingerprints were rejected and the final same-source matrix was rerun.

T096 onward (data-only preload/visibility and final acceptance) remains unchecked.
Physical-device, OS-window-loss, complete contribution timings/heap/race and final
traceability gates remain outside this selected Phase 6 completion. The requirements
checklist stays read-only at 16/16; pre/post implementation hooks are absent.
