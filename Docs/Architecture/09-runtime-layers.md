# Runtime layers

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-08.

Status: maintained under the [accepted decisions](Decisions/README.md).

This is the accepted placement authority, originally approved 2026-08-15.
Product folder and responsibility layer answer different questions.

| Layer | Owner | Responsibility/status |
| --- | --- | --- |
| L7 Game | Sandbox, ContentValidation | independent rules/content/config; implemented |
| L6 Gameplay | GameFramework, SceneFramework | hooks/access/manager; schemas/codecs/plans implemented; component authoring/Level-v3 accepted target |
| L5 World | World | slot entities, hierarchy, technical Level groups, extraction; implemented |
| L4 Application runtime | EngineRuntime, Launcher | session/one World, phases, admission/history; private host; implemented |
| L3 Services | Asset, GraphicsRHI, ForgeBackend, RenderCore, Renderer | bytes/residency/GPU contracts/packets; implemented |
| L2 Object runtime | ObjectRuntime | typed explicit ownership and class identity; stages 1/2 implemented |
| L1 Core/contracts | Core, Application | result/math/diagnostic values and input/time contracts; implemented |
| L0 Foundation | The Forge, OS/GPU | pinned external foundation |

Engine contains L0–L5; Framework contains L6; Projects contain L7.
PhysicsCore/AudioCore, Platform, CharacterFramework/ScriptingFramework remain planned.

## Compile and call direction

Compile dependencies point downward, with the sanctioned L4 EngineRuntime -> L5
World owner edge. World never depends on Runtime. L5 pushes render values into L3;
L3 cannot know World or gameplay. L2 remains Core-only. Core has only standard
library/approved small foundation dependencies through its exact gateway.

The Forge calls the private host; Runtime calls a higher-layer game implementation
through its lower-owned interface. Such upward callbacks do not reverse compile
direction. L4 decides when, L5 owns technical simulation data, L6 interprets game
meaning and L7 defines concrete behavior. See [dependency rules](03-dependency-rules.md).

## Placement procedure

1. Identify lifetime: process/session sequencing is L4; World/entity storage is L5;
   one-frame values belong to the layer producing them.
2. Identify meaning: reusable gameplay policy is L6; game-specific rules/content L7.
3. A technical service independent of simulation is L3; a foundation value is L1.
4. Name its single owner, borrow invalidation, failure/shutdown and thread affinity.
5. Check actual edges in the [module map](02-module-map.md) and accepted decisions.

| Example | Owner |
| --- | --- |
| Extracted RenderScene/projection mathematics | RenderCore L3 |
| Entity drawable record and extraction loop | World L5 |
| Viewpoint selection/FOV rule | L6/L7 |
| Phase order, one World slot, membership/history | EngineRuntime L4 |
| Native window/input/cooked-byte adapter | Launcher Private/FoundationHost L4 |
| PlayLevelManager permissions and managed hooks | GameFramework L6 |
| Level semantic formats/codecs/retained config | SceneFramework L6 |
| Native groups/generation/presentation gate | World L5 |
| CPU/GPU claims/packet/fence retirement | L3 services |

The manager adds no Core service or ownership. Its values borrow the existing
application arena, inherit exact outer invocation/candidate ceilings and are
reacquired per callback. L4 keeps one simulation World, 16 admitted populations,
one 64-record session history and aggregate cancellation/preparation bounds.
No native Level pointer enters L3 resource records. Details live in
[Level management](Contracts/level-management.md) and [lifecycle](04-runtime-lifecycle.md).

## Deliberate gaps

L2 supplies explicit typed objects, no GC/RC/reflection/property schema/codegen.
Entities stay contiguous slot records, never Objects or per-entity virtual classes.
World:Object stage 3 remains gated on a consumer referring through the object tier;
WorldId survives and EntityId is still 12 bytes. ADR-0027 now authorizes the L6
component feature from the explicit product requirement, superseding only
ADR-0008's component deferral. Components and Level-v3 are accepted targets,
with registration/admission/composition/lookup implemented as a limited slice in
[GameFramework](../../Framework/Source/GameFramework/README.md); initial component Prepare/Start and independent updates are implemented by T022;
ordinary-add cohorts and retained component access are implemented by T028–T031;
runtime removal/reaping and deferred update traversal are implemented by T032–T036;
component lifecycle failure containment and certified close are implemented by
T038–T047; checked scene placement/queued attachment are implemented by T051–T058;
mesh/camera adapters are implemented by T059-T069; Level-v3 decoding/composition
and host cooking are implemented by T070-T079. T080-T085 add explicit v3 authoring/migration and project codec checker integration.
Production/device delivery remains later work. The general two-implemented-consumer gate for other
shared extraction remains binding.

## Accepted component target (ADR-0027; implementation pending)

GameFramework owns PlayComponent, checked refs/borrows, immutable PlayObject
ownership, composition and dispatch. PlayComponent and PlayObject are sibling
native Object types in the existing session ObjectTable. SceneFramework owns
Level-v3 codecs and charged prepared configuration; WorldLevelTool owns host
parsing/cooking/explicit migration. Concrete user components stay in Projects.

World retains technical slots, transforms, drawable data and extraction. The
reserved @root borrows the owner's Entity; other scene components own separate
Entities and behavior components own none. Scene attachment never transfers
ownership. Checked KeepWorld is a technical World operation with atomic TRS/shear
rejection; old SetParent remains local-preserving. No World:Object stage 3 follows.

EngineRuntime keeps its phases and native release safe points; component cohorts
run at the existing managed OnTick boundary. Mesh/camera adapters translate to
existing render values/ViewpointDesc. Renderer never traverses components and L3
receives no component/Level pointer. No new module edge or Forge capability is
introduced. Lifetime/resource details are in [gameplay](Contracts/gameplay-lifecycle.md),
[Level management](Contracts/level-management.md) and the
[resource profile](../Validation/resource-budgets.md).
Platform becomes a module only when a second consumer justifies it.

Unreal supplies layering/vocabulary as a [reference](06-architecture-references.md),
never UObject/GC machinery. Scope and platform evidence are in [validation](../Validation/README.md).
