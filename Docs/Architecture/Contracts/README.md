# Runtime contracts

Scope: maintained cross-module behavior. Owner: module maintainers. Reviewed: 2026-11-12.

Read the owning module README and the relevant contract; historical specifications
are archived under git tag `archive/pre-streamline-filament-m6`.
Accepted [decisions](../Decisions/README.md) remain binding under [RULES.md](../RULES.md).

| Topic | Maintained home |
| --- | --- |
| Typed identity, client/apply/close authority | [Object runtime](object-runtime.md) |
| Ordered native events and committed samples | [Input](input.md) |
| View validation, extracted packets, Filament Vulkan | [Rendering](rendering.md) |
| Scoped asynchronous bytes and residency | [Assets and resources](assets-and-resources.md) |
| Envelope, semantic versions, catalogs and keys | [Cooked content](cooked-content.md) |
| Hooks, checked views, borrows and cleanup | [Gameplay lifecycle](gameplay-lifecycle.md) |
| Owned components, composition, scene and adapters | [Components](components.md) |
| Main replacement, stream admission, preload | [Level management](level-management.md) |
| Failure severity, time and numerical rejection | [Errors and numerics](errors-and-numerics.md) |

Entity/transform storage stays in the [World contract](../../../Engine/Source/Runtime/World/README.md).
The [architecture & lifecycle guide](../ARCHITECTURE.md) integrates these owners without
duplicating their public APIs. Build and authoring procedures live in [BUILD.md](../../Build/BUILD.md) and [authoring.md](../../Guides/authoring.md).

## Mesh sections and model composition (ADR-0028)

[StaticMeshComponent](../../../Framework/Source/GameFramework/Public/StaticMeshComponent.h) supports both the original single-material `PlayVisual` lane and fixed-layout `PlayMeshSectionsSettings` (`JETMESH2`/`JETCOOK3`) with per-slot overrides (`InstanceOverride > ModelNode > MeshDefault`); [PlayLevel](../../../Framework/Source/GameFramework/Public/PlayLevel.h) and [PreparedModel](../../../Framework/Source/GameFramework/Public/PreparedModel.h) expose checked prepared single-owner model composition. See [authoring.md](../../Guides/authoring.md).

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md).
