# Module Map

## Status

- Maturity: proposed module boundaries
- Scope: Engine and Framework
- Last reviewed: 2026-08-02

## Engine modules

| Module | Owns | May depend on | Must not own |
|---|---|---|---|
| `Core` | Fundamental types, diagnostics, memory policy, serialization primitives, jobs | Standard library and explicitly approved small foundations | Graphics, windowing, gameplay, assets |
| `Platform` | OS, filesystem, time, threads, process abstraction | `Core`; private platform implementations | Renderer and gameplay policy |
| `Application` | Process lifecycle, window lifecycle, event pump, raw input boundary | `Core`, `Platform` | World, Actor, GameMode |
| `Asset` | Asset identifiers, registry, loading/caching contracts, cooking boundary | `Core`, `Platform` | Gameplay components and rendering policy |
| `GraphicsRHI` | Engine-owned GPU resource and command contracts | `Core` | The Forge public types and scene rendering |
| `ForgeBackend` | Translation from `GraphicsRHI` contracts to The Forge | `Core`, `GraphicsRHI`, The Forge | Gameplay, asset policy, public Forge types |
| `RenderCore` | Shaders, materials, meshes, render resources, render-scene data | `Core`, `Asset`, `GraphicsRHI` | World and game rules |
| `Renderer` | Frame construction, visibility, lighting, shadow, post-processing | `RenderCore`, `GraphicsRHI` | Actors and game-specific components |
| `PhysicsCore` | Physics-world and query interfaces, backend boundary | `Core` | Character rules and gameplay damage |
| `AudioCore` | Audio device, resources, voices, mixer boundary | `Core`, `Asset` | Music state and gameplay cues |
| `EngineRuntime` | Startup, shutdown, subsystem orchestration, project context | Other public Engine modules | Specific game rules |

## Framework modules

| Module | Owns | May depend on | Must not own |
|---|---|---|---|
| `GameFramework` | Game instance, World, Actor/entity facade, components, GameMode, Controller/Pawn contracts | Public Engine contracts | Backend-specific graphics or project gameplay |
| `SceneFramework` | Scene composition, transform hierarchy, scene serialization policy, render extraction | `GameFramework`, `Asset`, `RenderCore` public contracts | GPU resource creation |
| `CharacterFramework` | Pawn/Character movement concepts and gameplay-facing collision | `GameFramework`, `PhysicsCore`, input contracts | A specific game's player behavior |
| `ScriptingFramework` | Script component lifecycle and gameplay API exposure | `GameFramework`, approved scripting runtime boundary | Engine internals and raw backend types |

The Framework modules beyond `GameFramework` are optional planning boundaries. They should only become build targets when implementation pressure justifies the split.

## Programs

| Program | Purpose |
|---|---|
| `ProjectTool` | Create, discover, validate, and inspect projects |
| `AssetCooker` | Convert source content into platform runtime data |
| `ShaderCompiler` | Invoke the FSL pipeline and manage shader build metadata |
| `Launcher` | Select a project, construct EngineRuntime, start its game module, and privately host the sole The Forge IApp entry through `FoundationHost` |

Programs consume Engine modules. Runtime modules must never depend on Programs.

## Project module

Each game begins with one primary module named after the project. Additional game modules should only be introduced when they provide a stable independent feature or materially improve build isolation.

The primary project module owns:

- startup registration;
- concrete GameInstance and GameMode selections;
- game-specific actors, components, and systems;
- mapping between project content and gameplay types.

## Public and private structure

When source implementation begins, every compiled module should use this shape:

```text
ModuleName/
├─ Public/      Headers forming the supported cross-module contract
├─ Private/     Source and headers hidden from other modules
├─ Tests/       Module-level tests
└─ README.md    Ownership, dependencies, lifecycle, and invariants
```

Files under `Private` must never be referenced by another module. A public header must not expose a private dependency's types through parameters, return values, inheritance, or data members.
