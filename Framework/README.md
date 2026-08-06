# Framework

Status: architecture only; no implementation.

Framework converts low-level Engine capabilities into reusable gameplay concepts.
It may depend on public Engine contracts and must not depend on any game project
or include The Forge headers directly. Math consumers include only
`Engine/Source/Runtime/Core/Public/Math.h` and use the eight supported
`JetEngine::Math` aliases: `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform`. Only the gateway may include
`Common_3/Utilities/Math/MathTypes.h`. Framework must not expose raw/non-allowlisted upstream math
spellings or any Forge graphics, renderer, resource, command, swapchain, window,
Android-native, application-host, or lifecycle type.

```text
Framework/
├─ Source/
│  ├─ GameFramework/
│  ├─ SceneFramework/
│  ├─ CharacterFramework/
│  └─ ScriptingFramework/
├─ Content/
├─ Config/
└─ Tests/
```

See [Architecture Overview](../Docs/Architecture/01-architecture-overview.md).
