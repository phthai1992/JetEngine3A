# Engine

Status: architecture only; no implementation.

`Engine` owns technical runtime capabilities shared by every game project.

```text
Engine/
├─ Foundation/   Pinned foundational source such as The Forge
├─ Source/
│  ├─ Runtime/   Engine libraries and public contracts
│  └─ Programs/  Engine-owned command-line tools and launchers
├─ Shaders/      Engine-shared shader source
├─ Config/       Versioned engine defaults
└─ Tests/        Engine-wide contract and integration tests
```

Engine must not depend on `Framework` or `Projects`. See [Module Map](../Docs/Architecture/02-module-map.md).
