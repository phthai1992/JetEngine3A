# Module map

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-08.

Status: maintained under the [accepted decisions](Decisions/README.md).

The [authored catalog](../../Scripts/Build/JetEngineModules.psd1) owns graph
metadata. Both generators and validators resolve it; generated views are disposable.
The [layer table](09-runtime-layers.md) maps responsibility separately from folder.

| Owner/contract | State | Public dependencies | Private dependencies |
| --- | --- | --- | --- |
| [SceneFramework](../../Framework/Source/SceneFramework/README.md) | implemented | Core, Asset, GameFramework | World, EngineRuntime, RenderCore |
| [WorldLevelTool](../../Framework/Source/Programs/WorldLevelTool/README.md) | implemented | none | SceneFramework, Asset, Core |
| [GameFramework](../../Framework/Source/GameFramework/README.md) | implemented | Core, Application, ObjectRuntime, Asset | World, RenderCore, EngineRuntime |
| [AssetCooker](../../Engine/Source/Programs/AssetCooker/README.md) | implemented | none | Asset, Core |
| [Core](../../Engine/Source/Runtime/Core/README.md) | implemented | none | none |
| [Application](../../Engine/Source/Runtime/Application/README.md) | header-only | Core | none |
| [ObjectRuntime](../../Engine/Source/Runtime/ObjectRuntime/README.md) | implemented | Core | none |
| [GraphicsRHI](../../Engine/Source/Runtime/GraphicsRHI/README.md) | implemented | Core | none |
| [RenderCore](../../Engine/Source/Runtime/RenderCore/README.md) | implemented | Core, Asset, GraphicsRHI | none |
| [World](../../Engine/Source/Runtime/World/README.md) | implemented | Core, Application, RenderCore | none |
| [Renderer](../../Engine/Source/Runtime/Renderer/README.md) | implemented | Core, GraphicsRHI, RenderCore | none |
| [ForgeBackend](../../Engine/Source/Runtime/ForgeBackend/README.md) | implemented | Core, GraphicsRHI | none |
| [EngineRuntime](../../Engine/Source/Runtime/EngineRuntime/README.md) | implemented | Core, Application, ObjectRuntime, World, GraphicsRHI, RenderCore, Renderer, Asset | none |
| [Sandbox](../../Projects/Sandbox/README.md) | implemented | Core, Application, ObjectRuntime, World, EngineRuntime, Asset, GameFramework | SceneFramework, RenderCore |
| [Launcher](../../Engine/Source/Programs/Launcher/README.md) | implemented | Core, Application, ObjectRuntime, World, GraphicsRHI, EngineRuntime, ForgeBackend, Sandbox, Asset, ContentValidation | none |
| [TestSupport](../../Engine/Tests/README.md) | test-only | Core, Application, ObjectRuntime, World, GraphicsRHI, EngineRuntime, Asset | none |
| [Asset](../../Engine/Source/Runtime/Asset/README.md) | implemented | Core | none |
| [ContentValidation](../../Projects/ContentValidation/README.md) | implemented | Core, Application, ObjectRuntime, World, EngineRuntime, Asset, GameFramework | SceneFramework, RenderCore |

Launcher catalog project references are composition choices, not Runtime-to-Project
dependencies. WorldLevelTool/AssetCooker are Windows host programs. TestSupport
never enters shipping graphs. Planned Platform, PhysicsCore, AudioCore,
CharacterFramework, ScriptingFramework, ProjectTool and ShaderCompiler are directory
boundaries without implemented catalog modules. Dependency exceptions require ADRs.

Accepted ADR-0027 adds future L6 components to GameFramework and Level-v3 semantics
to SceneFramework/WorldLevelTool, using the existing edges above. World retains
technical storage/extraction, ObjectRuntime identity and EngineRuntime sequencing;
Renderer receives no component graph. These are accepted targets pending Feature
014 story-specific implementation/evidence, with no new module edge. GameFramework
now implements component dispatch/diagnostics, runtime mutation and lifecycle
failure/certified close, checked scene placement/queued attachment and mesh/camera
adapters. SceneFramework/WorldLevelTool now implement Level-v3 decoding,
composition and cooking (T070-T079), followed by explicit v3 authoring/migration
and pure real-project codec checkers (T080-T085). Production/device delivery remains later work.

## Exact foundation surface

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.

Private FoundationHost additionally owns approved lifecycle/input adaptation and
read-only cooked bytes through public IFileSystem.h. ForgeBackend owns graphics
translation; no other native capability follows from math visibility.
