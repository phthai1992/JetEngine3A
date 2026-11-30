# Asset

Scope: implemented module contract. Owner: Asset. Reviewed: 2026-11-12.

Asset remains Core-only. AssetId/key/digest differ from residency. Scope close
suppresses delivery while IO/captured preparation stays charged until acknowledgement.

Capture owns encoded bytes and copied validation/dependency metadata in charged native
pages; Prepare sees no live service/World pointer. Owner apply checks
domain/session/token, then rebases validated results. Fence before Drain/Shutdown;
sequential Pump remains compatible.

JETCOOK1 kinds 1-3 coexist with JETCOOK2 kinds 4/5. Generic envelopes/counts/DEPS are
validated here; semantic schemas/codecs remain above Asset. Counted catalogs are
borrowed immutable views up to `kMaxProjectCatalogAssets` (`16,384` files, [ADR-0033](../../../../Docs/Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md)) and two shader recipes supplied by composition.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/assets-and-resources.md).

## Module ownership

Asset owns cooked validation, scoped CPU demand and privately captured preparation; workers perform no IO or gameplay callbacks.

## Module contract

The owning [contract source](Public/AssetSessionService.h) defines the callable surface and lifetime.

## Module errors

DataInvalid, IoFailure, Cancelled and CapacityExceeded are distinct. Owner-thread apply checks domain/token and suppresses a closed scope until cancellation acknowledgement.

## Module compatibility

Cooked schema v1 and AssetId/ContentKey encoding stay unchanged. Capture copies
bytes/metadata into charged native pages; every captured work must be fenced/applied
before service teardown. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## Accepted component content target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
keeps component codecs/Level-v3 semantics in SceneFramework. JETCOOK2 generic
envelopes/DEPS and JETCOOK1 technical payloads retain their boundaries. Components
share current scopes/demands/pools, with no per-component Asset scope or pointer.
Logical removal never frees bytes/pins before acknowledgement/fence completion.
V3 consumer evidence remains future work; existing evidence keeps its meaning.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in [MeshSections](Public/MeshSections.h), [CookedPayload](Public/CookedPayload.h), [ProjectContent](Public/ProjectContent.h), and `AssetSessionService`.**

Adds generic envelope/catalog support for `JETCOOK3` sectioned meshes and `ModelDocument` (`kind = 6`) while keeping model/Level semantics inside `SceneFramework` and keeping `Asset` Core-only. Sequential/captured-worker demand coalescing, deferred corrupt payload rejection prior to upload, and shared charge accounting remain enforced.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Historical feature evidence is archived under git tag `archive/pre-streamline-filament-m6`.
