# PC and Android acceptance matrix

Status: P1 accepted; T085-T097 implemented. Selected-profile P2/T098 and final T099-T102 closure pass; see the final bundle and exact contribution bindings in closure.md. Current P2 measurements and approved MuMu accommodation are in [p2-acceptance.md](p2-acceptance.md); earlier open/failed rows below are historical.

Implementation checkpoint: US1 tooling and independently testable US2/US3 source
slices now exist. Use closure.md and its exact generated report paths for current
outcomes. Production input/content and full P1 acceptance remain open; the
original initial-state ledger below is historical, not a claim that implemented
source or recorded native results are missing.

## Applicability and provenance

### Requester override for this implementation run (2026-10-31)

The requester instructed: `dung MuMu emulator, không cần máy thật`.
For feature010 P1 acceptance in this run, MuMu replaces the physical-device
requirement. This overrides the earlier physical-only rows below; it does not
turn emulator results into physical native-silicon evidence. Every report must
record `DeviceKind=MuMu`, the serial, actual ABI list, native bridge, API,
artifact/configuration hashes, and graphics/present mode. No physical ARM64 or
thermal/device-tier support claim follows from this exception.

Selected target: MuMu Android 15 instance12 (`Android Device-12`), explicitly
selected serial `127.0.0.1:16768`, API35, ABI list `x86_64,arm64-v8a,x86`.
Core ARM64 ELF convention tests ran successfully. Vulkan feature/version is
not advertised by PackageManager; the actual backend initializes Vulkan.
Debug smoke passes using the existing `debug.jetengine.present_mode=raw`
diagnostic mode; default Swappy present returned `VK_INCOMPLETE` and SIGTRAP.
Release/default-present and actual surface-recreation acceptance remain open.

Selected reference PC: Ryzen9 7950X, Windows11 build26300, RTX5060Ti, driver
32.0.16.2101, 64GiB installed memory (about36GiB available at baseline). The
WMI AdapterRAM field is 32-bit and is **not** accepted as actual VRAM capacity.
MuMu exposes about5.8GiB total/about5GiB available memory at baseline. Apply the
unchanged PC and Android initial limits in `p1-resource-budgets.md`; the profile
identifier is `010-initial-20261031`, and evidence must carry that file's SHA256.
Those asset pools fit observed CPU headroom. The actual Vulkan admission probe
allocated, bound and released128MiB of device-local buffer memory on MuMu,
with zero submissions. Saved/Validation/010-resource-profile/profile.json binds
the selected profile, source and native probe hash to observed PC/MuMu headroom.
T002 selection is satisfied; this is separate from GPU rendering, retirement
stress and surface-recreation acceptance.

Profile SHA256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
`nvidia-smi` additionally reports 16,311MiB total/11,053MiB free host VRAM.
MuMu `cmd gpu vkjson` reports Vulkan1.3 and two 6GiB heaps; heap sizes are not
free-memory budgets. PackageManager's missing Vulkan feature and the advertised
Adreno640 name do not override the explicit emulator classification.

Baseline logs, dirty/source fingerprint, toolchain facts and normalized original
target inventories are retained under ignored `Saved/Validation/010-baseline/`.

| Gate | Windows x64 | Android arm64 | Closure rule |
|---|---|---|---|
| Authored metadata/architecture fixtures | Run on host | Validate Android graph on host too | Negative/positive cases exercise each intended rule; missing metadata fails |
| Native common/public contracts | MSVC Debug/Release/Automation | NDK Debug/Release | Compile/link complete affected graph; public header positive and targeted negative consumers |
| C++ runtime/object/input/render tests | All applicable suites/configurations | Same named common scenarios on native ARM64; add missing harness targets | Match inventory, not a fixed historical test count |
| Shader/content/package | Stage D3D12 variants and source-free runtime content | Inspect both actual APKs, shader/layout/cooked placement/compression | Report exact artifact hashes/configuration; Release exclusions retained |
| GPU lifetime/binding | Real D3D12 workload | Real Vulkan workload | Delayed completion, discard, resize/recreation, unload/reset, no invalid native resource use |
| Input producer | Real keyboard/mouse focus and short transitions | Touch/key/mouse where supported, two contacts, Cancel and resume | Correlate source→translated→committed→consumer; synthetic tests insufficient |
| Lifecycle | Startup/rollback/shutdown, resize/minimize/restore | Install/launch, Home/resume and actual surface recreation | Exact existing lifecycle markers; missing recreation is Inconclusive |
| Content | Sandbox and ContentValidation, real runtime-owned service/World scopes | Both packaged projects on physical native ARM64 | Same logical scene, >128 draws, cancellation/rollback/reset and no late effect |
| P1 admission/memory | T002 profile selected before worker/resource/service code | T002 device profile selected before those same steps | Saturation/cancellation/recovery tests enforce every cap in p1-resource-budgets.md; no steady-state WaitIdle |
| P2 scaling/soak | Approved reference machine/workloads | Approved device tier under sustained thermal load | Record budgets, workload/seed, p95/p99, resident/peak/retiring bytes and allocation counts |

Windows remains independent of Android installation for its own build. Host-only fixture execution can validate Android authored graph without an SDK. This is separate from mandatory native NDK compilation and device execution.

## Baseline inventory to reconcile

Current Windows logical targets include ObjectRuntimeTests, WorldTests, RenderCoreTests, RendererTests, HeadlessHostTests, FoundationHostTests, JetEngineRuntimeTests, JetEngineTests, ForgeBackendTests and SandboxPublicContractCompile. Some output files have the `JetEngineSandbox` prefix; discover actual output paths from generated target metadata instead of guessing them from logical names.

Current Android manifest contains ObjectRuntimeTests, JetEngineCoreMathTests, JetEngineWorldTests, RenderCoreTests and RendererTests; it does not currently declare the three Windows input/runtime test targets. Add the required pure host/commitment/runtime and headless harness targets/runner in US1; native compilation alone does not execute them. Debug/Release applicability accounts for diagnostic-gated cases explicitly.

## Evidence fields

The proposed schema1 record includes run ID, UTC timestamp, revision, dirty-file fingerprint, toolchain/platform/configuration, catalog hash, P1 profile identifier/hash, expected/observed suite IDs, exit/result/reason, test case counts, duration, artifact paths/hashes and optional device facts. Device facts include authorized serial, manufacturer/model, API/OS, runtime ABI and native-silicon evidence, GPU/Vulkan features and validation-layer availability.

Event/content scenarios record the relevant input epoch/sequence, session/world/surface/device generation, AssetId/request/scope, submission serial and terminal effect. Never copy report identifiers from an older run to fill unavailable facts. Validation-layer unavailability is explicit; underlying device scenarios still run and any required unresolved validation coverage remains open.

## P1 ledger

| Finding | Required closure evidence | Initial state |
|---|---|---|
| R01 | Failing-before order test, fixed wait-failure path, PC/Android backlog lifecycle | Pending |
| R02 | Positive/negative API consumers, expiry/foreign/thread misuse and close rollback | Pending |
| R03 | Duplicate/cross-domain/session-reset/reuse/exhaustion tests on both CPUs | Pending |
| R04 | Foundation capability proof plus production input/device scenarios | Pending |
| R05 | Fixture negative controls, complete suite inventory, real Debug/Release APK inspection | Pending |
| R06 | Governance approval recorded; still require deterministic cook, actual session/scope lifecycle, two project/device paths and P1 caps | Pending runtime evidence |
| Prerequisite R07/R08 | Two binding layouts, indexed textured content, safe retirement, >128 batching | Pending |
| Prerequisite R12 | Finite state, checked view failures and unchanged valid conventions on x64/ARM64 | Pending |

The P1 checkpoint fails if any required row is Failed, Deferred, Inconclusive or absent. NotApplicable requires a declared applicability rule, not operator convenience. Broad P2 implementation begins only after this checkpoint; independent P1 work and design research can continue while hardware or proposal acceptance is pending.

## Human and device observations

Use explicit authorized serial selection. Existing visual script arguments represent observer evidence; do not prefill Passed for an unobserved frame. If using screenshots instead, first validate the capture oracle against known positive/negative/mirrored/occluded scenes. Existing Android surface acceptance requires actual term-window evidence and correlated same-process session/world preservation; elapsed Home time alone does not prove recreation.

## Contract oracles and contribution checks

NV1 fixes numerical pass/fail classification and tolerances; EO1 fixes result codes/severity and state-unchanged behavior. The resolver inventory requires every existing manifest consumer and rejects vacuous graphs. P1 caps are established in T002; T085 only adds full performance/thermal targets. Contribution-policy.md binds every source contract to tests and owning docs before merge; late audit tasks cannot waive that gate.

## No-fork input checkpoint

Selected source: unmodified upstream7443530; ADR0019/0020, private native SDK
adapters. Submodule checkout/overlays match upstream, with no bundle restore
lock. Rejected4e36a24 experiment results remain historical only.

- Windows common native inventory passed Debug/Release/Automation:
  Saved/Validation/010-native-adapter-windows. FoundationHostTests60/60.
- Android common native inventory passed Release in
  Saved/Validation/010-native-adapter-android and Debug in
  Saved/Validation/010-native-adapter-android-debug-retry. FoundationHostTests58/58
  executed as arm64-v8a on MuMu (libnb native bridge, not physical ARM64).
  The original Debug attempt failed because a concurrently run fixture deleted
  generated CMake output; preserve that Failed report and use the serial retry.
- Both platform fixture inventories passed in
  Saved/Validation/010-native-adapter-fixtures. These must run sequentially
  with native builds because generator fixtures share disposable output roots.
- Actual new producer/translation/commitment/game effect and dropped-translation
  controls passed in input-production-windows-03ca4ea14cbd4e9b8fbe67c839728982 and
  input-production-android-00588c7360144a67a78926e39cdca1b6 (Saved/Validation).
- Windows20 real reload cycles: 010-native-input-windows-surfaces.log;
  session1, final surface21,709 matching marker/scene samples, at most1 live
  surface. The log includes actual artifact lifecycle output.
- Android Home/native term-window/same-process recreation passed in
  010-native-input-android-surface-capture.log: PID11168, session1, World1,
  surface1->2,213ms, marker1:0:1 unchanged across4 samples. The captured image
  010-native-input-recreated.png was inspected: two correctly overlapping
  gradient triangles on the expected background after recreation. MuMu's old
  virtual display was removed by the emulator; the harness stopped its own test
  app after collecting evidence, allowing normal launch to recreate a display.

Each native report and production report retains its actual source/artifact
hashes. They describe their tested contributions; subsequent P1 changes require
final artifact binding again at T079/T082. The Android surface/input graphics
runs used raw present diagnostic mode. Default-present/Release graphics,
content/residency, backlog and full P1 acceptance remain open. No validation-layer
coverage or physical/native-silicon claim is inferred from these tests.

## Typed content contribution checkpoint (2026-11-01)

Native deterministic cooker and shader dependency/platform controls pass in
asset-cooker-bdbda77b91ad41aa8b6a57fc53fb2b8b. Current native source has19 Asset,
10 Renderer,65 Runtime,88 Combined and24 ForgeRetirement cases on Windows.
Final all-configuration reports supersede these individual contribution logs.
GPU native retained-fence/upload reports remain separate from CPU test proofs.

The inspected Sandbox image in content-production-android-Sandbox-9b764b5eb78845b38b600f2c7dc71697
shows16x12 small triangles plus2 depth witnesses. ContentValidation's inspected
content-production-android-ContentValidation-5f8d38d81ed448e6b6091516bd88c575 image
shows132 square textured quads after replacement/reset. The latter uses current
native window dimensions after host settings lag recreation. Earlier stretched
or empty captures do not qualify as visual acceptance. The harness now requires
multiple native frame-ring records, the replaced World identity, explicit MuMu
display selection and a mapped physical capture. Both use actual default native
presentation, with no raw-present property. Release and final complete source
binding remain open until the corresponding reports pass.

Fixture failures in010-content-closure-fixtures identify legacy Triangle fixture
names and inactive host-tool coverage; these checks were repaired without
relaxing shader allowlists or including a host program in Android runtime.
010-content-closure-fixtures-retry passed Windows; Android's authored-snapshot
check correctly rejected concurrent agent edits. Run the final fixtures with a
stable authored tree. Native generators and fixture generators are sequential.

## Final P1 evaluation (2026-11-01)

This section supersedes initial-state and intermediate open rows above. The
frozen-source signoff reports and reviewed milestone bundle named in closure.md
are authoritative; a missing/failed report keeps the checkpoint open.

| Row | Matching implemented proof | Evaluation |
|---|---|---|
| R01 / US2 | Native retained-fence/discard/upload probes; PC20 cycles; actual Android term-window/recreation with bracketing marker | Passed contribution; final hashes in bundle |
| R02 / US3 | Restricted API compile guards; expiry/foreign/thread/rollback tests; real World replacement and reset | Passed contribution; final hashes in bundle |
| R03 / US3 | Nonreused owner domains/generations; both native inventories; same-process reset | Passed contribution; final hashes in bundle |
| R04 / US4 | Clean upstream pin, accepted NativeInputAdapter, real production source/consumer and drop controls on both OSes | Passed contribution; final hashes in bundle |
| R05 / US1 | Catalog inventory, negative fixtures, MSVC/Clang includes, standalone headers, both project/config APK inspections | Passed contribution; final hashes in bundle |
| R06 / US5 | Native deterministic cook, scoped Runtime CPU service, two real games, lifecycle/cancellation, profile counters | Passed contribution; final hashes in bundle |
| R07/R08 prerequisite | Two declared layouts, actual indexed textured rendering, CPU invalidation/fence retirement, >128 complete batching | Passed contribution; final hashes in bundle |
| R12 prerequisite | NV1/EO1 time/view guards and named scalar convention tests on x64 and ARM64 ELF/MuMu | Passed contribution; final hashes in bundle |

Final native output roots:010-p1-signoff-windows,010-p1-signoff-android,
010-p1-signoff-cv-android. Windows runs379 cases/configuration; Android374.
Final fixture output:010-p1-signoff-fixtures. Source identity uses ordinal path
order consistently across PowerShell runtimes. Final P1 scopes require
010-p1-milestone/bundle.json with every declared milestone leg, current source/
profile and immutable evidence hashes; stale/deferred/uninspected data rejects.
P2 work remains outside this implementation, even after P1 acceptance.

## P2 measurement/admission profile (2026-11-01)

PC: Ryzen9 7950X, RTX5060Ti, Windows x64 Release/MSVC v142. Android: ONLY MuMu
instance12, serial127.0.0.1:16768, API35/Android15, ABI list x86_64/arm64-v8a/x86,
libnb.so bridge. This is not physical ARM64. ADB_SERVER_SOCKET=tcp:localhost:5061.

Keep P1 asset/IO/GPU/retirement/upload caps unchanged. World curves use512/2048/
4096 entities and1000 samples: clean, floor(1%)-dirty, all-dirty, sparse(high-water
count/live1), deep chain and mass-release. Timing excludes population, mutations,
correctness oracle and printing. Heap counters measure requested C++ bytes/calls;
RSS is reported separately and Android includes bridge overhead. No supported
population or FPS promise follows from these measurements.

T085 engineering acceptance budgets for subsequent T098 (not measured achievements or frame-rate guarantees):

| Gate | PC | MuMu Android |
|---|---|---|
| Asset CPU/GPU pool | Existing256/256 MiB | Existing96/128 MiB |
| Whole-process resident ceiling in scene soak |1024 MiB |768 MiB guest process |
| World requested heap at4096 fixture entities |4 MiB |4 MiB |
| Full-frame elapsed p95/p99 budget |<=33.33/50 ms |<=33.33/50 ms |
| CPU frame work p95/p99 budget (exclude presentation pacing) |<=20/30 ms |<=20/30 ms |
| GPU timestamp interval p95/p99 budget |<=25/40 ms |<=25/40 ms |
| World settlement p95/p99 at4096 fixture entities |<=0.20/0.30 ms |<=0.20/0.30 ms |
| Sustained interval |30 minutes; stats every10s |30 minutes guest stability; stats every10s |
| Resize |960x540,1280x720,1024x768 plus minimize/restore |Authorized surface/minimize/restore scenario |

T085 records target definitions, selected workloads/hardware, memory ceilings
and sustained intervals; it does not certify those targets achieved. World
baselines were collected before storage optimization. Whole-frame CPU/GPU
baselines are still missing and must be measured against these budgets at T098.
The numerical frame budgets are engineering ceilings for the two sample scenes,
not an assertion of measured performance. Report GPU timestamps separately from
CPU submit/present duration. Keep memory ceilings independent of timing gates.

Accepted emulator accommodation (requester: "Chấp thuận tiêu chí MuMu"):
30-minute MuMu process/frame/GPU stability and memory limits replace
physical thermal/battery claims for this selected device. Physical temperature,
throttling and battery endurance remain unmeasured. Preserve every historical non-passing result.
Do not increase resize cases or overlap state-changing/GPU device scenarios.
See p2-world-measurements.md for actual curves, memory costs and regressions.

## Accepted P2 implementation evidence

T092/T094/T096/T097 contribution gates pass against the native reports and Core
soaks in [p2-policy-implementation.md](p2-policy-implementation.md). These do not
close T098. Sanitizer capability is Inconclusive: the compiled ARM64 probe exits
before workload on MuMu VMA47 (runtime supports39/42/48). Functional worker/fence
oracles are independent. The30-minute process tests exercise bounded Core
retention/export and cannot stand in for GPU frame or physical thermal evidence.
