# P1 admission and memory profile

Status: concrete engineering defaults for the two sample consumers, authorized as the follow-up resolution of analysis A1. These are resource limits, not claims of achieved performance or universal AAA device capacity. T002 records the selected reference devices/profile before T062/T067/T069. Full FPS/thermal tuning stays in T085.

| Limit | PC initial profile | Android initial profile |
|---|---:|---:|
| Outstanding host IO requests, including queued/read/completion-awaiting-delivery | 128 | 64 |
| Aggregate reserved IO chunk bytes | 8 MiB | 4 MiB |
| Maximum one read chunk | 1 MiB | 1 MiB |
| Maximum one cooked payload | 64 MiB | 16 MiB |
| CPU asset allocation pool, including encoded/decoded/staging and queued completion buffers | 256 MiB | 96 MiB |
| GPU asset allocation pool, including uploading, resident and retiring allocations | 256 MiB | 128 MiB |
| Retiring subset of that GPU pool | 64 MiB | 32 MiB |
| Newly admitted upload bytes per rendered frame | 8 MiB | 4 MiB |

One host read worker uses request-local streams. Chunks and decoded allocations reserve their pools before allocation/queue admission; completion queues do not create a second unaccounted allocation pool. Budgets are caps on actual allocator/native reserved allocation bytes, including alignment, rather than just payload sizes. Counter arithmetic is overflow-checked. Retiring bytes are a subset of the GPU pool and must not be double-counted in total usage.

No scope may bypass the caps by opening duplicate requests. Coalesced demands reference one request allocation; demand/metadata count has a separate initial cap of 1024 per session on both profiles. Demand IDs remain generation checked. Manifest/header table/count limits are derived from remaining declared payload bytes and profile allocations before allocating arrays.

If a request cannot reserve capacity, return typed CapacityExceeded without partial admission. A chunk larger than the per-frame upload allowance is split; a resource larger than the total selected pool fails before upload. At retiring pressure, poll actual fence completion and stop new upload admission; never force a steady-state whole-device WaitIdle, free an in-use allocation or silently drop scene items. Accepted pending work remains bounded; callers explicitly retry or cancel rather than an unbounded hidden retry queue.

Cancellation releases buffers only after the worker acknowledges that it no longer reads/writes them. Closed demand scopes suppress delivery but do not make an in-flight buffer free early. Session shutdown cancels/awaits its requests; final host teardown joins the worker.

## Admission tests and evidence

Use tiny injected limits in deterministic tests to exhaust each independent cap on PC/native ARM64. Assert exact failure code, no partial admission, no counter wrap, correct release after cancellation/fence completion, eventual resume when capacity becomes available, and unchanged scene population. A pinned frame can legitimately retain memory; the policy must apply backpressure, not violate that pin.

T002 stores a profile identifier/hash with selected hardware and capability observations in validation evidence. Both projects' cooked sample payloads must fit the selected profile; changing defaults requires a reviewed profile revision with rationale, not a false Passed result. T078 reports current/peak/reserved/resident/retiring values. T079/T080 and the P1 checkpoint verify profile-bound evidence; T085 may tune performance targets without retroactively excusing an exceeded P1 cap.

Device runtime, frame buffers, executable and other OS memory are outside this asset-specific pool and must be reported separately. T002 checks available device headroom before acceptance; the profile can be lowered for the selected device while keeping all sample scenarios valid. No lower-capacity device is declared supported solely because APK installation succeeds.
