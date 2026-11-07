# Resource admission and memory profile

Scope: asset admission and allocator accounting for PC and Android.
Owner: Asset, rendering and Launcher maintainers. Reviewed: 2026-11-07.

These engineering defaults cap the two sample consumers. They do not claim achieved
performance or universal device capacity. Hardware selection and available headroom
must be recorded separately from resource-limit verification.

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

Evidence records the selected profile identifier and actual byte hash alongside
hardware/capability observations. Both projects' cooked payloads must fit the
selected profile. Changing limits requires a reviewed revision and new evidence;
old receipts keep their original hashes and acceptance scope. Report current,
peak, reserved, resident and retiring counters separately. Performance tuning
never retroactively excuses exceeding an admission cap.

Device runtime, frame buffers, executable and other OS memory are outside this asset-specific pool and must be reported separately. Hardware selection checks available device headroom before acceptance; the profile can be lowered for the selected device while keeping all sample scenarios valid. No lower-capacity device is declared supported solely because APK installation succeeds.
