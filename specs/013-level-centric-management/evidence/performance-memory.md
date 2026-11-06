# Final timing and memory observations

BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`. Data comes from the four final real application workloads; each has 120 mixed cycles.

| Platform | Project | Interval | Samples | Min / median / p95 / max (microseconds) |
|---|---|---|---:|---|
| Windows | Sandbox | StartupMicroseconds | 12 | 2721 / 3083 / 12549 / 287729 |
| Windows | Sandbox | PreflightMicroseconds | 134 | 1290 / 1642 / 2505 / 287104 |
| Windows | Sandbox | CloseMicroseconds | 11 | 156 / 184 / 391 / 404 |
| Windows | Sandbox | PostPreparedMicroseconds | 134 | 35 / 173 / 409 / 625 |
| Windows | Sandbox | UnloadMicroseconds | 123 | 1036 / 1445 / 1773 / 16788 |
| Windows | ContentValidation | StartupMicroseconds | 12 | 2722 / 3882 / 9352 / 284175 |
| Windows | ContentValidation | PreflightMicroseconds | 134 | 1242 / 2141 / 3121 / 283520 |
| Windows | ContentValidation | CloseMicroseconds | 11 | 142 / 226 / 378 / 727 |
| Windows | ContentValidation | PostPreparedMicroseconds | 134 | 31 / 235 / 463 / 781 |
| Windows | ContentValidation | UnloadMicroseconds | 123 | 946 / 1661 / 2218 / 2837 |
| MuMu | Sandbox | StartupMicroseconds | 12 | 21223 / 24720 / 46529 / 396581 |
| MuMu | Sandbox | PreflightMicroseconds | 134 | 3583 / 5475 / 10144 / 380354 |
| MuMu | Sandbox | CloseMicroseconds | 11 | 5003 / 6127 / 7514 / 28956 |
| MuMu | Sandbox | PostPreparedMicroseconds | 134 | 1548 / 4452 / 10596 / 16227 |
| MuMu | Sandbox | UnloadMicroseconds | 123 | 4678 / 5555 / 7294 / 18920 |
| MuMu | ContentValidation | StartupMicroseconds | 12 | 20552 / 23565 / 34699 / 353828 |
| MuMu | ContentValidation | PreflightMicroseconds | 134 | 3674 / 5462 / 9272 / 337968 |
| MuMu | ContentValidation | CloseMicroseconds | 11 | 5077 / 5743 / 6384 / 6954 |
| MuMu | ContentValidation | PostPreparedMicroseconds | 134 | 1497 / 4258 / 10276 / 15860 |
| MuMu | ContentValidation | UnloadMicroseconds | 123 | 4370 / 5380 / 7962 / 62018 |

StartupMicroseconds includes the initial startup and later main opens. Accepted/prepared/old-closed/outcome are monotonic owner-thread wall-time checkpoints. Close measures certified logical/member/CPU drain, not eventual independent GPU retirement. PostPrepared is activation/settlement/plan release after old close when that checkpoint exists, otherwise after prepared; it is not pure constructor CPU time. Unload includes its acknowledged transition/release. Percentiles describe these observed requests, not general latency guarantees.

| Platform | Project | Counter | Observed maximum | Semantics |
|---|---|---|---:|---|
| Windows | Sandbox | planCurrent | 0 | Maximum of native emitted samples |
| Windows | Sandbox | planPeak | 1864 | Exact source-pool high-water counter |
| Windows | Sandbox | planReserved | 4194304 | Fixed source reservation |
| Windows | Sandbox | nativeRequested | 1232 | Maximum of native emitted samples |
| Windows | Sandbox | nativeReserved | 1232 | Maximum of native emitted samples |
| Windows | Sandbox | frameworkMetadata | 1272328 | Maximum of native emitted samples |
| Windows | Sandbox | retainedOwners | 0 | Maximum of native emitted samples |
| Windows | Sandbox | heldPackets | 2 | Maximum of native emitted samples |
| Windows | Sandbox | cpuAllocated | 24738360 | Maximum of native emitted samples |
| Windows | Sandbox | gpuAllocated | 17694720 | Maximum of native emitted samples |
| Windows | Sandbox | gpuResident | 17694720 | Maximum of native emitted samples |
| Windows | Sandbox | gpuUploading | 131072 | Maximum of native emitted samples |
| Windows | Sandbox | gpuRetiring | 0 | Maximum of native emitted samples |
| Windows | Sandbox | gpuPeak | 26279936 | Exact named service high-water counter |
| Windows | Sandbox | cpuAssetPeak | 2031616 | Exact named service high-water counter |
| Windows | Sandbox | cpuIoPeak | 1344 | Exact named service high-water counter |
| Windows | Sandbox | cpuUploadPeak | 9502720 | Exact named service high-water counter |
| Windows | Sandbox | gpuRetiringPeak | 65536 | Exact named service high-water counter |
| Windows | Sandbox | ioPending | 1 | Maximum of native emitted samples |
| Windows | Sandbox | ioPeak | 3 | Exact named service high-water counter |
| Windows | Sandbox | assetPending | 1 | Maximum of native emitted samples |
| Windows | Sandbox | demands | 7 | Maximum of native emitted samples |
| Windows | Sandbox | uploadFrame | 520 | Maximum of native emitted samples |
| Windows | Sandbox | pendingUploads | 2 | Maximum of native emitted samples |
| Windows | Sandbox | submitted | 1023 | Maximum of native emitted samples |
| Windows | Sandbox | completed | 1022 | Maximum of native emitted samples |
| Windows | Sandbox | packetStorageBytes | 2064 | Maximum emitted packet-ring storage counter |
| Windows | ContentValidation | planCurrent | 0 | Maximum of native emitted samples |
| Windows | ContentValidation | planPeak | 1880 | Exact source-pool high-water counter |
| Windows | ContentValidation | planReserved | 4194304 | Fixed source reservation |
| Windows | ContentValidation | nativeRequested | 1264 | Maximum of native emitted samples |
| Windows | ContentValidation | nativeReserved | 1264 | Maximum of native emitted samples |
| Windows | ContentValidation | frameworkMetadata | 1272328 | Maximum of native emitted samples |
| Windows | ContentValidation | retainedOwners | 0 | Maximum of native emitted samples |
| Windows | ContentValidation | heldPackets | 2 | Maximum of native emitted samples |
| Windows | ContentValidation | cpuAllocated | 24803896 | Maximum of native emitted samples |
| Windows | ContentValidation | gpuAllocated | 17629184 | Maximum of native emitted samples |
| Windows | ContentValidation | gpuResident | 17629184 | Maximum of native emitted samples |
| Windows | ContentValidation | gpuUploading | 65536 | Maximum of native emitted samples |
| Windows | ContentValidation | gpuRetiring | 0 | Maximum of native emitted samples |
| Windows | ContentValidation | gpuPeak | 26279936 | Exact named service high-water counter |
| Windows | ContentValidation | cpuAssetPeak | 2097152 | Exact named service high-water counter |
| Windows | ContentValidation | cpuIoPeak | 1408 | Exact named service high-water counter |
| Windows | ContentValidation | cpuUploadPeak | 9502720 | Exact named service high-water counter |
| Windows | ContentValidation | gpuRetiringPeak | 65536 | Exact named service high-water counter |
| Windows | ContentValidation | ioPending | 1 | Maximum of native emitted samples |
| Windows | ContentValidation | ioPeak | 3 | Exact named service high-water counter |
| Windows | ContentValidation | assetPending | 1 | Maximum of native emitted samples |
| Windows | ContentValidation | demands | 7 | Maximum of native emitted samples |
| Windows | ContentValidation | uploadFrame | 512 | Maximum of native emitted samples |
| Windows | ContentValidation | pendingUploads | 1 | Maximum of native emitted samples |
| Windows | ContentValidation | submitted | 1144 | Maximum of native emitted samples |
| Windows | ContentValidation | completed | 1143 | Maximum of native emitted samples |
| Windows | ContentValidation | packetStorageBytes | 2064 | Maximum emitted packet-ring storage counter |
| MuMu | Sandbox | planCurrent | 0 | Maximum of native emitted samples |
| MuMu | Sandbox | planPeak | 1872 | Exact source-pool high-water counter |
| MuMu | Sandbox | planReserved | 4194304 | Fixed source reservation |
| MuMu | Sandbox | nativeRequested | 1200 | Maximum of native emitted samples |
| MuMu | Sandbox | nativeReserved | 1200 | Maximum of native emitted samples |
| MuMu | Sandbox | frameworkMetadata | 1272312 | Maximum of native emitted samples |
| MuMu | Sandbox | retainedOwners | 0 | Maximum of native emitted samples |
| MuMu | Sandbox | heldPackets | 2 | Maximum of native emitted samples |
| MuMu | Sandbox | cpuAllocated | 14655992 | Maximum of native emitted samples |
| MuMu | Sandbox | gpuAllocated | 8439904 | Maximum of native emitted samples |
| MuMu | Sandbox | gpuResident | 8439904 | Maximum of native emitted samples |
| MuMu | Sandbox | gpuUploading | 512 | Maximum of native emitted samples |
| MuMu | Sandbox | gpuRetiring | 0 | Maximum of native emitted samples |
| MuMu | Sandbox | gpuPeak | 13632000 | Exact named service high-water counter |
| MuMu | Sandbox | cpuAssetPeak | 319488 | Exact named service high-water counter |
| MuMu | Sandbox | cpuIoPeak | 896 | Exact named service high-water counter |
| MuMu | Sandbox | cpuUploadPeak | 5246976 | Exact named service high-water counter |
| MuMu | Sandbox | gpuRetiringPeak | 64 | Exact named service high-water counter |
| MuMu | Sandbox | ioPending | 1 | Maximum of native emitted samples |
| MuMu | Sandbox | ioPeak | 2 | Exact named service high-water counter |
| MuMu | Sandbox | assetPending | 1 | Maximum of native emitted samples |
| MuMu | Sandbox | demands | 7 | Maximum of native emitted samples |
| MuMu | Sandbox | uploadFrame | 0 | Maximum of native emitted samples |
| MuMu | Sandbox | pendingUploads | 1 | Maximum of native emitted samples |
| MuMu | Sandbox | submitted | 902 | Maximum of native emitted samples |
| MuMu | Sandbox | completed | 901 | Maximum of native emitted samples |
| MuMu | Sandbox | packetStorageBytes | 2064 | Maximum emitted packet-ring storage counter |
| MuMu | ContentValidation | planCurrent | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | planPeak | 1888 | Exact source-pool high-water counter |
| MuMu | ContentValidation | planReserved | 4194304 | Fixed source reservation |
| MuMu | ContentValidation | nativeRequested | 1264 | Maximum of native emitted samples |
| MuMu | ContentValidation | nativeReserved | 1264 | Maximum of native emitted samples |
| MuMu | ContentValidation | frameworkMetadata | 1272312 | Maximum of native emitted samples |
| MuMu | ContentValidation | retainedOwners | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | heldPackets | 2 | Maximum of native emitted samples |
| MuMu | ContentValidation | cpuAllocated | 14660088 | Maximum of native emitted samples |
| MuMu | ContentValidation | gpuAllocated | 8440480 | Maximum of native emitted samples |
| MuMu | ContentValidation | gpuResident | 8440480 | Maximum of native emitted samples |
| MuMu | ContentValidation | gpuUploading | 512 | Maximum of native emitted samples |
| MuMu | ContentValidation | gpuRetiring | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | gpuPeak | 13632000 | Exact named service high-water counter |
| MuMu | ContentValidation | cpuAssetPeak | 323584 | Exact named service high-water counter |
| MuMu | ContentValidation | cpuIoPeak | 1152 | Exact named service high-water counter |
| MuMu | ContentValidation | cpuUploadPeak | 5246976 | Exact named service high-water counter |
| MuMu | ContentValidation | gpuRetiringPeak | 64 | Exact named service high-water counter |
| MuMu | ContentValidation | ioPending | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | ioPeak | 2 | Exact named service high-water counter |
| MuMu | ContentValidation | assetPending | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | demands | 7 | Maximum of native emitted samples |
| MuMu | ContentValidation | uploadFrame | 0 | Maximum of native emitted samples |
| MuMu | ContentValidation | pendingUploads | 1 | Maximum of native emitted samples |
| MuMu | ContentValidation | submitted | 903 | Maximum of native emitted samples |
| MuMu | ContentValidation | completed | 902 | Maximum of native emitted samples |
| MuMu | ContentValidation | packetStorageBytes | 2064 | Maximum emitted packet-ring storage counter |

Native requested/reserved are logical admitted object bytes reported by GameFramework; they are not total allocator/process usage. Framework metadata is the accounted reservation. Plan/configuration is uniquely source-owned within the existing four-owner/4 MiB pool. Named service Peak counters are exact high-water counters for their category/lifetime; maxima of other fields are sampled and can miss between-sample peaks. CPU/GPU state counters can overlap their aggregate allocations and must not be added together. Packet bytes are the emitted ring storage counter.

The cycle memory samples occur after transient plans settle, so their sampled planCurrent/retainedOwners maxima are zero. The separately assessed real preload interval retains 920 bytes for Sandbox and 936 for ContentValidation on Windows, without increasing native population requests (800/816 bytes respectively). Those explicit Loaded observations and the source-pool high-water counters establish transient preparation; a sampled zero does not mean preparation used no memory.

Final trim retains only the final main definition and expected visual resource set, with zero plan/retiring bytes; exact per-project sets are in production receipts. No source/native/metadata/CPU/GPU/IO/upload/packet limit changed. There is no total-process heap, hitch/FPS, thermal or physical-device guarantee.

Raw source-bound arrays, native counter semantics and CSV tables are archived in `Saved/V013/p9/measurements/`; [final reconciliation](traceability.md) now binds their current report/CSV hashes after quickstart execution.
