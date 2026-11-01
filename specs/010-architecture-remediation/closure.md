# Feature010 closure — current P2 checkpoint

T098 selected-profile gates pass: all five native platform/configuration reports
in Saved/Validation/010-p2-t098-signoff-native,36 correctness-checked workload
rows, actual1800-second Windows/MuMu GPU app measurements, lifecycle/resource
probes and bounded retention processes. See [P2 measurements/limits](p2-acceptance.md).
The requester accepted the MuMu process/frame/GPU/memory substitute for physical
thermal/battery acceptance. ADR0021 requires instrumentation where supported;
unsupported TSan stays Inconclusive. No physical or race-free claim is made.

T099/T100 reconciliation below is complete. T101/T102 final current-artifact
archive/fixture/bundle publication is complete. Fresh Windows capture with
the fixed collector supplements the recovered first run and retains the actual executable. Original Failed and
Inconclusive reports are unchanged. No commit/push/reset/clean is performed.

## Final T101/T102 signoff

Final reviewed bundle: Saved/Validation/010-p2-milestone/bundle.json. Validate with
Tests/Validation/run-validation.ps1 -Scope P2 -Platform All -DeviceSerial
127.0.0.1:16768 -DeviceKind MuMu -MilestoneEvidencePath
Saved/Validation/010-p2-milestone/bundle.json, using a fresh output directory.
The ten required leg reviews bind the final source/profile and immutable raw
supporting artifacts. Historical Failed/Inconclusive records are supporting
limitations and never stand in for a Passed required leg. Source/configuration/
artifact identities at execution remain unchanged in the original reports.

- Native:010-p2-t098-signoff-native; Windows Debug/Automation424 cases each,
  Release402; Android Debug/Release397 each. Runtime84/73/84 and73/73;
 20 additional Release Runtime runs per OS each73/73, including1000-packet
  slow consumer and cancellation-during-fence oracles.
- Fixtures:010-p2-t101-fixtures-final, Windows9/Android12 declared checks.
  Final added supporting-artifact integrity guard passes separately in
  010-p2-policies/t102-evidence-protocol-final.log. No native/fixture generators
  overlap. Nine P2 measurement controls also reject reuse of old reports.
- Both Android projects/configurations package correctly. ContentValidation's
  fresh Debug lifecycle/capture and Release package are supplementary to the
  shared native matrix, not a second whole P1 rerun.
- Final Windows retry:010-p2-live-windows-retry/Windows-Live;1800 seconds,
 179 frame/GPU windows, cadence worst p95/p994.5/9.5 ms, CPU callback-wall
  upper bounds4/9 ms, GPU0.5/0.5 ms, peak RSS357883904 bytes.
  Native client extent1280x720 was observed. Saved shutdown evidence has
  diagnosticsInconclusive=false,0 host/Core critical drops and0 critical
  truncation; counted ordinary eviction/truncation is retained.
- Final D3D12 probe:gpu-production-windows-e31eca6c00f24bd2a885522ba98e642a.
  Final three resize/minimize/restore cases preserve session1, surface1->4,
 41 marker/scene samples and at most1 live surface. MuMu Vulkan/lifecycle/
  surface/visual evidence is listed in p2-acceptance.md and the reviewed bundle.

Retained live artifacts SHA256:
Windows CD4CA34DB8807071086B7CE935652384F942F29BB18376A49C60945A2C72AB10;
MuMu APK733C025619265BD9BA32E4FFC65E64BAEA62035E80C1E2343A0CC7D79A216D36.
HEAD remains9448e773944acf324af6b91caa8d32549e28cb99, with the existing dirty
working tree retained. The Forge is clean7443530ef7e888771f307de74b7872becfd64450.
The204 frozen engine/framework/project/build inputs in
010-p2-policies/t098-code-inputs.json match the final tree. Later edits are
owning/status documentation and tested validation tooling. This explicit
compatibility review does not pretend every earlier global dirty fingerprint
matches the final documentation. Reproduction code and all evidence hashes are
in the milestone directory; no commit/push is made.

No required task remains open under the approved MuMu profile. Product limits
remain explicit: unsupported TSan, physical thermal/battery, scanout latency,
pre-P2 full-app baseline and Release full-app performance were not measured.
Default worker0 and owner-thread consumption remain; no universal FPS/scale
claim. Old Failed/Inconclusive logs and raw capture summaries are unchanged.

## Finding and small-contract review (T099/T100)

| Finding | Implemented owner and behavioral evidence | Scope/limit |
|---|---|---|
|R01|ForgeGraphicsDevice/Registry wait-before-release; ForgeRetirementRegistryTests and real D3D12/Vulkan pending-fence/discard/upload probes|Failed waits never authorize retirement|
|R02|ObjectTable restricted access; ObjectLifetimeTests/ObjectShutdownTests and positive/negative public-header consumers|Owner/thread/store/epoch expiry and rollback enforced|
|R03|ObjectRegistrationTests/ObjectIdTests/EntityIdTests; nonreused domains and saturated-slot retirement|Duplicate registration preserves identity; no resurrection|
|R04|NativeInputAdapter, InputSampleAssembler/InputCommit tests and preserved P1 production-source/drop controls|Upstream host/window loop unchanged; no Forge fork|
|R05|Shared native/fixture inventory, standalone headers/compiler includes, package allowlists and negative evidence controls|Windows Debug/Release/Automation; Android Debug/Release|
|R06|Asset/Cooker/session service/GpuContentStore; format/scope/cancel/cap tests and both real projects' lifecycle/content runs|Cooked v1; separate CPU Ready/GPU Resident; close acknowledges work|
|R07|Declared RHI layouts/indexed textures/ForgeCommandList; invalid binding/command tests and real layout consumers|Minimal accepted capability set; no full render graph|
|R08|Complete RenderScene/batched Renderer/three leased packet slots;1000-packet slow consumer and native pin/fence lifecycle|No overwrite/truncation; production consume remains current-thread|
|R09|World scratch/iterative hierarchy/active indices/batch detach; hierarchy tests and36 workload oracle rows|0 timed settlement allocations; first release reserves once|
|R10|Real Asset+World preparation and bounded executor;0/1/2-worker/access/cancel/fence oracles;20 repeats per OS|ADR0021; worker0 default; variable-step/input edges unchanged|
|R11|Object safe-point close/no resurrection; World saturated-generation retirement and measured mass release|No new async object-destruction policy; World:Object stage3 excluded|
|R12|NV1/EO1 time/view guards; finite/unchanged-output/reverse-Z/scale native oracles|NaN/overflow fail before mutation; legal zero scale retained|
|R13|JetEngineModules catalog-derived dependency/status views and owner/contract/error/compatibility negative lint|Source presence does not certify behavior|
|R14|Accepted ADR lineage/Constitution4.0.0/module ownership and current status reconciliation|No accepted decision silently rewritten; historical results retained|
|R15|Bounded Core/host retention/export; overflow/truncation/loss oracles,1800-second memory processes and resource counters|Loss remains Inconclusive;2 MiB bound; finite history|

C1-C9 in contracts/remediation-contracts.md map respectively to R02/R11,
R03, R01/R07/R08, R04, R06, R06/R13, R12, R05 and R08/R09/R10/R15 above.
Small-contract checks also cover generation exhaustion (EntityId/registries),
SIMD initialization/view conventions (World/RenderCore), scalar cooked encoding
(Asset/cooker), binding/error domains (RHI/EO1), cadence/input edges (Runtime)
and standalone public-header compatibility on both compilers. Persistent type/
property schema and plugin ABI have no consumer here and remain gated future
design; they are not claimed implemented. Deferred advanced graphics and
World:Object stage3 do not become part of P2 through this review.

Migration: recompile consumers of captured-work/diagnostic/pin C++ types.
Cooked v1, EntityId representation, result-code numeric ordering and native host
loop remain compatible. Worker0 and owner-thread packet consumption remain
defaults. No UObject/reflection/codegen/GC, ECS, editor or networking is added.

---

# Historical P1 closure — 2026-11-01

P1 implementation and contribution acceptance are complete. Final frozen-source
verification is authoritative in Saved/Validation/010-p1-signoff-*/summary.json
and 010-p1-milestone/bundle.json. A missing/non-Passed signoff means the checkpoint
is still open; no report is prefilled Passed. P2 source work has not started.
No commit, push or merge is claimed. Existing unrelated documentation remains.

The Forge is clean upstream7443530ef7e888771f307de74b7872becfd64450. ADR0019/0020
record private NativeInputAdapter acquisition while preserving the upstream host.
No fork bundle, revision lock or restoration dependency remains. Earlier fork
and incomplete-state notes below are historical contribution records only.

Implemented content flows are native deterministic cooking, generated factory/
asset/shader recipes, bounded Runtime-owned CPU service, closing World demand
scopes, acknowledgement/drain, RenderCore GPU residency, actual-fence retirement,
declared indexed/textured bindings and complete snapshots split into128-item
batches. Legacy project geometry/shaders/semantic guessing are removed. World
changes only render-content records; storage and parenting remain deferred.

The final native inventory is379 cases per Windows configuration and374 per
Android configuration. Windows Debug/Release/Automation builds both projects;
Android Debug/Release runs for Sandbox and ContentValidation separately through
run-validation. Both compilers check standalone public headers, positive/negative
access consumers and actual include dependencies. APK inspection requires stored
cooked v1 Android content, all four shader stages and Release exclusions.

Native contribution evidence: input-production-windows-45f3175b2f154104a6cfbc6c35a3bf21
and input-production-android-9580594d5bf042bab030f575715729bb correlate source,
normalization, commitment and game effect, with dropped-translation controls.
GPU probes gpu-production-windows-80962dbb571441d8a51640cb4cd7c61f and
 gpu-production-android-fe57b6286e97403682b979f97fc74a96 prove actual pending-fence
retention, acquire discard, split upload, final-fence residency and recovery.
Final source-bound reruns are referenced by the milestone bundle.

Inspected native images show194 Sandbox objects and132 square textured quads
on both platforms. Actual World replacement and same-process session reset are
recorded. Windows20 resize/minimize/restore cycles preserve marker/scene and
permit at most1 live surface. Android native term-window recreation preserves
PID2695, session1, World1 and marker1:0:1, surface1->2 in557ms with2 pre/6 post
marker samples (010-p1-surface-witness-final.log); its image was inspected.
No-input, cancellation/late IO, failed init/open and cap/exhaustion cases are
covered separately by the common native suites and GPU probes.

The unchanged profile SHA256 is
7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C.
Resource evidence validates current/peak CPU/IO/upload/GPU/retiring storage,
queue bounds and completion ordering. Retiring is a GPU subset. Windows workflow
also passes with Android/JDK/NDK/CMake/Ninja/Gradle absent in
010-p1-windows-isolation-retry.log, including3 real content captures and20 reloads.
Automation now waits for resident content rather than certifying a loading clear.

The requester explicitly substitutes MuMu instance12, serial127.0.0.1:16768,
Android15/API35, ABI x86_64,arm64-v8a,x86 and libnb.so. These are emulator/bridge
facts, not physical ARM64, thermal or validation-layer coverage. Default checked
native Vulkan present replaces the earlier Swappy diagnostic workaround. A MuMu
physical screencap stall was preserved as Failed, only instance12 was restarted,
and the content capture then passed. Capture commands now have a bounded timeout.

ADR0012–0018 acceptance, Constitution4.0.0 and predecessor lineage were verified;
0019/0020 implement the accepted no-fork direction. NV1/EO1/schema and owning
README contracts co-land with source. Milestone validation requires explicit
reviewed source/profile/hash-bound story/device evidence; native suites alone
cannot close P1. P2 cannot pass through this P1 evidence gate.

---

## Historical contribution checkpoints

# Current checkpoint — 2026-11-01

P1 remains open for final source/configuration/artifact-matched validation. P2
is locked. The Forge is clean upstream7443530ef7e888771f307de74b7872becfd64450;
there is no fork restore dependency. ADR0019/0020 document the accepted private
NativeInputAdapter. Earlier bundle/fork descriptions below are historical and
are not production restoration instructions or current acceptance evidence.

The native AssetCooker, scoped asynchronous AssetSessionService, RenderCore GPU
cache, declared indexed mesh/material/texture bindings and >128 batching are now
implemented. Renderer contains no built-in sample geometry/project shader route.
World changes only render-content extraction records. Both projects run with
the same engine sources; Sandbox emits194 items, ContentValidation132. Windows
unit evidence currently includes Asset19, Renderer10, Runtime65, Combined88 and
ForgeRetirement24 cases; final inventory reports must establish all configurations.

Actual Android content/lifecycle reports use the authorized MuMu serial and
record mixed ABI/native bridge facts. Sandbox's direct-display image shows the
16x12 grid plus2 depth witnesses. A stale host extent after session recreation
stretched ContentValidation; reading current ANativeWindow dimensions fixes it.
The inspected report content-production-android-ContentValidation-5f8d38d81ed448e6b6091516bd88c575
shows132 square textured quads after actual World replacement and same-process
session reset. Submission and visual evidence are separate. The fixed profile
hash and native samples remain attached to each report; no physical-device or
validation-layer coverage is inferred.

Native GPU probes independently prove pending-fence retention, acquired-image
discard, split upload, final-fence residency and exact allocation recovery.
The remaining checkpoint is both-platform final matrices, production input and
surface/lifecycle reruns, capped-profile reconciliation and governance audit.
Generated-output fixtures must run without concurrent authored edits or native
generation. Failed attempts remain preserved rather than relabelled Passed.

---

# P1 implementation checkpoint — open

Date: 2026-10-31. Branch: `codex/010-architecture-remediation-p1`, reused checkout
at base revision `9448e773944acf324af6b91caa8d32549e28cb99` with the requester's
pre-existing dirty documentation preserved. No commit, push or merge is claimed.
**P1 is incomplete; P2 implementation remains locked.**

Implemented slices: shared catalog/resolver and complete native test inventory;
package/vocabulary/governance checker repairs; schema1 validation/build receipts
and required compiler include extraction; GPU wait-before-release and retry/fail
closed behavior; NV1 checked time/view/projection; restricted object client/owner
authority, expiring close access and nonreused domain-scoped ObjectId; external
registration cleanup/diagnostics; approved cooked-byte boundary fixtures.

Continuation after the premature stop: T060/T061 now add deterministic v1
mesh/texture/material fixture inputs from both projects, stable IDs/content keys,
full-file SHA256 and checked bounds/count/kind/layout validation, plus the
engine-owned byte-source interface. This is format/CPU groundwork, not the
general service, two rendered game consumers or GPU retirement. Reports for this
slice are under `Saved/Validation/010-content-windows/` and
`Saved/Validation/010-content-android-{debug,release}/`; input byte hashes are
bound alongside executable hashes in build receipts.

The Release preset failure was traced to a pinned-source conditional: default
preset fallback runs only with ENABLE_GRAPHICS_RUNTIME_CHECK. The Android overlay
now retains that check with matching private native ABI flags. This is not proof
of full emulator rendering; live APK attempts and surface/visual observations
remain non-passing until the actual scenarios succeed. The earlier conclusion
that this error by itself demonstrated an incapable emulator was premature.

The baseline retained 268 historical Windows cases, never a fixed future count.
Red evidence covers submitted resize release, wait failure, duplicate/foreign
registration, matching-slot/reconstructed table alias, NaN/scaled overflow, NV1
conditioning/projection failures, wrong-case shader package entries and negated
comments hiding declarations. An unrestricted client flush compiles against the
archived pre-fix headers on both compilers; current positive clients compile and
current forbidden consumers fail for the intended access restrictions. Every
current public header also compiles independently on MSVC/NDK with the declared
math gateway capability and native platform flags.

Windows Debug/Release/Automation and Android ARM64 Debug/Release use the same
authored common source lists. Android adds the previously missing pure host,
runtime/commitment, headless, combined and public-contract executables, with no
shipping linkage. Actual MSVC tracking logs and Clang/Ninja dependencies must
cover the expected translation units. New/unlisted modules, private traversal,
undeclared edges, cycles, empty graphs and missing native targets fail closed.

Evidence is generated, ignored output. The report status and embedded source,
catalog, toolchain, configuration and artifact hashes are authoritative:

- `Saved/Validation/010-baseline/`: original state/toolchains/inventories,
  failing-before probes, zero-difference catalog normalization, public-header
  checks, package inspections, Windows isolation and surface observations.
- `Saved/Validation/010-final-fixtures/summary.json`: current host fixture gates.
- `Saved/Validation/010-final-windows/summary.json`: all Windows configurations,
  suites, compile guards/public headers and compiler include evidence.
- `Saved/Validation/010-final-android/summary.json`: Debug/Release native ARM64
  ELF execution on the explicitly selected MuMu instance, plus both APK inspections.

The Windows-without-Android wrapper passed the full Windows build/test/lifecycle
matrix with Android/JDK/NDK/CMake/Ninja/Gradle tools absent and fail-fast sentinels
installed. Twenty real Windows resize/minimize/restore cycles passed with one
live rendering surface at most, preserved session/World/scene, and no resources
outliving shutdown. World storage and EntityId source are unchanged; ObjectId
alone widens to 16 bytes. World:Object stage3 remains deferred.

## Remaining required P1 legs

| Scope | Current limitation and remaining work |
|---|---|
| T002 resource profile | Passed selection: actual128MiB Vulkan device-local allocation/bind/release on MuMu, zero submissions; available PC/MuMu CPU memory and PC VRAM checked. Profile/source/probe hashes are in Saved/Validation/010-resource-profile/profile.json. Rendering and retirement stress remain separate. |
| US2/US3 production lifecycle | Windows surface cycles pass. MuMu Debug smoke passes with existing raw-present diagnostics, but three bounded surface attempts did not observe the exact term-window/recreation sequence. This is Inconclusive; T021/T030/T043 remain unchecked. |
| Default Android present | Existing MuMu Swappy path returned VK_INCOMPLETE/SIGTRAP; raw-present Debug is a distinct diagnostic path. No Release/default-present success or visual acceptance is manufactured. |
| US4 T044–T056 | Completed under accepted ADR0019/0020 on unchanged upstream7443530. Private native adapters, 256-event/10-contact normalization, immutable commitment and game consumer pass native suites, actual source/consumer positive and disconnected controls, Windows focus/reload and MuMu Home/confirmed surface recreation. Exact evidence and diagnostic-present limitation are in validation-matrix.md. Rejected fork artifacts were removed from production source. |
| US5 T060–T081 | Versioned cooked schema/fixtures, bounded acknowledged byte reads, typed startup loading, generated project composition, distinct ContentValidation and EO1/RHI declarations are implemented and passed common native matrices. GPU retirement/bindings, asynchronous Asset/session scopes, production cooker/residency and >128 rendering remain open. |
| P1 T082–T084 | Reconcile every required source/artifact/device/profile leg after the remaining implementations; full P1 acceptance is still open. |

Requester override: `dung MuMu emulator, không cần máy thật`. This run therefore
uses `DeviceKind=MuMu`, serial `127.0.0.1:16768`, API35 and the observed mixed
ABI/native-bridge facts. The advertised Adreno name and ARM64 ELF execution are
emulator facts, never physical Adreno/native-silicon evidence. The existing
seven ADR/amendment approvals remain accepted; none is requested again.

No `.specify/extensions.yml` hooks were registered. Owning source contracts,
tests and documentation are included together; unperformed tasks remain open.

## Ordered input source/native checkpoint

Current common native reports: Saved/Validation/010-ordered-input-windows
(Debug/Release/Automation) and010-ordered-input-android (Debug/Release).
Fixtures passed on both platforms in010-ordered-input-fixtures. FoundationHost
now executes50 cases, Runtime62 and the combined consumer suite85, with the
ordered transition/contact/capacity/epoch/counter cases shared across platforms.
The public input event layout and standalone headers compile on both toolchains.

Actual production input evidence is in input-production-windows-* and
input-production-android-* beneath Saved/Validation. The latter records MuMu,
mixed ABI/native bridge, selected app display, Debug raw-present, exact APK and
OS-injector hashes. Native events reach the real producer, then normalized and
committed samples correlate with game-authored viewpoint effects. The deliberate
drop control still observes source events and yields zero delivered events and
zero viewpoint writes. This proves the source path, not the remaining Home,
Release/default-present, surface-recreation or GPU/content acceptance legs.

Android shipping compiler caches now persist under NativeShipping outside the
regenerated packaging scaffold. This preserves actual Debug and Release Ninja
dependencies across configuration generation. The source bundle restores from a
base-only repository, refuses dirty source and rejects an incorrect bundle hash
before mutation; all three owning fixtures passed.

## P2 independent contribution (2026-11-01)

Implemented T086-T090: standalone benchmark/oracles with paired512/2048/4096
curves, retained iterative transform scratch, active/drawable slot-order indices,
one-scan batch detach/release, permanent saturated-slot retirement, and private
Asset preparation with owner-thread apply. Windows/Android Debug/Release World
42/42, Asset19/19, GPU retirement24/24 pass; Runtime Windows Debug65/65 and Release
54/54, Android54/54 pass under existing configuration applicability. Public header
and authority compile contracts pass both compilers; foundation/dependency/
vocabulary/generated-output checks pass after catalog registration.

Exact curves, cost/limitations and historical failed attempts are retained in
[p2-world-measurements.md](p2-world-measurements.md) and Saved/Validation/010-p2-world.
No whole-frame, GPU timing, race or long-session closure is inferred from World
microbenchmarks. T085 records concrete engineering timing/memory targets and sustained intervals;
whole-frame/GPU achievement and proposed emulator thermal accommodation remain
T098 acceptance obligations, not achieved by profile definition. T091/093/095 have
concrete ADR0021/0022/0023 Proposed drafts, awaiting requester acceptance. No
scheduler, frame publication lease or diagnostic retention migration is coded.
T092/094/096 and remaining T097-T102 are unperformed. The P2 milestone remains open.
Forge stays clean at7443530ef7e888771f307de74b7872becfd64450; P1 dirty work is retained.

## P2 decision acceptance (2026-11-01)

The requester accepted ADR0021–0023: "Duyệt cả ADR0021–0023". T091/T093/T095 are
complete; scheduling/publication/retention implementation and validation remain
T092/T094/T096. This supersedes pending-approval statements above, without
reclassifying any historical test result or claiming the P2 milestone closed.

## Accepted-policy implementation contribution (2026-11-01)

T092/T094/T096 and independent T097 are complete as contribution tasks. The
[p2-policy-implementation.md](p2-policy-implementation.md) ledger binds code,
0/1/2-worker and scope/revision oracles, three-slot/resource pins, bounded
retention/export, source/header checks and real1800-second Core process tests.
Evidence root: Saved/Validation/010-p2-policies. Initial Inconclusive/failed
attempts remain historical; fresh retries are separate. Worker0 remains default
because1/2 were slower on the measured256-entity fixture. No render thread or
fixed-step policy change is enabled.

T098 remains open: no full application/GPU/thermal/battery or physical-device
claim follows from the isolated Core soaks. TSan compiled but exited139 on
MuMu's unsupported VMA47 before running, so its leg stays Inconclusive. T099-T102
are not executed before complete P2 acceptance. No ADR approval remains pending.
