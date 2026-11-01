# P2 acceptance evidence

This supplements the historical World/policy contributions; it never changes
an earlier Failed/Inconclusive report. Final acceptance is gated by the reviewed
bundle and final native/fixture reports named in closure.md.

## Approved profile and limits

The requester accepted ADR0021-0023 and replied "Chấp thuận tiêu chí MuMu" to
replacing physical thermal/battery acceptance with thirty-minute process/frame/
GPU stability and memory limits. Selected MuMu12:127.0.0.1:16768, daemon5061,
Android15/API35, ARM64 ELF via libnb.so. Physical temperature, throttling,
battery endurance and physical ARM64 execution remain unmeasured.

ADR0021 requires instrumentation where supported. NDK29 ARM64 TSan compiled but
exits139 before workload: VMA47 unsupported (39/42/48 supported). Its report stays
Inconclusive. Applicable functional adversarial/fence tests are separate; no
race-free certification or worker-default rollout is claimed.

## Real application measurements

Saved/Validation/010-p2-live-30min captures actual Sandbox Debug applications,
194 resident rendered items. Debug is the measured app configuration; Release
is used for standalone World/preparation curves. There is no pre-P2 full-app
baseline, so these are budget checks, not app-level before/after speedup claims.

| Metric | Windows x64 / D3D12 | MuMu ARM64 ELF / Vulkan |
|---|---:|---:|
| Sustained interval |1800 s|1800 s|
| Frame/GPU ten-second windows |180 /180|179 /179|
| Worst window cadence p95/p99 upper bounds |3.0 /4.0 ms|3.5 /9.5 ms|
| Native GPU p95/p99 upper bounds |0.5 /0.5 ms|0.5 /0.5 ms|
| Peak process RSS/working set |349.242 MiB|202.398 MiB|
| Whole-process ceiling |1024 MiB|768 MiB|

Cadence is Draw-end to Draw-end, not display scanout. CPU work is bounded above
by Update+Draw callback wall including waits; these bounds meet20/30 ms. GPU
queries surround native command work, read only after its real fence completes,
excluding scanout/presentation latency. Bins are0.5 ms conservative upper bounds.
Each retained GPU window has positive samples, invalid=0 and a fence-confirmed
timestamp source. The older host gpuTimestamp=Unavailable field describes its
CPU-only stream; actual GPU results use the separate JetEngineP2Gpu stream.

Resource counters in the same logs meet unchanged P1 CPU/GPU/upload/retirement/
queue caps. assess-p2-live.ps1 checks cadence/CPU/GPU/coverage/resources/RSS.
Nine synthetic controls reject exceeded budgets, invalid/missing GPU samples,
missing windows and Failed input without rewriting the input report. Synthetic
controls are not device acceptance evidence.

Windows-Live/report.json remains Failed: the old collector deduplicated identical
lines, counting175 rather than180 windows. Windows-Recovered separately
reconstructs all raw stdout lines and has a fresh Passed budget assessment.
Original summary.json remains Failed. Android-Live remains an Inconclusive raw
capture report; its separate budget assessment is Passed. No capture report is
relabeled as full P2 acceptance. Recovery provenance/hashes are retained.

## World curves

[Paired baseline/optimized curves](p2-world-measurements.md) retain actual
pre-optimization snapshots. Fresh six-shape512/2048/4096-entity1000-sample curves
are t098-world-* in Saved/Validation/010-p2-policies, with independent correctness
oracles on every row. At4096:

| Workload | Windows p95/p99 us | MuMu p95/p99 us |
|---|---:|---:|
|clean|6.500 /8.500|20.501 /31.309|
|1%-dirty|7.100 /10.100|20.160 /30.450|
|all-dirty|83.100 /84.700|47.281 /54.061|
|sparse high-water|0.100 /0.100|0.051 /0.171|
|deep hierarchy|108.200 /112.500|115.672 /127.362|
|mass release|17.700 /23.500|54.001 /61.770|

Settlement meets0.20/0.30 ms; timed settlement allocations0, first release1.
Requested heap peaks1354552/925696 bytes are below4 MiB. Requested bytes exclude
allocator/native/GPU overhead. Curves ran during the host app soak: disclosed
concurrent host load, not a quiet paired baseline. Standalone NDK29 and NDK21
catalog binaries are different compiler builds, never interchangeable speedups.
Worker0/1/2/publication costs are in [policy evidence](p2-policy-implementation.md).
Worker0 stays default because1/2 were slower; no render thread is enabled.

## Race, lease, lifecycle, retention

New T098 tests run a slow consumer thread holding all three packets, force
backpressure and out-of-order release, then check1000 exact frame/item/surface
oracles and returned leases/storage after join. Packet age can grow under this
artificial load; no FIFO/latency guarantee is introduced. Another adversarial
test cancels during Fence for0/1/2 workers, acknowledges running work and proves
queued work is skipped. Existing Asset/World revision/generation/access and
exception oracles remain active.

Native D3D12/Vulkan probes verify pending-fence retention, acquired-image discard
and upload completion. Both real Windows projects submit complete populations;
Android Sandbox exercises World replacement and same-process session reset.
Windows uses ONLY960x540/1280x720/1024x768 plus minimize/restore, one live surface.
Android resume records PID2874, session1, World1, surface1->2,235 ms and
marker1:0:1 across2 pre/1 post samples. Its image and the fresh resident capture
were inspected: the triangle grid and overlapping depth witnesses remain visible.
Separate visual review binds PNG hashes; raw observations remain historical.

Both1800-second Core processes preserve critical lifecycle records:0 critical
drops,1466512-byte bounded storage,1800 successful sink drains. They supplement
the GPU app soaks. Overflow/truncation/export-loss controls deliberately produce
Inconclusive and remain so.

## Product and migration limits

Unmeasured: physical thermal/battery, successful TSan, scanout latency, pre-P2
full-app baseline and Release app-soak performance. No universal population/FPS
promise. Packet copy/thread-start costs, finite retention and explicit pressure
are real tradeoffs. Recompile C++ consumers of captured-work/diagnostic/pin types.
Cooked v1 and EntityId representation remain unchanged. ECS, editor, networking,
full render graph, reflection/GC, plugin ABI and World:Object stage3 remain out
of scope. No commit/push or The Forge modification is made.

## Final current-artifact retry and closure

T101/T102 adds an independent full1800-second Windows Debug retry with179
frame/GPU windows and an archived executable matching its recorded hash.
Worst window cadence p95/p994.5/9.5 ms, CPU callback-wall upper bounds4/9 ms,
GPU0.5/0.5 ms and peak RSS341.305 MiB all pass. The native client extent was
observed1280x720. Shutdown has0 critical drops/truncation and no diagnostics
loss, while ordinary evictions/truncation stay counted. The original first-run
Failed report and recovery remain unchanged. Final native/fixture counts,
archive hashes and the source-compatible reviewed bundle are in closure.md.
No mandatory selected-profile criterion remains missing; the product limits
above remain unmeasured and explicitly do not become Passed evidence.
