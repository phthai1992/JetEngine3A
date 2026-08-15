# Module Map

## Status

- Maturity: proposed module boundaries (`World` and `EngineRuntime` rows implemented per [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md); `World`'s entity and transform storage implemented per [ADR-0008](Decisions/0008-handle-based-entity-core.md); the `RenderCore`, `Renderer`, and `EngineRuntime` render rows decided by [ADR-0009](Decisions/0009-render-scene-boundary.md) and not yet implemented)
- Scope: Engine and Framework
- Last reviewed: 2026-08-15

## Engine modules

| Module | Owns | May depend on | Must not own |
|---|---|---|---|
| `Core` | Fundamental types, diagnostics, memory policy, serialization primitives, jobs, and the exact public math alias gateway | Standard library; pinned `Common_3/Utilities/Math/MathTypes.h` only through `Core/Public/Math.h`; explicitly approved small foundations | Graphics, renderer/resource/command/swapchain types, windowing, application host, Android-native types, gameplay, assets, wrapper math storage or conversion layers |
| `Platform` | OS, filesystem, time, threads, process abstraction | `Core`; private platform implementations | Renderer and gameplay policy |
| `Application` | Process lifecycle, window lifecycle, event pump, raw input boundary | `Core`, `Platform` | World, Actor, GameMode |
| `Asset` | Asset identifiers, registry, loading/caching contracts, cooking boundary | `Core`, `Platform` | Gameplay components and rendering policy |
| `GraphicsRHI` | Engine-owned GPU resource and command contracts | `Core` | The Forge public types and scene rendering |
| `ForgeBackend` | Translation from `GraphicsRHI` contracts to The Forge; private late-bound presentation-surface binding | `Core`, `GraphicsRHI`; The Forge and platform window types in `Private/**` only | Gameplay, asset policy, public Forge/Android types, native-window ownership |
| `RenderCore` | Render-scene data — the immutable per-frame snapshot (`RenderView`, `RenderItem`, `RenderScene`), the builder that fills it, and the view/projection matrix helpers — and later shaders, materials, meshes, and render resources | `Core`, `Asset`, `GraphicsRHI` | `World`, Framework, or project dependencies; camera semantics; game rules |
| `Renderer` | Frame construction from a `RenderScene` snapshot, and later visibility, lighting, shadow, post-processing | `RenderCore`, `GraphicsRHI`, `Core` | `World` dependencies; actors and game-specific components; traversal of gameplay storage |
| `PhysicsCore` | Physics-world and query interfaces, backend boundary | `Core` | Character rules and gameplay damage |
| `AudioCore` | Audio device, resources, voices, mixer boundary | `Core`, `Asset` | Music state and gameplay cues |
| `World` | The `World` container, its lifecycle phase, accumulated time, the deferred-release queue, and entity storage: generation-checked `EntityId` handles, one implicit transform record per entity (local placement, cached world matrix, parent, dirty flag), and the parenting and transform-propagation rules over them | `Core` (including the `Core/Public/Math.h` gateway), `Application` | Game mode, controller, pawn, camera, or any other gameplay rule |
| `EngineRuntime` | Engine session lifecycle, the `WorldContext` slot that sequences World transitions, the nine named frame phases, session/surface state, diagnostics, the `IGameInstance` play-session contract, and the single reused `RenderScene` buffer that the `Extract` phase fills and the `Render` phase consumes | `Core`, `Application`, `World`, `GraphicsRHI`, `RenderCore`, `Renderer` | Specific game rules; Framework implementations; GPU resource ownership |

## Framework modules

| Module | Owns | May depend on | Must not own |
|---|---|---|---|
| `GameFramework` | Game instance, Actor/entity facade, components, GameMode, Controller/Pawn contracts, built on top of the Engine-owned `World` | Public Engine contracts, including `World`'s public contract | The `World` container or its lifecycle; backend-specific graphics or project gameplay |
| `SceneFramework` | Scene composition, transform hierarchy, scene serialization policy, and eventually shared render extraction — deferred by [ADR-0009](Decisions/0009-render-scene-boundary.md), which keeps extraction game-side until a second project demonstrates independence | `GameFramework`, `Asset`, `RenderCore` public contracts | GPU resource creation |
| `CharacterFramework` | Pawn/Character movement concepts and gameplay-facing collision | `GameFramework`, `PhysicsCore`, input contracts | A specific game's player behavior |
| `ScriptingFramework` | Script component lifecycle and gameplay API exposure | `GameFramework`, approved scripting runtime boundary | Engine internals and raw backend types |

The Framework modules beyond `GameFramework` are optional planning boundaries. They should only become build targets when implementation pressure justifies the split.

### Core math dependency

The approved edge is one-way:

```text
Engine / Framework / Projects / programs / tests
  -> Engine/Source/Runtime/Core/Public/Math.h
      -> pinned Common_3/Utilities/Math/MathTypes.h
```

The gateway exposes only `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` under `JetEngine::Math`.

Only authored targets that compile the gateway or an approved consumer receive
the foundation math include-root capability. `ForgeBackend` and
`FoundationHost` remain private adapters for graphics and application lifecycle;
the Core math edge does not depend on either adapter and does not authorize their
types in public contracts.

## Programs

| Program | Purpose |
|---|---|
| `ProjectTool` | Create, discover, validate, and inspect projects |
| `AssetCooker` | Convert source content into platform runtime data |
| `ShaderCompiler` | Invoke the FSL pipeline and manage shader build metadata |
| `Launcher` | Select a project, construct EngineRuntime, start its game module, and privately host the sole cross-platform The Forge `IApp` entry (`JetEngineApp`) through `FoundationHost` |

Programs consume Engine modules. Runtime modules must never depend on Programs.

## Android host and generated build flow

Android is an additive private host/backend integration, not a new Engine or
Framework dependency. The Android framework and the copied, unmodified upstream
`ForgeBaseActivity` reach the existing `JetEngineApp` through The Forge's
NativeActivity/native-app-glue and Android OS layer. `JetEngineApp` owns the
runtime session and borrows the current surface value only during the
foundation callback interval. It passes that value across the narrow
engine-owned scalar adapter; only `ForgeBackend/Private` converts it to
`ANativeWindow*` and constructs Vulkan presentation resources.

```mermaid
flowchart LR
    Android["Android framework"] --> Activity["Generated upstream ForgeBaseActivity copy"]
    Activity --> Native["The Forge NativeActivity / native-app-glue"]
    Native --> Host["Launcher private JetEngineApp"]
    Host --> Runtime["EngineRuntime + Sandbox World"]
    Host -->|"borrowed uintptr_t surface value"| Backend["ForgeBackend private binding"]
    Backend --> Vulkan["The Forge Android Vulkan renderer"]
```

The Activity, solution/projects, Gradle workspace, shader output, staging tree,
native libraries, and APK are generated below ignored build roots. Authored
Android ownership is limited to the build manifest/generator, Gradle/manifest
overlays, staging logic, private host policy, private backend adapter, tests,
and documentation. Core gains only the ADR-0006 pinned math-header dependency;
Framework, Projects, and public Runtime contracts consume its alias gateway.
None gains an Android, graphics, renderer, host, resource, command, swapchain,
window, or other non-math The Forge dependency.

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
