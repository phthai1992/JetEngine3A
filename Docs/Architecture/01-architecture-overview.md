# Architecture overview

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-12.

Status: maintained under the [accepted decisions](Decisions/README.md).

JetEngine has three product areas. Engine owns technical capabilities;
Framework owns reusable gameplay semantics; Projects own concrete rules, content
and configuration. Use [runtime layers](09-runtime-layers.md) to place a responsibility
and the [module map](02-module-map.md) to select its owner.

## Implemented capabilities

| Area | Current behavior |
| --- | --- |
| Application | One Launcher, session/surface separation, ordered native input |
| Identity/simulation | Explicit typed objects, one World, slot entities, transforms and technical Level groups |
| Content | Deterministic host cooking, bounded async scoped bytes, checked catalogs |
| Rendering | Extracted leased packets, reverse-Z, explicit GPU pins/fences |
| Gameplay | PlayGame/PlayObject hooks, checked borrows and Level manager |
| Authoring | Level-v2 roots, codecs, guarded migration, data-only preload and dynamic streaming |
| Consumers | Independent Sandbox and ContentValidation; Legacy, PlayObjects and LevelStreaming compositions |

EngineRuntime owns session sequencing and one World through WorldContext. World
pushes technical render values down into RenderCore; Renderer never traverses
simulation/gameplay. GameFramework adapts public native contracts privately;
SceneFramework owns semantic documents/plans. No Engine module depends on Framework.
Launcher owns the application source across resets and injects graphics/byte IO.

## Boundaries

The Forge remains the outer application/GPU foundation. ForgeBackend translates
graphics privately. Launcher Private/FoundationHost adapts host lifecycle/native
input and the exact read-only cooked-byte interface authorized in Constitution II.
No foundation fork, public native capability or second loop is introduced.

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.

Ownership and failure protocols live in [current contracts](Contracts/README.md)
and [runtime lifecycle](04-runtime-lifecycle.md). Limits are aggregate; safe
preflight preserves old publication, unsafe cleanup retains owners, and logical
close does not imply GPU retirement. Generated output is disposable and ignored.

## Planned boundaries and evidence

Platform, PhysicsCore, AudioCore, CharacterFramework, ScriptingFramework,
ProjectTool and ShaderCompiler remain planned boundaries. World:Object stage 3,
a component runtime, editor, GC/reflection/codegen, seamless/network travel
and automatic spatial streaming are not implemented by the current contracts.
ADR-0027 accepts the L6 component/Level-v3 target; Feature 014 still owes its
implementation, measured aggregate layout and independent consumer/platform evidence.
Unreal informs vocabulary/layering only, per [references](06-architecture-references.md).

Windows and selected MuMu historical acceptance covers the two actual consumers.
It does not establish physical ARM64, thermal/battery, TSan or OS TERM/INIT evidence.
Use [validation](../Validation/README.md) and [history](../../specs/README.md) for scope.

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

The accepted successor supports named slots/triangle sections, immutable complete render selections and prepared model graphs. It preserves one World, handle-based ownership, the current layers and exact Forge containment. Existing source still exposes the predecessor feature set.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
