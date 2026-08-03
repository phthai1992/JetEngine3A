# Architecture Overview

## Status

- Maturity: initial architecture
- Scope: repository-wide
- Last reviewed: 2026-08-02

## Purpose

JetEngine is organized around three independently understandable products:

1. **Engine** provides technical capabilities that are not game-specific.
2. **Framework** turns those technical capabilities into reusable game concepts.
3. **Projects** implement individual games using public Engine and Framework contracts.

The separation exists so that a game can remain focused on game rules, the gameplay framework can evolve independently of rendering details, and The Forge can be upgraded without spreading its API throughout the repository.

## Architectural layers

```mermaid
flowchart TD
    Project["Game Project"] --> Framework["Game Framework"]
    Framework --> Runtime["Engine Runtime"]
    Runtime --> Renderer["Renderer"]
    Renderer --> RenderCore["RenderCore"]
    RenderCore --> RHI["GraphicsRHI"]
    RHI --> ForgeBackend["ForgeBackend"]
    ForgeBackend --> TheForge["Foundation / The Forge"]
    Launcher["Launcher / FoundationHost"] --> Runtime
    Launcher --> TheForge
    Runtime --> Asset["Asset"]
    Runtime --> Platform["Platform and Application"]
    Asset --> Core["Core"]
    Platform --> Core
    RHI --> Core
```

The diagram shows compile-time knowledge, not ownership at runtime. A higher layer may depend on a lower layer. A lower layer must not include or link against a higher layer.

## Engine responsibilities

Engine owns technical policy and execution:

- fundamental types, diagnostics, memory policy, serialization primitives, and jobs;
- platform, application lifecycle, filesystem, input, time, and threading abstractions;
- asset identity, loading, caching, importing, and cooking boundaries;
- graphics contracts, The Forge integration, render resources, and scene rendering;
- low-level physics and audio interfaces;
- runtime startup, shutdown, subsystem registration, and project launching;
- command-line programs used to create, validate, cook, and launch projects.

Engine does not own concrete game rules, player classes, enemy behavior, quests, scoring, or project content.

## Framework responsibilities

Framework owns reusable game semantics:

- game instance and world lifetime;
- scenes, entities, actors, and components;
- gameplay update phases;
- pawn, character, controller, and camera ownership rules;
- game mode and game state concepts;
- transform hierarchy and scene-to-render extraction;
- gameplay-facing collision, movement, and scripting abstractions.

Framework does not own a specific game's player type, weapon system, enemies, levels, or win conditions.

## Project responsibilities

Each project owns everything unique to one game:

- game module and startup configuration;
- game-specific actors, components, systems, and rules;
- content such as scenes, models, materials, textures, audio, and scripts;
- game configuration and input mappings;
- project-specific tests, packaging metadata, and saved-data schema.

Project code must not include The Forge headers or access native renderer objects.

## Architectural goals

- A new game project can be created without modifying Engine or Framework.
- The Forge can be updated or patched behind a narrow integration boundary.
- Public module contracts can be reviewed without reading private implementation.
- Headless runtime and command-line tooling remain possible.
- The initial implementation remains small enough for a single team to understand.
- Features become separate modules only when they have a clear owner and dependency boundary.

## Non-goals for the initial architecture

- Recreating Unreal's UObject system, garbage collector, Blueprint, editor, or build tool.
- Supporting multiple graphics backends in the first implementation.
- Dynamic plugin loading before static module boundaries are stable.
- Networking, replication, advanced physics, or a full asset editor.
- Reproducing Nanite, Lumen, or other high-end renderer features.

## Guiding principles

1. **Dependency direction is more important than folder naming.**
2. **The Forge types stop at approved private integration boundaries.**
3. **Core stays independent of graphics and gameplay.**
4. **Framework uses Engine contracts, never backend implementations.**
5. **Game projects are consumers, not extensions made by editing the engine.**
6. **Generated output never becomes source architecture.**
7. **Document a boundary before implementing a cross-module dependency.**
