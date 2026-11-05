# Phase 8: Measured timings and memory

- Date: 2026-11-05; two independent projects on Windows and user-selected MuMu.
- Source BuildFingerprint: `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Resource-profile SHA-256 unchanged: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Raw measurements](../../../Saved/Validation/012p8-final2/measurements.json),
  [audit](../../../Saved/Validation/012p8-final2/audit.json),
  [assessment recipe](../../../Saved/Validation/012p8-assess.ps1).

Each production case completes **120 cycles / 81 historical mesh-material
combinations** with the existing 34-entry/two-shader catalog. Two old CPU packet
leases are held, real backend incomplete fences/uploads are observed, then the
cache is explicitly trimmed/drained to the declared Common set. No cap was raised.

## Timing observations

All numbers are microseconds from a monotonic native clock, not shell timings.
Startup has one sample per process. Preflight/post-prepared each have 121 matched
operation observations (initial World plus 120 additive operations); unload has
121. Complete identity keys correlate events and deduplicate Android text/JSON.

| Platform / project | Startup | Preflight median / p95 | Post-prepared median / p95 | Unload median / p95 |
|---|---:|---:|---:|---:|
| Windows / Sandbox | 280755 | 1391 / 1658 | 143 / 185 | 1211 / 1454 |
| Windows / ContentValidation | 280005 | 1329 / 1461 | 132 / 268 | 1169 / 1291 |
| MuMu / Sandbox | 391426 | 5179 / 6421 | 4235 / 4934 | 5000 / 6956 |
| MuMu / ContentValidation | 362938 | 4895 / 5981 | 3961 / 5109 | 4766 / 6351 |

Preflight is accepted-request through Prepared, including IO and frame scheduling.
Post-prepared is Prepared through successful outcome, including native activation,
settlement and plan release; it is **not pure constructor CPU time**. Startup is
accepted World request through Ready, not process start or first pixel. Unload
includes the DeferredRelease/scope acknowledgement interval. The largest observed
ContentValidation/MuMu unload is 61850 us; no hitch-free/FPS/thermal claim follows.

## Current/peak accounting

Bytes below are actual reported counters. `planPeak`, CPU Asset/IO/upload peaks,
GPU allocated/retiring peaks are service high-water values. Native class storage,
Framework metadata, total CPU and packet maxima are **sampled maxima**, not
allocation-exact process-heap peaks. The raw receipt retains current samples as
well as those maxima; render sampling is every 120 frames and can miss transients.

| Platform / project | Plan peak / reserved | Native requested = reserved, observed max | CPU total observed max | GPU peak / retiring peak | Packet bytes observed max |
|---|---:|---:|---:|---:|---:|
| Windows / Sandbox | 1656 / 4194304 | 1200 | 24738360 | 26279936 / 65536 | 1808 |
| Windows / ContentValidation | 1656 / 4194304 | 800 | 24803896 | 26279936 / 65536 | 1808 |
| MuMu / Sandbox | 1664 / 4194304 | 1168 | 14655992 | 13632000 / 64 | 2064 |
| MuMu / ContentValidation | 1664 / 4194304 | 1232 | 14655992 | 13632000 / 64 | 2064 |

Framework metadata observed maxima are 1270664 bytes on Windows and 1270648 on
MuMu. IO reserved peak is 1472 bytes in each case; outstanding IO peaks are 3 on
Windows and 2 on MuMu. CPU Asset peaks are respectively 2031616, 2097152, 319488,
323584 bytes in table order. CPU upload-copy peaks are 9502720 bytes on Windows
and 5246976 on MuMu. Two held packets are observed in every workload; no
backpressure/packet-budget bypass is used.

The native requested/reserved counters describe admitted C++ class storage
(including type padding), **not malloc overhead, nested game allocations or RSS**.
The source pool separately reserves 4 MiB from the existing CPU allowance; encoded
Asset data, IO/upload storage and Framework bookkeeping retain their existing
owners. Deterministic exact/over-limit native suites cover admission transients;
this modest workload is not a stress test of every nominal cap simultaneously.

## Exact final barrier

| Platform / project | Tuples / mesh / material / texture / claims | Scopes / demands / requests | Plan / retiring bytes | Total GPU allocated |
|---|---|---|---|---:|
| Windows / Sandbox | 1 / 1 / 1 / 0 / 1 | 3 / 1 / 1 | 0 / 0 | 17039360 |
| Windows / ContentValidation | 1 / 1 / 1 / 1 / 1 | 3 / 1 / 1 | 0 / 0 | 17104896 |
| MuMu / Sandbox | 1 / 1 / 1 / 0 / 1 | 3 / 1 / 1 | 0 / 0 | 8405232 |
| MuMu / ContentValidation | 1 / 1 / 1 / 1 / 1 | 3 / 1 / 1 | 0 / 0 | 8405776 |

Total GPU includes persistent renderer/backend allocations, not only content
tuples. Reaching Unloaded alone is never used as proof of physical completion.
Final counts come from the explicit trim/drain witness and actual native fence
probes, not a mock fence or returned CPU lease. Physical hardware/OS native-window
loss and allocation-exact whole-process peaks remain outside these measurements.
