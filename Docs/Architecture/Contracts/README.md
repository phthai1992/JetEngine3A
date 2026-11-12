# Runtime contracts

Scope: maintained cross-module behavior. Owner: module maintainers. Reviewed: 2026-11-12.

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

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

The linked Feature 015 contracts are accepted successor targets for mesh/model behavior. Existing per-topic sections describe current execution until explicitly implemented. The current [mesh component source](../../../Framework/Source/GameFramework/Public/StaticMeshComponent.h) still supplies the whole-mesh baseline; target acceptance is not a claim that its new APIs exist.

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
