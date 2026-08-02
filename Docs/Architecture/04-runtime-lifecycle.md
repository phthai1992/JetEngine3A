# Runtime Lifecycle

## Status

- Maturity: conceptual lifecycle
- Scope: EngineRuntime, Framework, and Projects
- Last reviewed: 2026-08-02

This document describes ownership and ordering. It intentionally does not prescribe final class names or function signatures.

## Startup

```mermaid
sequenceDiagram
    participant Launcher
    participant EngineRuntime
    participant Systems as Engine Subsystems
    participant Game as Project Game Module
    participant World as Game Framework World

    Launcher->>EngineRuntime: Provide project descriptor
    EngineRuntime->>Systems: Initialize Core, Platform, Asset, Graphics
    EngineRuntime->>Game: Load and start project module
    Game->>World: Create game instance and initial world
    World->>World: Load startup scene
    World->>Game: Begin play
```

Startup failure must unwind only the successfully initialized stages, in reverse order.

## Frame phases

The initial runtime should remain single-threaded and explicit:

1. Poll platform events and raw input.
2. Convert raw input into gameplay input state.
3. Run zero or more fixed simulation steps.
4. Run variable-rate world update.
5. Resolve transforms and late updates.
6. Extract an immutable render-scene snapshot.
7. Build and submit the render frame.
8. Present and retire completed resources.

The renderer must operate on extracted render data, not directly on Actor or component storage. This keeps a future render thread possible without changing the gameplay API.

## Scene transition

1. Request a scene change through the game instance or world context.
2. Mark the current world as leaving play.
3. Stop gameplay systems in a documented order.
4. Release world-owned asset references.
5. Load the target scene and required assets.
6. construct the new world state.
7. begin play after required resources are ready.

Persistent data belongs to the game instance or an explicitly persistent subsystem, not to the old world.

## Shutdown

```text
Game EndPlay
-> destroy World
-> stop project module
-> flush rendering and resource work
-> stop engine subsystems in reverse dependency order
-> destroy platform application
-> process exit
```

## Threading policy

No module may create a long-lived thread without documenting:

- owner and shutdown signal;
- data ownership and synchronization;
- whether callbacks execute on that thread;
- how startup failure and shutdown join are handled;
- which public methods are thread-safe.

Threading is an implementation choice made after correctness and ownership are established, not a default property of a module.
