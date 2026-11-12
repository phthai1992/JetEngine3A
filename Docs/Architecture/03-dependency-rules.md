# Dependency rules

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-12.

Status: maintained under the [accepted decisions](Decisions/README.md).

## Compile direction

`Project -> Framework -> Engine` governs product boundaries. Runtime cannot depend
on Programs or tests; production targets cannot include test support. Public
headers never include another module's Private tree. The authored
[module catalog](../../Scripts/Build/JetEngineModules.psd1) declares real edges.

Layers depend downward. EngineRuntime L4 -> World L5 is the sanctioned owner edge;
World -> EngineRuntime is forbidden. World -> RenderCore pushes extracted values
downward; RenderCore/Renderer cannot depend on World, Framework or Projects.
ForgeBackend -> GraphicsRHI, Asset -> Core, AssetCooker -> Asset/Core,
RenderCore -> Asset/GraphicsRHI and EngineRuntime -> Asset retain their direction.
ObjectRuntime depends only on Core/standard library, with no math capability.

Call direction can point upward through lower-owned contracts: The Forge invokes
the private host, Runtime invokes IGameInstance, and Framework implements native
application/provider seats. No reverse compile dependency follows from callbacks.
Framework's ordinary authoring headers keep native integration roots out; Host
headers/private adapters deliberately consume public native contracts.

## Foundation containment

Only ForgeBackend/Private may translate graphics implementation headers.
Launcher/Private/FoundationHost may adapt IApp/entry/lifecycle/native input and
read packaged cooked bytes through public
`Common_3/Utilities/Interfaces/IFileSystem.h`. It owns no identity/cook/residency
policy and writes no source content. Native mounts, callbacks and file objects stay
private. No public non-math native type exception exists.

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.

Android uses the pinned upstream Activity and native entry. No JetEngine Java/Kotlin
game owner or replacement loop is allowed. Windows generation must not probe/import
Android tool configuration. Native types stay in approved private adaptation.

## Data and ownership crossing boundaries

Prefer immutable descriptors, snapshots, command queues, generation-checked value
IDs and narrow lower-owned interfaces. Entity reads copy out; entities never become
Objects. ObjectId/EntityId/WorldId convey no lifetime. Single owners use Core::Owned;
borrowed pointers require an explicit call/frame/outlives boundary. Undocumented raw
ownership is a review blocker. No RC/shared/weak pointer policy is introduced.

Application sources outlive every supported checked view. Close clears provider
pointers before generation reuse. Only owner capabilities apply/release; client
requests cannot recover authority. Worker captures own data and return to owner
apply. Renderer receives no World/Level pointer or gameplay graph. GPU retirement
depends on actual pins/fences rather than simulation lifetime.

## Enforcement and changes

Foundation, vocabulary, dependency and public-header checks inspect the complete
catalog/source independently of context search exclusions. See [validation](../Validation/README.md).
New edges, persistent formats or lifecycle ownership require an accepted
superseding ADR before implementation. A private refactor preserving contracts
does not require an artificial architecture decision.

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

No dependency exception is added. The writable selection facade is EngineRuntime-owned and implemented by its private downward adapter; Renderer does not include the higher layer. The semantic model provider remains GameFramework-owned and SceneFramework-implemented. Ordinary headers expose no native renderer or provider pointer.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
