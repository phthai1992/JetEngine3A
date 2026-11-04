# Architecture Overview

## Status

- Maturity: initial architecture
- Scope: repository-wide
- Last reviewed: 2026-08-06

## Purpose

### Accepted authored-World target (ADR-0025)

[ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md) was accepted
2026-11-03 for all affected owners. The target is one native simulation World
with a persistent Level and up to 15 streamed Level slots. L5 World owns technical
membership, generations and extraction eligibility; L4 EngineRuntime sequences
requests, scope closure and publication at existing safe points. L6 GameFramework
owns checked PlayLevel access/selective lifecycle, while SceneFramework owns
schemas, codecs and uniquely owned prepared configuration/plans.

Framework host tools privately parse pinned TOML 1.0 World/Level content and
narrow INI startup config; projects own those inputs. Runtime receives cooked
JETCOOK2 definitions and bounded immutable catalogs through Asset contracts.
AssetCooker stays an Engine technical tool without Framework dependencies.
Asset/RenderCore/Renderer own shared bytes, claims and packet/fence obligations;
they never depend on Levels or gameplay. No Foundation capability is broadened.

LevelStreaming will opt into deferred startup and atomic required-population
publication. Legacy/PlayObjects retain eager startup. Logical selective close
occurs at WorldTransition; native disposal remains DeferredRelease, and unsafe
cleanup retains ownership. Acceptance is not implementation: the
[feature tasks](../../specs/012-world-level-streaming/tasks.md) track delivery.
Existing implementation descriptions below continue to describe eager profiles
until the corresponding target increments land. Two independent project proofs
must precede shared SceneFramework/tool extraction.

JetEngine is organized around three independently understandable products:

1. **Engine** provides technical capabilities that are not game-specific.
2. **Framework** turns those technical capabilities into reusable game concepts.
3. **Projects** implement individual games using public Engine and Framework contracts.

The separation exists so that a game can remain focused on game rules, the gameplay framework can evolve independently of rendering details, and The Forge can be upgraded without spreading its API throughout the repository.

## Architectural layers

The three product areas above answer *where a build target lives*. They do not
answer *which layer a responsibility belongs to* — the Engine product area spans
five layers with different lifetimes. [09-runtime-layers.md](09-runtime-layers.md)
is the authority on that question and on the placement procedure; this diagram
shows the resulting compile-time edges.

```mermaid
flowchart TD
    Project["Game Project"] --> Framework["Game Framework"]
    Framework --> World["World -- simulation container"]
    Project --> World
    Runtime["Engine Runtime -- session, frame phases"] --> World
    World --> RenderCore["RenderCore -- render-scene data"]
    Runtime --> Renderer["Renderer"]
    Renderer --> RenderCore
    RenderCore --> RHI["GraphicsRHI"]
    ForgeBackend["ForgeBackend"] --> RHI
    ForgeBackend --> TheForge["Foundation / The Forge"]
    Launcher["Launcher / FoundationHost"] --> Runtime
    Launcher --> TheForge
    Launcher --> ForgeBackend
    Launcher --> Asset
    Runtime --> Asset["Asset"]
    Runtime --> Platform["Platform and Application"]
    Asset --> Core["Core"]
    Platform --> Core
    RHI --> Core
    World --> Core
    Core --> MathGateway["Core public Math.h gateway"]
    MathGateway --> ForgeMath["Pinned The Forge MathTypes.h"]
```

The diagram shows compile-time knowledge, not ownership at runtime. A higher
layer may depend on a lower layer. A lower layer must not include or link
against a higher layer, with one sanctioned exception recorded in
[09-runtime-layers.md](09-runtime-layers.md): `EngineRuntime` owns the world
slot and depends on `World` — the `Runtime --> World` edge above. Call
direction is separate: The Forge drives the loop and calls up into
`EngineRuntime` through the launcher's private `IApp` host, and `EngineRuntime`
calls up into the game through `IGameInstance`; both are callbacks through
contracts the lower layer owns.

The `World -> RenderCore` edge is the one that is easy to get backwards. The
simulation calls **down** into a render service and hands it values; the service
never looks back up. `RenderCore` and `Renderer` must not depend on `World`.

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

- gameplay semantics built on the EngineRuntime-owned session and WorldContext-owned World lifetime;
- scene composition and gameplay facades over engine-owned entity storage;
- gameplay update phases;
- the accepted PlayObject/PlayWorld/PlayGame authoring surface and its private
  native session adapter (implemented under ADR-0024);
- pawn, character, controller, and camera ownership rules;
- game mode and game state concepts;
- scene composition and scene serialization policy;
- gameplay-facing collision, movement, and scripting abstractions.

Framework does **not** own the transform hierarchy or scene-to-render
extraction. Both belong to the World Runtime layer inside Engine — the
simulation pushes render data down into an engine service, as Unreal's
`UPrimitiveComponent` pushes into `FScene`. See
[09-runtime-layers.md](09-runtime-layers.md).

Framework does not own a specific game's player type, weapon system, enemies, levels, or win conditions.

### Accepted gameplay target (ADR-0024)

[ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md) is Accepted
on 2026-11-02. GameFramework owns the five gameplay hooks, checked PlayWorld
facade and private IGameInstance adapter. PlayObject derives from the existing
Object base; native entity storage remains separate. EngineRuntime owns the
one simulation World, native object table and release safe points.

Ordinary authoring consumes Core/Application/ObjectRuntime/Asset contracts.
Private Framework integration consumes World/RenderCore/EngineRuntime public
contracts; the separate Host header exposes the Engine-owned application-source
seat. No Engine module depends on Framework. Launcher bootstrap owns that source
across session resets; Runtime borrows it. The source owns a fixed no-reference-
count validation arena. Issued values can reject closed World/session access
while their application root lives; the root must outlive every supported use.

Generic Engine admission, ready, checked cleanup and graphics-free observation
seats support that target. Cleanup errors and release readiness are separate:
unsafe cleanup retains ownership and denies tick/extraction/replacement/native
release. Renderer/RenderCore provide lower-layer content observations without
gameplay dependencies. These contracts and both isolated composition profiles
are implemented; [Feature011 tasks](../../specs/011-playobject-lifecycle/tasks.md)
track executed acceptance and remaining device evidence separately.

## Project responsibilities

Each project owns everything unique to one game:

- game module and startup configuration;
- game-specific actors, components, systems, and rules;
- content such as scenes, models, materials, textures, audio, and scripts;
- game configuration and input mappings;
- project-specific tests, packaging metadata, and saved-data schema.

Project code must not include The Forge headers or access native renderer
objects. It may consume the eight approved `JetEngine::Math` aliases only through
`Engine/Source/Runtime/Core/Public/Math.h`.

## Controlled foundation math exception

ADR-0006 authorizes one Core-owned public exception to the otherwise private The
Forge boundary. The exact file
`Engine/Source/Runtime/Core/Public/Math.h` may include only
`Common_3/Utilities/Math/MathTypes.h` and expose only `Vec2`, `Vec3`, `Vec4`,
`Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform` under
`JetEngine::Math`. These are same-type aliases over the pinned foundation values;
Core owns no replacement math storage, wrapper, conversion layer, or algorithm.

The exception does not grant general visibility to The Forge. Graphics,
renderer, render-target, resource, command, swapchain, descriptor, OS/window,
Android-native, application-host, and lifecycle types remain confined to their
accepted private integration boundaries. Engine, Framework, Projects, programs,
and tests include the Core gateway rather than a foundation header directly.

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
2. **The Forge stops at approved private integration boundaries, except for the exact Core math gateway and its eight alias-only values.**
3. **Core stays independent of graphics and gameplay.**
4. **Framework uses Engine contracts, never backend implementations.**
5. **Game projects are consumers, not extensions made by editing the engine.**
6. **Generated output never becomes source architecture.**
7. **Document a boundary before implementing a cross-module dependency.**

## Accepted remediation authority of 2026-10-31

ADR0012–0018 are Accepted with repository-owner approval, and Constitution4.0.0 incorporates the exact read-only cooked-byte role. [Feature010](../../specs/010-architecture-remediation/plan.md) distinguishes the accepted target from current source; no production migration is claimed by this documentation sync. Current API examples above describe legacy implementation where the accepted target has not landed.

The accepted target restricts session object clients to request/resolve access, reserves apply authority to the sequencer and expires close access before World release. A documented ObjectRuntime-only atomic dispenser issues nonreused domains; it owns no object graph. World:Object stage3 and EntityId widening remain deferred.

Compile direction is `ForgeBackend -> GraphicsRHI`, with Launcher choosing the device; RHI never depends on its implementation. `Asset -> Core`, `AssetCooker -> Asset/Core`, `RenderCore -> Asset/GraphicsRHI`, and `EngineRuntime -> Asset` are the accepted content edges. Host injects the Asset-owned public byte source; Runtime never depends on Programs. The private source may use only public `Common_3/Utilities/Interfaces/IFileSystem.h` for read-only cooked bytes, with native types and source-content writes prohibited from public/runtime consumers.

[Session/World demand lifecycle](../../specs/010-architecture-remediation/contracts/asset-session-lifecycle.md) requires service initialization before OnInit, scope closure before World release, owner-thread completion after transition/before Tick, and cancellation/drain before service/host teardown. New worker behavior, input event integration, generic bindings and checked view results remain source tasks with native PC/Android and physical-device gates. Current same-frame snapshot and reverse-Z rules survive; jobs/publication/retention changes still need their separate later decisions.

## Feature010 implementation checkpoint

Shared ownership/source/target metadata now lives in `Scripts/Build/JetEngineModules.psd1`; both platform generators and graph consumers use `ResolveJetEngineBuildGraph.ps1`. Windows resolution does not read/probe Android tools. ObjectRuntime remains L2/Core-only, with restricted client access, owner-controlled apply, expiring close access and 16-byte domain-scoped ObjectId (ADR0012/0013). EngineRuntime sequences object flush before entity release/transform settlement; closing requests drain before World memory release. World:Object stage3 and World/EntityId layout remain deferred. Numeric safety follows NV1; GPU surface unload waits before renderer release. This checkpoint does not close input/content/device P1 obligations.

## Native input acquisition (ADR0019)

Launcher/Private/FoundationHost owns NativeInputAdapter on the native owner
thread. Windows subclasses the borrowed host window; Android composes public
native-app-glue callbacks and delegates a thin native entry through public
RUN_APPLICATION_MAIN. The Forge still owns the window, loop, queue consumption
and host lifecycle. Detach callbacks before session teardown; no native types or
IDs enter Application/Runtime/game contracts. The upstream pin is unmodified.
This is platform adaptation at L4, not a new Core or Runtime dependency.
