# Resource admission and memory profile

Scope: asset admission and allocator accounting for PC and Android.
Owner: Asset, rendering and Launcher maintainers. Reviewed: 2026-12-02.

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

## Component admission (ADR-0027)

[ADR-0027](../Architecture/Decisions/0027-extensible-playobject-components.md)
extends existing aggregate admission, without raising asset or Framework pools.
These aggregate ceilings are implemented on both native graphs. Actual aligned
layout and requested-byte observations are archived under git tag `archive/pre-streamline-filament-m6`;
the ceilings themselves are not measured allocation or performance claims.

| Aggregate limit | Windows / Android target |
| --- | ---: |
| PlayObject owners per World | 2048 |
| Components per World, including automatic roots | 8192 |
| Components per owner, including its root | 64 |
| Shared owner/component registered types | 128 |
| Shared owner/component/topology/teardown commands | 4096 |
| Framework metadata | 4 MiB |
| Requested native owner/component bytes, including roots | 8 MiB |
| Requested bytes per native owner/component | 64 KiB |
| Compact ComponentRecord / SceneMutationRecord maximum size | 160 B / 64 B |

Before allocation, checked arithmetic must include existing adapter/provider
metadata, owner/component arrays, fixed keys, indices/order links, scene mutations,
tagged shared commands, roots, shared diagnostics/failure serial and every aligned
bookkeeping allocation. Compact record limits alone do not prove aggregate fit.
Requested native bytes exclude nested user allocations and allocator overhead;
count ceilings do not promise every slot can hold an arbitrary 64-KiB object.

No per-component validation arena, Asset scope, command allowance or plan pool.
Retain the fixed 64-slot/64-KiB application arena, 16 populations, 64 history records,
4 MiB transform capture and one 4 MiB plan/config pool shared across at most four
preparation owners. Root wrappers borrow existing Entities; ordinary scene Entities
charge capture/settlement. Mesh components and legacy visuals share the same
64-tuple/file and two-recipe limits. Native/metadata/key reservations survive
Ending until certified reaping; packet/fence retirement retains its own charges.

Owner/component custom data shares 512 KiB/Level; each block is at most 16 KiB,
depth 8. Canonical documents cap at 1 MiB/depth 16/131072 nodes. Plan reservations
include aligned configs/descriptors/graph scratch/destructor and mutable ref maps.
Terminal reserve is R = 2*(maxObjects+maxComponents)+8+3*maxLevels with overflow
checks; creation/boundary/operation/failure serials never wrap.

Aligned sizeof/RequestedBytes guards and tiny-limit rejection controls enforce
these defaults on Windows MSVC and Android clang. If aggregate fit fails, stop for
a reviewed correction; silently lowering 8192/64 or enlarging a budget does not
satisfy this contract. Native, production and device acceptance remain separate
observations in the feature evidence; editing this profile establishes none of them.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented and verified within existing aggregate pools on both Windows MSVC x64 and Android Clang ARM64 (selected MuMu).**

All numeric tables and pool limits above are unchanged. Feature 015 stays strictly inside the existing ceilings (`<= 32` sections/slots per mesh, `<= 63` model nodes + `@root = 64` components/owner, `<= 64` retained model/layout records in the shared `4 MiB` `PlanPool`, `4 MiB` Framework metadata with `ComponentRecord = 160 B`, `StaticMeshComponent = 3616 B <= 4096 B`, `PlaySessionAdapter = 10800 B` Win / `10784 B` And, `AdapterRequestedBytes = 2960944 B` Win / `2960928 B` And, `LevelContentSession = 100600 B` Win / `100568 B` And, `8 MiB` native object pool, `FramePacketPool = 784 B` inside the `4 MiB` packet pool with `RenderSelectionId = 16 B`, `RenderContent = 48 B`, `RenderItem = 144 B`, and `PreparedModelStore` saturation peak `173056 B` / retained `49432 B` Win / `49440 B` And). Production runs bind the SHA-256 hash of this file directly.

Authority: [ADR-0028](../Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Historical feature evidence is archived under git tag `archive/pre-streamline-filament-m6`.

## Lighting, CSM shadows and environment IBL (ADR-0034, M8)

[ADR-0034](../Architecture/Decisions/0034-pbr-lighting-and-environment-pipeline.md) stays strictly inside the existing `256/128 MiB` GPU asset pool, `8/4 MiB/frame` upload allowance, and `64/16 MiB` single-cooked-payload ceilings above (via multi-frame upload scheduling and per-profile `.jetenv` cooking):

| Limit | Windows (`DesktopDefault`) | Android (`MobileDefault`) | Notes |
| --- | ---: | ---: | --- |
| Resident environments per content scope (`kMaxEnvironments`) | 16 | 16 | Claims retained until scope close; GPU bytes accounted inside the `256/128 MiB` asset pool |
| Cooked `.jetenv` payload (IBL `128` + Skybox `1024`/`512`) | `<= 64 MiB` (`~24.5 MiB` typical) | `<= 16 MiB` (`~6.5 MiB` typical) | Enforced by `EnvCooker` (`-Profile Desktop\|Mobile`) and asset admission |
| Active directional CSM light | 1 (`3×2048`, `<= 60 m`) | 1 (`2×1024`, `<= 45 m`) | `shadowDistance` clamped to profile max; transient RT outside asset pool (destroyed on light removal / level close / epoch reset) |
| Active punctual lights (Point + Spot) | 32 (`maxSpotLightShadows = 0`) | 16 (`maxSpotLightShadows = 0`) | Deterministic selection + profile clamp in `FilamentSceneSync` |
| Active `SkyLight` | 1 | 1 | Deterministic pick `(priority desc, objectId asc)` |

Transient CSM shadow-map render targets are Filament frame-rendering attachments outside the `256/128 MiB` asset-specific GPU pool (same category as frame buffers above) and are released immediately when the directional light is removed, the level closes, or `deviceEpoch` resets.
