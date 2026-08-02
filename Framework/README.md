# Framework

Status: architecture only; no implementation.

Framework converts low-level Engine capabilities into reusable gameplay concepts. It may depend on public Engine contracts and must not depend on any game project or The Forge.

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
