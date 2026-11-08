# Runtime contracts

Scope: maintained cross-module behavior. Owner: module maintainers. Reviewed: 2026-11-07.

Read the owning module README and the relevant contract; historical specifications
are evidence and rationale, available through the [history register](../../../specs/README.md).
Accepted [decisions](../Decisions/README.md) remain binding under the constitution.

| Topic | Maintained home |
| --- | --- |
| Typed identity, client/apply/close authority | [Object runtime](object-runtime.md) |
| Ordered native events and committed samples | [Input](input.md) |
| View validation, extracted packets, reverse-Z | [Rendering](rendering.md) |
| Scoped asynchronous bytes and residency | [Assets and resources](assets-and-resources.md) |
| Envelope, semantic versions, catalogs and keys | [Cooked content](cooked-content.md) |
| Hooks, checked views, borrows and cleanup | [Gameplay lifecycle](gameplay-lifecycle.md) |
| Owned components, composition, scene and adapters | [Components](components.md) |
| Main replacement, stream admission, preload | [Level management](level-management.md) |
| Failure severity, time and numerical rejection | [Errors and numerics](errors-and-numerics.md) |

Entity/transform storage stays in the [World contract](../../../Engine/Source/Runtime/World/README.md).
The [lifecycle](../04-runtime-lifecycle.md) integrates these owners without
duplicating their public APIs. Build and authoring procedures live in guides.
