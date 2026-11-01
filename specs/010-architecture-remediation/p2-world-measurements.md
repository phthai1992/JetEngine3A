# P2 World measurement contribution (2026-11-01)

T085 defines engineering budgets; T086-T090 have implementation/measurement evidence. Whole-frame/GPU/soak achievement remains T098.
Baseline World.cpp/World.h were copied from the actual dirty P1 checkout before
storage edits into Saved/Validation/010-p2-world/World-before.{cpp,h}. No git
reset, clean, upstream source edit or assumed clean baseline was used.

## Method

Standalone benchmark has one main, a requested-byte C++ allocator counter and
an independent translation/unit-scale/liveness oracle for every live fixture
entity on every iteration. Native hierarchy tests separately cover rotation,
scale, reparenting and detach semantics. Timing excludes mutation/population and
oracle checks. Samples=1000; percentiles use sorted nearest-rank p95/p99. Seed=0:
deterministic ascending slot edits. Dirty1% means floor(count/100). Sparse leaves
one live entity after high-water allocation; deep attaches each next entity to
the previous entity. The additional reverse-slot4096-level regression exercises
an unresolved ancestor path. Mass-release times the flush after all requests;
recreation between samples is outside the measured interval.

Windows standalone: MSVC v142 /O2, NDEBUG, Release, diagnostics disabled.
Android paired curves: NDK29.0.14206865 clang -O2, API31 ARM64 ELF, NEON,
static libc++, running on MuMu12/API35 through libnb.so; NOT physical ARM64.
Canonical catalog benchmark and unit tests also compile with the existing
NDK21.4.7075529 graph. Do not compare latency across different compiler builds.
RSS includes native bridge and CRT memory, measured as process peak working set
on Windows and getrusage peak RSS on Android. Heap counters include fixture ID/
time vectors and World buffers, exclude allocator headers/fragmentation, CRT,
GPU and native page reservations. They are not whole-process budgets.

Raw data and failed attempts remain in Saved/Validation/010-p2-world. Baseline
scripts and snapshots are retained there; authored reproduction helpers are in
Tests/Performance. WorldScaleBenchmark is a catalogued standalone target on
both OSes, separate from ordinary native test inventories.

## Measured curves

All values below are microseconds, before -> after. Each row passed its oracle.
These are local samples, not promises of supported capacity or frame rate.

| OS | Entities | Workload | p95 | p99 | Timed allocation calls |
|---|---:|---|---:|---:|---:|
| windows | 512 | clean | 2.700 -> 0.700 | 2.700 -> 0.700 | 2000 -> 0 |
| windows | 512 | 1%-dirty | 2.800 -> 0.800 | 3.600 -> 0.800 | 2000 -> 0 |
| windows | 512 | all-dirty | 15.200 -> 10.200 | 18.500 -> 15.300 | 2000 -> 0 |
| windows | 512 | sparse-high-water | 0.700 -> 0.100 | 0.700 -> 0.100 | 2000 -> 0 |
| windows | 512 | deep | 17.400 -> 12.100 | 20.000 -> 16.000 | 2000 -> 0 |
| windows | 512 | mass-release | 129.800 -> 2.300 | 132.900 -> 2.600 | 17 -> 1 |
| windows | 2048 | clean | 11.700 -> 2.800 | 14.000 -> 4.100 | 2000 -> 0 |
| windows | 2048 | 1%-dirty | 10.800 -> 4.400 | 12.800 -> 5.500 | 2000 -> 0 |
| windows | 2048 | all-dirty | 59.500 -> 42.600 | 61.100 -> 74.900 | 2000 -> 0 |
| windows | 2048 | sparse-high-water | 2.700 -> 0.100 | 3.100 -> 0.100 | 2000 -> 0 |
| windows | 2048 | deep | 76.000 -> 52.300 | 82.700 -> 104.500 | 2000 -> 0 |
| windows | 2048 | mass-release | 2001.000 -> 8.600 | 2184.600 -> 12.500 | 20 -> 1 |
| windows | 4096 | clean | 21.700 -> 6.000 | 24.000 -> 7.900 | 2000 -> 0 |
| windows | 4096 | 1%-dirty | 21.100 -> 7.000 | 24.800 -> 10.000 | 2000 -> 0 |
| windows | 4096 | all-dirty | 118.600 -> 97.400 | 120.600 -> 158.100 | 2000 -> 0 |
| windows | 4096 | sparse-high-water | 5.300 -> 0.100 | 5.300 -> 0.100 | 2000 -> 0 |
| windows | 4096 | deep | 140.600 -> 118.800 | 142.300 -> 182.400 | 2000 -> 0 |
| windows | 4096 | mass-release | 7830.200 -> 17.300 | 8306.800 -> 20.900 | 22 -> 1 |
| android | 512 | clean | 7.510 -> 2.551 | 46.920 -> 3.910 | 2000 -> 0 |
| android | 512 | 1%-dirty | 7.160 -> 2.640 | 12.381 -> 2.820 | 2000 -> 0 |
| android | 512 | all-dirty | 9.141 -> 5.339 | 18.690 -> 7.280 | 2000 -> 0 |
| android | 512 | sparse-high-water | 0.600 -> 0.051 | 0.611 -> 0.180 | 2000 -> 0 |
| android | 512 | deep | 29.530 -> 13.730 | 62.821 -> 21.861 | 2000 -> 0 |
| android | 512 | mass-release | 139.203 -> 5.940 | 152.552 -> 9.790 | 10 -> 1 |
| android | 2048 | clean | 31.400 -> 9.810 | 93.692 -> 18.261 | 2000 -> 0 |
| android | 2048 | 1%-dirty | 27.951 -> 10.230 | 36.250 -> 13.130 | 2000 -> 0 |
| android | 2048 | all-dirty | 36.771 -> 21.020 | 46.511 -> 29.660 | 2000 -> 0 |
| android | 2048 | sparse-high-water | 2.610 -> 0.051 | 3.150 -> 0.170 | 2000 -> 0 |
| android | 2048 | deep | 108.741 -> 57.861 | 110.872 -> 63.211 | 2000 -> 0 |
| android | 2048 | mass-release | 1925.605 -> 24.241 | 2178.568 -> 31.950 | 12 -> 1 |
| android | 4096 | clean | 65.270 -> 20.081 | 103.731 -> 29.111 | 2000 -> 0 |
| android | 4096 | 1%-dirty | 67.832 -> 19.720 | 83.981 -> 28.460 | 2000 -> 0 |
| android | 4096 | all-dirty | 81.522 -> 45.430 | 85.921 -> 51.021 | 2000 -> 0 |
| android | 4096 | sparse-high-water | 5.050 -> 0.050 | 5.851 -> 0.170 | 2000 -> 0 |
| android | 4096 | deep | 213.933 -> 115.802 | 237.484 -> 121.023 | 2000 -> 0 |
| android | 4096 | mass-release | 7540.514 -> 51.831 | 8366.848 -> 57.241 | 13 -> 1 |

Retained scratch eliminates two timed allocations per settlement. The first
mass-release may reserve the free list once; subsequent equal-size batches
reuse it. Active/drawable indices preserve slot order. Batch detach/release is
O(active + requested), rather than scanning all historical slots per deletion.
Sorted index edits on creation/visibility changes remain linear in index count;
this contribution makes no constant-time insertion claim. Scratch/slots retain
high-water capacity until World destruction; compacting/reclaiming them is not
implemented. No backend or extraction API changed.

## Correctness, lifetime and saturation

Debug/Release Windows and Android World42/42, Asset19/19, GPU retirement24/24.
Runtime Windows Debug65/65, Release54/54; Android both54/54 (existing diagnostic
applicability). Evidence: signoff-*-{windows,android}-{Debug,Release}.txt and
matching build logs. Latest World42-case evidence is final-world-{windows,android}-{Debug,Release}.txt. The new reverse hierarchy/batch-detach test covers4096
entities and2048 survivors. A forced UINT32_MAX generation test proves saturated
slots never recycle/alias. GPU generation audit routes native registry identities
through GpuUseTracker: saturated generations become0 and are never reserved;
its existing tiny-generation regression passed in the24-case suite.

SIMD records continue explicit identity initialization at create/release and
ToWorldMatrix; builds exercise SSE and ARM64 NEON. Public World reads copy out;
no new borrow escapes. Render content remains generation-tagged and cleared on
release. No World:Object or identity representation change was made.

T090's two real sequential consumers are Asset preparation of admitted cooked
bytes/dependency validation into temporary views (only successful owner-thread
Pump apply publishes Ready), and World transform settlement/drawable selection.
Asset workloads use the existing two authored fixture projects, bounded byte/
request/CPU pools and corrupt/cancel/expiry/thread/cap tests.19-case service/format
and real Runtime integration run on both OSes. No scheduler speedup or new
threading contract is inferred. ADR0021 is a proposal, not implementation authority.

## Limits and historical failures

Early standalone Android build attempts used incorrect math include ordering,
missing native-app-glue/NEON flags and an unavailable API31 link with NDK21.
They were corrected in the standalone helper with NDK29; canonical native
contracts still use the existing project toolchain. An intermediate test build
failed from an ambiguous World alias; its old39-case binary is NOT the new-test
proof. Initial Android asset/runtime execution lacked the fixture environment;
its failing logs remain, and explicit fixture-path retries pass. Catalog coverage
and entry lint initially rejected the uncatalogued benchmark. The corrected
catalog and bounded standalone-entry exception pass dependency/foundation checks.

No soak, race/scheduler, full-frame CPU/GPU, physical thermal/battery or GPU-device
acceptance is claimed by these CPU benchmarks. T098 full-frame/soak achievement remains open. Compare only matching curve files; earlier noisy or slower
intermediate samples are preserved, not reclassified. Source/artifact hashes
are recorded in contribution-evidence.json after final verification.

## Retained-memory cost at2048 fixture entities

| OS | Clean live requested bytes before -> after | Peak requested bytes before -> after | Peak RSS bytes before -> after |
|---|---:|---:|---:|
| windows | 382205 -> 400715 | 594873 -> 603104 | 4796416 -> 4796416 |
| android | 327488 -> 345920 | 454656 -> 462848 | 28868608 -> 29052928 |

Before any dirty flag changes, settlement reserves the full active traversal
path. Allocation failure during capacity growth therefore leaves dirty flags
intact for retry. The v4 curves include this stronger guarantee and supersede
v3 measurements for the final source; older measurements remain historical.

The final Windows2048 deep sample has p99 regression82.7 ->104.5 us despite
p95 improvement76.0 ->52.3 us. This is an observed tail regression, not a Passed
latency-improvement claim or a proven noise diagnosis. T098 must test repeated
matched intervals before concluding deep-tail behavior improved. Other workload
curves and all intermediate samples remain available for inspection.
