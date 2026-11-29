# Assets and resource lifetime

Scope: L3 bytes/residency and L4 demand sequencing. Owner: Asset/RenderCore/Launcher/EngineRuntime.
Reviewed: 2026-11-12. Authority: ADR-0015, 0016, 0021, 0022 and 0025 in the [index](../Decisions/README.md).

AssetId names content independently of CPU/GPU residency. ContentKey identifies
the cooked recipe; digest verifies actual bytes. Asset owns generic catalog and
envelope validation, requests, scoped claims and captured preparation. It does not
interpret gameplay documents or include Framework. Host injects the Asset-owned
byte-source contract; Runtime never depends on Programs.

The private `Launcher` `CookedByteSourceAdapter` wraps `Platform::PlatformByteReadWorker`
(`Win32` `CreateFileW`/`ReadFile` and Android `AAssetManager`) for read-only packaged cooked bytes.
One bounded host worker owns request-local streams. Workers prepare owned captured
values, never World pointers. Owner-thread completions occur after transition and
before Tick. Services initialize before game OnInit; scope close precedes World
release. Cancel/drain service work before host worker teardown/join.

Reserve actual aligned allocation/chunk capacity before admission. Coalesced
demands share one request allocation; scopes cannot evade caps through duplication.
Arithmetic and parsed counts are overflow-checked before allocation. Failure to
reserve yields CapacityExceeded without partial admission. Retry/cancel is explicit;
no unbounded hidden queue or automatic content retry is provided.

Closing suppresses delivery but retains buffer charges until cancellation is
acknowledged. CPU/GPU pools, retiring subsets and per-frame uploads obey the
[maintained resource profile](../../Validation/resource-budgets.md). Retiring bytes
are already part of GPU totals. Asset budgets exclude framebuffers, executable,
OS/process memory and nested game allocations, which require separate reporting.

Per-Level scopes share lower requests and resources. RenderCore retains explicit
generation-qualified claims/pins; real packets/fences may outlive Level/World
logical close. A reusable cache slot needs certified CPU/claim/preparation/packet/
fence drain; historical tuple count is not a lifetime quota. Exact trim preserves
live/pinned resources and reports bounded copied statistics.

AssetSessionService sequences demand scopes; SceneFramework retains configuration
and technical dependency demands in one source-owned pool. Package closure can
include manual targets that are not resident demands. See [cooked content](cooked-content.md),
[Level management](level-management.md) and the [Asset module](../../../Engine/Source/Runtime/Asset/README.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in Asset, AssetSessionService, and RenderCore (`MeshSections`, `ProjectContent`, `GpuContentStore`).**

Generic envelope/catalog support adds `JETCOOK3` sectioned meshes ([MeshSections](../../../Engine/Source/Runtime/Asset/Public/MeshSections.h)) and `ModelDocument` `kind = 6` without gameplay semantics inside `Asset`. [RenderContent](../../../Engine/Source/Runtime/RenderCore/Public/RenderContent.h) and [GpuContentStore](../../../Engine/Source/Runtime/RenderCore/Public/GpuContentStore.h) distinguish `64` desired logical selection choices from `64` resident selection entries and independent claim/pin caps. Hidden choices may outlive GPU eviction; generation-qualified sharing, cancellation acknowledgement, and fence-driven retirement remain mandatory.

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md) and [layout accounting](../../../specs/015-mesh-model-composition/evidence/layout-accounting.md).
