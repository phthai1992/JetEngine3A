# Runtime modules

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-07.

Core/Application/Platform values, ObjectRuntime identity, World simulation, Asset/RenderBackend/FilamentBackend/RenderCore/Renderer services and EngineRuntime sequencing are implemented. PhysicsCore and AudioCore remain planned.

Read the [documentation index](../../../Docs/README.md) for contracts, build and validation commands.

`Engine/Source/Runtime/Core/Public/Math.h` owns pure C++17/20 STL-only `JetEngine::Math`
(`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `Transform`) with zero external
dependencies. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts.
