# Architecture References

Scope: external design references. Owner: repository maintainer. Reviewed: 2026-11-07.

Unreal is a design reference, never a porting target. Borrow layering/vocabulary;
never import UObject, reflection, codegen or GC machinery (ADR-0008).

JetEngine is not intended to clone another engine. The following references provide patterns that informed the initial organization.

## Unreal Engine

- Separates the engine directory from individual game project directories.
- Divides engine source into runtime and program/tool concerns.
- Organizes game code into modules with public and private boundaries.
- Provides reusable gameplay concepts such as game instance, world, actors, pawns, controllers, and game mode.

References:

- [Unreal Engine Directory Structure](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-directory-structure?lang=en-US)
- [Unreal Engine Modules](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-modules)
- [Gameplay Framework](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-framework-in-unreal-engine)

## Godot

- Separates essential core types from scene concepts.
- Places rendering, physics, and audio behind subsystem/server boundaries.
- Separates drivers and platform implementations from the scene layer.
- Gives engine startup and main-loop coordination a distinct owner.

Reference: [Godot Architecture Overview](https://docs.godotengine.org/en/stable/engine_details/architecture/godot_architecture_diagram.html)

## Open 3D Engine

- Separates core, application framework, and game framework concepts.
- Uses independently selectable modules for optional capabilities.
- Treats projects as manifests selecting engine and feature dependencies.

References:

- [O3DE Key Concepts](https://docs.o3de.org/docs/welcome-guide/key-concepts/)
- [O3DE Programming Guide](https://docs.o3de.org/docs/user-guide/programming/)
- [O3DE Project Configuration](https://docs.o3de.org/docs/user-guide/project-config/)

## Unity

- Keeps each project’s assets and settings independent.
- Uses explicit assembly definitions to control dependency and compilation boundaries.
- Separates runtime package code, tooling, tests, samples, and documentation.

References:

- [Unity Assembly Definitions](https://docs.unity3d.com/es/2021.1/Manual/cus-asmdef.html)
- [Unity Package Layout](https://docs.unity3d.com/ja/current/Manual/cus-layout.html)

## Google Filament

Google Filament provides the L0 Vulkan-only rendering foundation (`filament::Engine`, `SwapChain`, `Renderer`, `Scene`, `View`, `Camera`, `VertexBuffer`, `IndexBuffer`, `Texture`, `Material`, `MaterialInstance`, `RenderableManager`, `TransformManager`, `Fence`) strictly isolated inside `Engine/Source/Runtime/FilamentBackend/Private/**` behind the L3 `RenderBackend` ISP contracts (`ADR-0031`, `ADR-0032`).

Local reference: `Engine/Foundation/Revisions/filament.psd1`.
