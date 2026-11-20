# Module map

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-20.

Status: maintained under [Constitution 5.0.0](../../.specify/memory/constitution.md) and the [accepted decisions](Decisions/README.md).

The [authored catalog](../../Scripts/Build/JetEngineModules.psd1) owns **currently compiled** graph
metadata (pre-M2..M6 transitional state). Both generators and validators resolve it; generated views are disposable.
The [layer table](09-runtime-layers.md) maps responsibility separately from folder.

### Implemented catalog modules (current source state)

| Owner/contract | State | Public dependencies | Private dependencies |
| --- | --- | --- | --- |
| [SceneFramework](../../Framework/Source/SceneFramework/README.md) | implemented | Core, Asset, GameFramework | World, EngineRuntime, RenderCore |
| [WorldLevelTool](../../Framework/Source/Programs/WorldLevelTool/README.md) | implemented | none | SceneFramework, Asset, Core |
| [GameFramework](../../Framework/Source/GameFramework/README.md) | implemented | Core, Application, ObjectRuntime, Asset | World, RenderCore, EngineRuntime |
| [AssetCooker](../../Engine/Source/Programs/AssetCooker/README.md) | implemented | none | Asset, Core |
| [Core](../../Engine/Source/Runtime/Core/README.md) | implemented | none | none |
| [Application](../../Engine/Source/Runtime/Application/README.md) | header-only | Core | none |
| [ObjectRuntime](../../Engine/Source/Runtime/ObjectRuntime/README.md) | implemented | Core | none |
| [GraphicsRHI](../../Engine/Source/Runtime/GraphicsRHI/README.md) | implemented (retires M6.2) | Core | none |
| [RenderCore](../../Engine/Source/Runtime/RenderCore/README.md) | implemented | Core, Asset, GraphicsRHI | none |
| [World](../../Engine/Source/Runtime/World/README.md) | implemented | Core, Application, RenderCore | none |
| [Renderer](../../Engine/Source/Runtime/Renderer/README.md) | implemented | Core, GraphicsRHI, RenderCore | none |
| [ForgeBackend](../../Engine/Source/Runtime/ForgeBackend/README.md) | implemented (retires M6.2) | Core, GraphicsRHI | none |
| [EngineRuntime](../../Engine/Source/Runtime/EngineRuntime/README.md) | implemented | Core, Application, ObjectRuntime, World, GraphicsRHI, RenderCore, Renderer, Asset | none |
| [Sandbox](../../Projects/Sandbox/README.md) | implemented | Core, Application, ObjectRuntime, World, EngineRuntime, Asset, GameFramework | SceneFramework, RenderCore |
| [Launcher](../../Engine/Source/Programs/Launcher/README.md) | implemented | Core, Application, ObjectRuntime, World, GraphicsRHI, EngineRuntime, ForgeBackend, Sandbox, Asset, ContentValidation | none |
| [TestSupport](../../Engine/Tests/README.md) | test-only | Core, Application, ObjectRuntime, World, GraphicsRHI, EngineRuntime, Asset | none |
| [Asset](../../Engine/Source/Runtime/Asset/README.md) | implemented | Core | none |
| [ContentValidation](../../Projects/ContentValidation/README.md) | implemented | Core, Application, ObjectRuntime, World, EngineRuntime, Asset, GameFramework | SceneFramework, RenderCore |

### Accepted target modules and post-M6 edges (`ADR-0029`–`ADR-0032`, pending implementation)

| Owner/contract | State | Public target dependencies | Private target dependencies |
| --- | --- | --- | --- |
| [Platform](../../Engine/Source/Runtime/Platform/README.md) | accepted target (M3; pending implementation) | Core, Application | none (Win32/NDK OS libs in `Private/**`) |
| [RenderBackend](../../Engine/Source/Runtime/RenderBackend/README.md) | accepted target (M5.1; replaces `GraphicsRHI`) | Core | none |
| [FilamentBackend](../../Engine/Source/Runtime/FilamentBackend/README.md) | accepted target (M5.3; replaces `ForgeBackend`) | Core, RenderBackend | none (Filament/Vulkan in `Private/**`) |

Across M5–M6, `RenderCore`, `Renderer`, `EngineRuntime`, and `TestSupport` replace their `GraphicsRHI` edge with `RenderBackend` (`NullRenderBackend` and `ResidencyTestBackend` in `Engine/Tests/`), while `Launcher` becomes a Composition Root depending on `Core`, `Application`, `Platform`, `ObjectRuntime`, `World`, `RenderBackend`, `EngineRuntime`, `FilamentBackend`, `Asset`, `Sandbox`, and `ContentValidation` (removing `FoundationHost/**`, `GraphicsRHI`, and `ForgeBackend`).

Launcher catalog project references are composition choices, not Runtime-to-Project
dependencies. WorldLevelTool/AssetCooker are Windows host programs. TestSupport
never enters shipping graphs. PhysicsCore, AudioCore,
CharacterFramework, ScriptingFramework, ProjectTool and ShaderCompiler remain unscheduled directory
boundaries without implemented catalog modules. Dependency exceptions require ADRs.

Accepted ADR-0027 implements L6 components in GameFramework and Level-v3
semantics in SceneFramework/WorldLevelTool using the existing edges above. World
retains technical slots/extraction, ObjectRuntime identity and EngineRuntime
sequencing; Renderer receives no component graph. There is no new module edge.
Supported composition, authority, lifecycle, adapters and pure codecs are in the
[component contract](Contracts/components.md). Native/production acceptance keeps
its actual Windows/MuMu scope in the
[Feature 014 record](../../specs/014-playobject-components/evidence/traceability.md).

## Exact foundation surface

**Current implemented transitional boundary (pre-M2/M6) vs Accepted Constitution 5.0.0 target:**
Until M2.1 completes, the exact `Engine/Source/Runtime/Core/Public/Math.h` gateway
temporarily includes only `Common_3/Utilities/Math/MathTypes.h` and exposes
`JetEngine::Math` aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform` and `Transform`. Graphics, renderer, resource, command,
swapchain, window, Android-native and application-host types remain forbidden from
general public contracts. This is a temporary transitional alias-only gateway,
not a directory-wide Forge allowance.

Transitionally until M6.1/M6.2, `Launcher` private `FoundationHost` still owns
host lifecycle/input adaptation and read-only cooked bytes through public
`IFileSystem.h`, and `ForgeBackend` owns Forge graphics translation. Under
accepted Constitution `5.0.0` and `ADR-0029`–`ADR-0032`:
- M2.1 retires `FoundationMath` and replaces `Engine/Source/Runtime/Core/Public/Math.h` with pure C++17/20 STL-only `JetEngine::Math`;
- M3/M6.1 lock Win32/Android NDK includes strictly inside `Engine/Source/Runtime/Platform/Private/**` (`Platform` depends only on `Core` and `Application`, while `Launcher` adapts `PlatformPackagedBytes` to `Asset::IAssetByteSource`);
- M5/M6.2 lock Filament and Vulkan includes strictly inside `Engine/Source/Runtime/FilamentBackend/Private/**` behind ISP `RenderBackend` (`IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`, `IRenderBackend`) and delete `GraphicsRHI`, `ForgeBackend`, `FoundationHost`, and `Engine/Foundation/TheForge`.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented across the existing module DAG with zero new modules or compile edges.**

`Asset`/`AssetCooker` own technical sectioned mesh bytes and dependency manifests; `SceneFramework`/`WorldLevelTool` own `.jetmodel` and opt-in Level-v4 semantics plus host authoring/two-pass cooking; `GameFramework` owns checked slot overrides, `PreparedModelRef`, and single-owner model batches; `EngineRuntime` privately adapts its writable selection facade downward to `Renderer`/`RenderCore`. The module dependency table above remains unchanged.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 traceability](../../specs/015-mesh-model-composition/evidence/traceability.md) and [dependency verification](../../specs/015-mesh-model-composition/evidence/governance.md) record the verified boundary checks.
