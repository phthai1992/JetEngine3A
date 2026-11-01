# JetEngine

JetEngine is an architecture-first native game-engine project. It separates the technical engine, reusable gameplay framework, and individual game projects. The Forge is pinned under `Engine/Foundation` and will provide the low-level graphics foundation through an isolated backend boundary.

## Current status

The runtime and two selected game projects implement World/entity transforms,
domain-scoped object identities, rendering/depth, ordered keyboard/mouse/touch
input and typed cooked startup content on Windows/Android. Feature010 P1 and P2
are complete under the approved Windows/MuMu validation profile, including GPU
retirement/bindings, scoped content preparation, measured World optimizations,
leased frame publication and bounded diagnostics. See
[feature010 closure](specs/010-architecture-remediation/closure.md) for exact
evidence, configuration coverage and remaining product limits.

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

The submodule tracks an unmodified upstream revision. JetEngine's private
NativeInputAdapter captures OS events without a foundation fork; see ADR0019.

JetEngine-owned source must never be added inside the submodule. The
`ForgeBackend` graphics integration module and the private
`Programs/Launcher/Private/FoundationHost` application adapter are the only
approved locations with direct compile-time knowledge of The Forge. Those types
must never appear in a public contract.
