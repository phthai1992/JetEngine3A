# Accepted P2 policies: implementation and contribution evidence

Date:2026-11-01. Authority: Accepted ADR0021, ADR0022 and ADR0023; requester
approval: "Duyệt cả ADR0021–0023". This closes the implementation contribution
T092/T094/T096 and independent maintenance T097, not the T098/P2 milestone.
The existing dirty P1 checkout is preserved; no reset, clean, commit or Forge
source edit was performed. Upstream stays7443530ef7e888771f307de74b7872becfd64450.

## Scheduling and access

EngineRuntime owns the private64-record executor (up to8 declared ranges/record),
selectable0/1/2 workers. Capture/apply stay on the native owner; Prepare receives
only captured data. Asset copies complete admitted encoded bytes and descriptor/
validation/dependency metadata into one charged native-page allocation. Narrow
atomic cancellation/acknowledgement cells remain alive until apply. Domain,
session and nonreused preparation tokens reject stale/foreign results. A new
scope sharing an asset waits for cancellation acknowledgement before fresh publish.

World captures compact live placement/parent/visibility rows, not dead high-water
slots, a live World pointer or unrelated render data. Capture/output/scratch are
bounded to4 MiB with one outstanding capture per World. Iterative preparation
handles parents first; owner apply checks identity/generation/revision and copies
only dirty matrices. Visibility selection preserves source slot order. Tight
admission retains the existing sequential owner fallback.

Asset fence precedes game Tick; World fence follows release and precedes Extract.
Apply uses stable admission order. Overlapping write/read-write access serializes.
No worker runs gameplay/IO/native GPU calls. Threads are created/joined at the
current Fence implementation; no persistent pool or render thread is enabled.
Variable-step time and input edge commitment stay unchanged.

## Leased publication and GPU pins

The three slots transition Free -> Building -> Published -> Leased -> Free with
release/acquire synchronization. Leases are move-only. Full slots count backpressure;
8 MiB admission per packet includes copied items/metadata/pins and rejects oversize
atomically with CapacityExceeded. A source scene is not truncated. Metadata includes
session/world/frame/surface identity and a monotonic CPU packet age.

RenderCore residency pins share GPU caches with their own technical Asset demand
scope. World closure cannot revoke those CPU requests/uploads or native geometry
ownership. Owner collection of returned leases releases pins; shutdown refuses
while a consumer lease remains outstanding. Renderer switches cache owners without
forcibly closing a leased cache. Submission refs still protect native resources
through actual backend fences under ADR0015. Epoch mismatch discards recording.
Initial publication/render consume remain on the owner thread.

## Bounded diagnostics and compatible evidence

Core uses fixed inline text records:4096 ordinary plus1024 critical, at most256
bytes/record. Producers select lifecycle category; Core knows no World/GPU names.
Failures are unsampled. Shipping samples ordinary frame indices once per120 frames.
Ordinary overflow evicts only ordinary records; critical overflow/truncation and
export failure are sticky Inconclusive evidence. Counters saturate; sequence IDs
never wrap. Clear requires acknowledgement of a complete unchanged exported summary
and creates a new interval without reusing sequence IDs.

The host keeps1024 critical/256 ordinary lifecycle events,448 full bounded game
witnesses (512-byte text) and1024 Core critical copies. Full witness transport
preserves existing marker fields; its unavailable phase is explicitly empty.
The combined Core/host arenas, metadata, staging and two256 KiB export blocks
fit a compile-time2 MiB storage bound. Collection does no disk IO; export drains
outside collection. JSON adds Core critical/counter data and Inconclusive status.
Flush/close must succeed before a pending report is committed as the final file.
The existing events array stays compatible. Both lifecycle validators reject
lost-critical intervals rather than returning Passed.

## Native correctness and limits

Evidence root: Saved/Validation/010-p2-policies. Final-* reports and matching
final-native-build-* logs cover Windows Debug/Release/Automation and Android Debug/Release. Windows Runtime
82/82 Debug/Automation and71/71 Release; Android71/71 in both configurations. Asset21/21,
Renderer11/11, World43/43 and native retirement24/24 pass in each tested configuration.
These are proportional changed-owner suites, not a repeated full P1 signoff.

Oracles cover0/1/2-worker real Asset/World results, stable conflicting writes,
saturation, cancelled/closed/new scopes, premature/wrong-thread apply, stale World
revision, compact sparse capture, independently checked entity generations, reverse-slot hierarchy/rotation/scale, three held
leases, out-of-order release/recovery, packet capacity and pin drain. Renderer
proves old World closure does not delete leased native geometry; last-owner release
deletes it once. Backend fence/retirement regressions remain passing.
Public standalone/authority compile contracts and source foundation/dependency/
vocabulary/generated-output gates pass; dependency lint alone is not compiler
include extraction. T097 adds15 Windows/14 Android catalog-driven views with
owner/contract/error/compatibility/link negative controls under Windows PowerShell5.1.

Actual Windows resize/minimize/restore uses only960x540,1280x720,1024x768,
three scripted cycles. Current report preserves session1 through surface1->4,
unchanged marker/scene witnesses, at most one live surface and zero critical drop.
It is an actual native lifecycle run, not a pixel-comparison screenshot oracle.

The sanitizer probe compiles but MuMu execution exits139 before workload start:
"unsupported VMA range", found47, supported39/42/48. This leg is Inconclusive,
not race-free/Passed. Functional adversarial/fence oracles are separate evidence.

## Measured costs (Release, local samples)

Headless Tick,256 chain entities plus real Asset demand,20 warmup and200 timed
samples; each sample checks the final matrix, and the test checks demand delivery.
Values are microseconds, not full-frame/GPU time or a supported frame-rate promise.

| Workers | Windows p95/p99 | MuMu p95/p99 |
|---:|---:|---:|
|0|6.200 /8.000|11.621 /21.530|
|1|169.800 /200.800|360.166 /401.417|
|2|252.500 /296.900|507.720 /619.291|

Per-Fence thread startup/join is a measured cost on this fixture;0 stays default.
Asset current/peak charges are327680/393216 bytes on Windows and204800/208896 on
Android in this test. Private preparation remains inside the existing P1 CPU caps.

One-item publication round trip,1000 samples with a value oracle: Windows p95/p99
0.200/0.200 us; MuMu0.210/0.751 us; pool storage896 bytes for this fixture. This
measures CPU publication only. Historical T085-T090 World curves remain tied to
their original storage contribution; new capture/publication cost is not hidden
inside those older numbers or presented as a universal scaling improvement.

## Thirty-minute retention/export processes

Both standalone processes emit sampled metrics every10 seconds and export once
per second. They run more than100000 ordinary events while preserving initial
critical lifecycle evidence and asserting capacity/loss bounds. This is a real
wall-clock Core-only soak, not a synthetic-duration or full GPU/app thermal soak.

| Platform | Elapsed seconds | Storage bytes | Peak process RSS/working-set bytes | Ordinary evictions | Critical drops | Successful sink drains |
|---|---:|---:|---:|---:|---:|---:|
|Windows x64|1800.004|1466512|5648384|110030|0|1800|
|MuMu ARM64 ELF/libnb|1800.012|1466512|30068736|112467|0|1800|

Windows uses MSVC v142; standalone Android uses installed NDK29/API31/static
libc++. Catalog tests retain their existing NDK21 graph. API35/MuMu instance12,
serial127.0.0.1:16768, ADB_SERVER_SOCKET=tcp:localhost:5061 only. No physical
ARM64/temperature/battery inference is made. The frozen soak-source files and
binary hashes are retained. The sole subsequent producer-header change is two
test-only friend declarations for saturation injection; runtime layout/behavior
are unchanged, and final native tests compile the current header.

## Historical failures and remaining acceptance

Keep the initial host resize Inconclusive report: it correctly caught Tick/RenderFrame
misclassified as critical. The category fix passed separately. Keep the failed
intermediate build/consumer/pin logs and use their later named retries, never
rewrite them as Passed. Lost-critical negative control must reject for its intended
Inconclusive reason. Earlier smoke duration0 results are not thirty-minute evidence.

T098 still owes the complete approved frame/GPU/workload/device/race/soak matrix;
its full application thermal/battery leg is not satisfied by Core process tests.
T099-T102 remain conditional on P2 acceptance. No stable plugin ABI, persistent
property schema, ECS, editor, networking, full render graph or World:Object stage3
is added. Recompile C++ consumers of new captured-work/text/pin types; cooked v1,
EntityId representation and generic result-code numeric values remain unchanged.
