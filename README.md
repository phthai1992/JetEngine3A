# JetEngine

JetEngine is an architecture-first native game-engine project. It separates the technical engine, reusable gameplay framework, and individual game projects. The Forge is pinned under `Engine/Foundation` and will provide the low-level graphics foundation through an isolated backend boundary.

## Current status

This repository currently contains **project structure and architecture documentation only**. It intentionally contains no engine implementation, game implementation, build system, or generated project files.

## Repository areas

```text
JetEngine/
├─ Engine/       Technical runtime, renderer boundaries, foundation, and tools
├─ Framework/    Reusable game concepts such as World, Actor, Pawn, and Controller
├─ Projects/     Independent game projects and their source/content/configuration
├─ Templates/    Structures used when creating a new game project
├─ Docs/         Architecture, decisions, templates, and documentation guidance
└─ Scripts/      Reserved for repository-level automation
```

Start with [Architecture Overview](Docs/Architecture/01-architecture-overview.md), then read [Module Map](Docs/Architecture/02-module-map.md) and [Dependency Rules](Docs/Architecture/03-dependency-rules.md).

## The Forge

The Forge is stored as a Git submodule at `Engine/Foundation/TheForge`.

```powershell
git submodule update --init --recursive
```

JetEngine-owned source must never be added inside the submodule. The future
`ForgeBackend` graphics integration module and the private
`Programs/Launcher/Private/FoundationHost` application adapter are the only
approved locations with direct compile-time knowledge of The Forge. Those types
must never appear in a public contract.
