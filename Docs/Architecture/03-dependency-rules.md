# Dependency rules

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-20.

Status: maintained under [Constitution 5.0.0](../../.specify/memory/constitution.md) and the [accepted decisions](Decisions/README.md).

## Compile direction

`Project -> Framework -> Engine` governs product boundaries. Runtime cannot depend
on Programs or tests; production targets cannot include test support. Public
headers never include another module's Private tree. The authored
[module catalog](../../Scripts/Build/JetEngineModules.psd1) declares **currently compiled** edges (pre-M2..M6 transitional).

Layers depend downward. `EngineRuntime` L4 -> `World` L5 is the sanctioned owner edge;
`World -> EngineRuntime` is forbidden. `World -> RenderCore` pushes extracted values
downward; `RenderCore`/`Renderer` cannot depend on `World`, `Framework` or Projects.
Currently in source: `ForgeBackend -> GraphicsRHI`, `Asset -> Core`, `AssetCooker -> Asset/Core`,
`RenderCore -> Asset/GraphicsRHI`, and `EngineRuntime -> Asset` retain their direction;
`ObjectRuntime` depends only on `Core`/standard library, with no math capability.

Under accepted **target contracts (`ADR-0029`–`ADR-0032`, Constitution 5.0.0, M2–M6)**:
- `Core` L1 has zero external dependencies (pure C++17/20 STL-only, removing `FoundationMath` at M2.1);
- `Platform` L1 depends ONLY on `Core` and `Application` (zero L3 `Asset`, graphics, or gameplay edges; L4 `Launcher` bridges `PlatformPackagedBytes` to `Asset::IAssetByteSource`);
- `RenderBackend` L3 (`Core` only) replaces `GraphicsRHI`; `FilamentBackend` L3 (`Core`, `RenderBackend`) replaces `ForgeBackend`; `RenderCore`, `Renderer`, `EngineRuntime`, and `TestSupport` replace `GraphicsRHI` with `RenderBackend`.

Call direction can point upward through lower-owned contracts: currently The Forge invokes
the private host (target M3/M6.1: `Platform` invokes `Launcher` `IPlatformAppHooks`), Runtime invokes `IGameInstance`, and `Framework` implements native
application/provider seats. No reverse compile dependency follows from callbacks.
Framework's ordinary authoring headers keep native integration roots out; Host
headers/private adapters deliberately consume public native contracts.

## Foundation containment

**Current implemented transitional state (until M2.1/M6.2)** vs **Accepted Constitution 5.0.0 target:**
Currently in source, only `ForgeBackend/Private` translates graphics implementation headers, and `Launcher/Private/FoundationHost` adapts `IApp`/entry/lifecycle/native input and reads packaged cooked bytes through public `Common_3/Utilities/Interfaces/IFileSystem.h` (owning no identity/cook/residency policy and writing no source content; native mounts, callbacks and file objects stay private). Until M2.1 completes, the exact `Engine/Source/Runtime/Core/Public/Math.h` gateway temporarily includes only `Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and `Transform`. Graphics, renderer, resource, command, swapchain, window, Android-native and application-host types remain forbidden from general public contracts. This is a temporary transitional alias-only exception, not a directory-wide Forge allowance.

Under accepted **Constitution 5.0.0** (enforced progressively M2–M6 and locked at M6.3):
- Only `Engine/Source/Runtime/FilamentBackend/Private/**` may include `<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, or `<vulkan/...>` headers and link `DerivedData` Filament libs (`ADR-0031`, `ADR-0032`).
- Only `Engine/Source/Runtime/Platform/Private/**` may include Win32 or Android NDK headers (`ADR-0029`).
- No Filament, Vulkan, Win32, Android NDK, or Forge type/header may enter any `Public/` header or general contract; The Forge, `Common_3/**`, `FoundationMath`, `GraphicsRHI`, `ForgeBackend`, and `FoundationHost` retire completely by M6.2/M6.3.

Currently Android builds still use the pinned upstream `ForgeBaseActivity` transitional entry; under accepted target `ADR-0029` (M3/M6.1), Android switches to `android.app.NativeActivity` loading `libJetEngine.so` (removing `ForgeBaseActivity.java` and `libForgeGame.so`). No JetEngine Java/Kotlin game owner or replacement loop is allowed. Windows generation and builds must not probe/import Android tool configuration. Native types stay in approved private adaptation.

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

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented without adding any dependency exception or reverse edge.**

The writable selection facade is `EngineRuntime`-owned and implemented by its private downward adapter; `Renderer` does not include higher layers. `IPlayLevelContentSession` / semantic model preparation remains `GameFramework`-owned and `SceneFramework`-implemented. Ordinary public headers expose no native renderer or provider pointers.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Scoped compliance: [governance](../../specs/015-mesh-model-composition/evidence/governance.md) and [traceability](../../specs/015-mesh-model-composition/evidence/traceability.md).
