# Runtime Layers

## Status

- Maturity: **accepted** — approved by the repository owner on 2026-08-15; this is the placement authority for "which layer does this responsibility belong to"
- Scope: repository-wide
- Last reviewed: 2026-08-15
- Related: [01-architecture-overview.md](01-architecture-overview.md), [02-module-map.md](02-module-map.md), [03-dependency-rules.md](03-dependency-rules.md)

## Why this document exists

`01-architecture-overview.md` divides the repository into three **product areas**
— Engine, Framework, Projects. That division answers "which folder does this
build target live in". It does not answer "which layer does this
*responsibility* belong to", because the Engine product area contains three
distinct layers with different lifetimes and different dependency directions.

Conflating them has already produced wrong designs twice while planning feature
006: render-scene extraction was placed in the game project, then in the gameplay
framework. Both are wrong, and neither error was catchable from the module map
alone.

This document names the layers, maps every existing module onto them, and gives
a placement procedure. It follows the layered model in Unreal Engine's
architecture — used as a reference, never as a porting target, per
[ADR-0008](Decisions/0008-handle-based-entity-core.md).

## The layers

Lowest to highest. A layer may depend **downward** only — compile and link
direction, with exactly one sanctioned exception, recorded in the rules below.

```text
┌──────────────────────────────────────────────────────────────┐
│ L7  GAME                          Projects/Sandbox           │
│     game-specific rules, content, configuration              │
├──────────────────────────────────────────────────────────────┤
│ L6  GAMEPLAY FRAMEWORK            Framework/                 │
│     PlayObject / PlayWorld / PlayGame (accepted target)     │
├──────────────────────────────────────────────────────────────┤
│ L5  WORLD RUNTIME                 Engine/.../World           │
│     the simulation container: World, entity, component,      │
│     transform hierarchy, world subsystems, and the bridges   │
│     that push simulation data down into engine services      │
├──────────────────────────────────────────────────────────────┤
│ L4  APPLICATION RUNTIME           Engine/.../EngineRuntime   │
│     session lifetime, world slot, frame phases, the game     │
│     contract, diagnostics                    + Programs/Launcher │
├──────────────────────────────────────────────────────────────┤
│ L3  ENGINE SERVICES               GraphicsRHI, ForgeBackend, │
│     rendering, asset, physics, audio, navigation, network    │
│     — consumed by L5, never aware of it     RenderCore, Renderer │
├──────────────────────────────────────────────────────────────┤
│ L2  OBJECT RUNTIME                Engine/.../ObjectRuntime   │
│     typed objects with one generation-checked identity, an   │
│     explicitly owned object table, class-level type and      │
│     construction by name. No GC, no reflection (ADR-0011).   │
├──────────────────────────────────────────────────────────────┤
│ L1  CORE                          Engine/.../Core            │
│     result types, diagnostics, build config, math gateway    │
├──────────────────────────────────────────────────────────────┤
│ L0  FOUNDATION / PLATFORM         Engine/Foundation/TheForge │
│     The Forge, OS, window, GPU API                           │
└──────────────────────────────────────────────────────────────┘
```

**L3 sits beside L5 as much as below it.** Rendering, physics, and audio are not
owned by the simulation and are not part of the gameplay framework. The
simulation *calls down into* them. This is the rule that both earlier 006
designs violated.

## Product area is not layer

| Product area | Contains layers |
|---|---|
| `Engine/` | L0 Foundation, L1 Core, L2 Object Runtime, L3 Engine Services, L4 Application Runtime, L5 World Runtime |
| `Framework/` | L6 Gameplay Framework |
| `Projects/` | L7 Game |

One product area, several layers. "It is in Engine" is not an answer to "which
layer does it belong to".

## Current module placement

| Layer | Module | State |
|---|---|---|
| L7 | `Projects/Sandbox`, `Projects/ContentValidation` | independent Legacy and managed PlayObjects consumers implemented |
| L6 | `Framework/Source/GameFramework` | ADR-0024 implemented: PlayObject/PlayWorld/PlayGame, fixed application arena and private session adapter |
| L6 | `Framework/Source/SceneFramework` | implemented cooked World/Level semantics, explicit codecs and charged plans; other siblings remain planned |
| L5 | `Engine/Source/Runtime/World` | entity identity, transform, hierarchy, deferred release. **No component model yet.** |
| L4 | `Engine/Source/Runtime/EngineRuntime` | session/surface state, `WorldContext`, nine frame phases, `IGameInstance`/source, ready and checked cleanup, diagnostics |
| L4 | `Engine/Source/Programs/Launcher` | the one production entry, private foundation host |
| L3 | `Engine/Source/Runtime/GraphicsRHI` | engine-owned GPU contracts |
| L3 | `Engine/Source/Runtime/ForgeBackend` | private translation to The Forge |
| L3 | `RenderCore`, `Renderer` | implemented residency/observations, draw submission and packet/fence lifetimes |
| L3 | `Asset` | implemented cooked payloads, scoped asynchronous requests and bounded storage |
| L3 | `PhysicsCore`, `AudioCore` | planned, no source |
| L2 | `Engine/Source/Runtime/ObjectRuntime` | `ObjectId`, `Object`, `ObjectTable` (owned and registered modes, deferred and immediate destruction), `ClassInfo` with `Cast`/`IsA`, `ClassRegistry`. Filled by ADR-0011 stages 1 and 2. **No garbage collector.** |
| L1 | `Engine/Source/Runtime/Core` | result, diagnostics, build config, `Math.h` gateway |
| L1 | `Engine/Source/Runtime/Application` | contract types only (`FrameTime`, `InputSnapshot`, …) |
| L0 | `Engine/Foundation/TheForge` | pinned upstream submodule |

## Dependency rules between layers

These rules govern **compile and link** direction. Call direction is separate:
control may flow upward through a callback contract that the *lower* layer
owns. That happens in exactly two places, both named in rule 5.

1. A layer depends **downward** only. Never sideways into a sibling's private
   implementation, never upward. Rule 2 records the single exception.
2. **L4 → L5 is the one sanctioned upward compile edge.** `EngineRuntime` owns
   the world slot and sequences `World`; an owner must see what it owns, and
   because the owner outlives what it owns, the owner sits lower in a
   lifetime-ordered stack. The reverse is forbidden: `World` never depends on
   `EngineRuntime`.
3. **L5 may call down into L3.** The simulation pushes render, physics, and audio
   data into the services that consume it. This is how Unreal's
   `UPrimitiveComponent` reaches `FScene`, and it is the direction JetEngine
   uses.
4. **L3 must never depend on L5, L6, or L7.** A renderer that can see the
   simulation is a renderer that cannot be threaded, replaced, or tested
   headless. Constitution's "Renderer MUST consume extracted render-scene data"
   is this rule.
5. **L4 sequences — inside the callbacks the foundation hands it.** The Forge
   drives the outermost loop through the launcher's private `IApp` host: it
   decides when `Update` and `Draw` run — and therefore when L4's `Tick` and
   `RenderFrame` are invoked — when a device reset ends a session, and when a
   surface dies. Within those callbacks L4 owns *when* — frame phases, world
   transitions, session state — and owns the buffers that cross phases; it does
   not simulate and it does not render. The same inversion repeats one layer
   up: L4 calls the game through `IGameInstance`, a contract L4 owns and a
   higher layer implements. In both places the compile edge points down and
   only the call points up. Logic belongs to the layer that owns the concept.
6. **L6 builds on L5; L5 knows nothing of L6.** Gameplay vocabulary — actor,
   pawn, controller, game mode, camera — is reserved for L6 and is mechanically
   rejected inside L5 by `Tests/Architecture/verify-world-vocabulary.ps1`.
7. **L7 may consume L5/L4 public contracts directly**, preserving Legacy
   consumers alongside ADR-0024's opt-in PlayObjects composition. Shared
   gameplay support moves into L6 only after two implemented project consumers
   demonstrate its need, per the Constitution.
8. L1 depends on nothing but the standard library and the exact pinned math
   header through its gateway (ADR-0006).

## Placement procedure

### Accepted Feature011 placement extension

[ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md), accepted
2026-11-02, places PlayObject's five hooks, checked PlayWorld facade, PlayGame,
bounded logical queues, application arena and the private IGameInstance adapter
in L6. Concrete mover/target behavior and ordinary managers stay in L7. Neither
the facade nor its application source owns another simulation World.

L4 owns the generic source, ready/checked-close/checked-shutdown seats, retained
candidate sequencing and the native release gate. Bootstrap singly owns the
source across sessions; the source owns fixed validation storage. Values borrow
that root, with no RC or global resolver. Close clears pointers before reuse;
the explicit application-root borrow boundary ends supported view use.

L2 owns generic admission/request checks only, with Core-only dependencies and
unchanged ClassInfo/ObjectId layouts. L3 owns qualified read-only render-content
observations and existing cache/fence lifetimes; it cannot include the L4 game
query interface. L5 retains unchanged native entities/transforms/extraction and
has no gameplay lifecycle/provider. [Feature011 tasks](../../specs/011-playobject-lifecycle/tasks.md)
track executed acceptance of the implemented source.

### Accepted Feature012 placement extension (implemented)

[ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md) was accepted
2026-11-03. A Level is an L5 World-owned technical group with entity membership,
generation and extraction eligibility; it is not an L2 Object or another World.
L4 sequences native Level operations, deferred startup and safe-point scope close.
L6 GameFramework owns checked PlayLevel access and selective managed dispatch;
SceneFramework owns saved composition, codecs and prepared configuration/plans.
The optional provider seam belongs to GameFramework's public Host contract; its
implementation calls downward without including the private session adapter.

L3 owns definition bytes/catalog envelopes and technical residency/packet/fence
obligations, never Level semantics or native Level handles. Framework host tools
own private TOML/INI parsing and definition cooking. L7 owns config, concrete
codecs/content and two independent prototype implementations. The application
source owns the charged plan pool and outlives sessions/providers/borrowed views.
The exact Foundation roles, no-RC/no-GC policy and existing runtime identity
layouts remain unchanged. World:Object stage3 remains deferred.

Initial saved startup, semantic codecs, host tools and publication are implemented
under this placement. Additive requests and selective close now preserve the playing
World; session-only recovery, acknowledged cancellation, data-only preload and
selective resource reclamation are implemented. Physical/OS-window-loss acceptance
remains separate from native/Windows/MuMu observations. Eager profiles
keep their current root-Level compatibility path; generic extraction requires
both concrete project proofs. Logical close is WorldTransition; native release
is DeferredRelease; GPU retirement stays in L3 until real obligations drain.

### Implemented Feature013 placement extension

[ADR-0026](Decisions/0026-level-centric-management.md), accepted by the repository
owner for all affected scopes on 2026-11-05, changes Level-root authoring, facade
and admission policy. Feature012 remains the implemented baseline;
[Feature013 tasks](../../specs/013-level-centric-management/tasks.md) track delivery.

Phases 1-8 implement and verify native root seats, leased Host forwarding, shared
session history, the checked manager, Level-v2 formats/provider, dynamic admission,
guarded production migration and retained preload/presentation on Windows/MuMu.
[Foundation evidence](../../specs/013-level-centric-management/foundation-validation.md)
records the earlier proof/extraction gate; [Phase 8 evidence](../../specs/013-level-centric-management/evidence/us5-preload-presentation.md)
records its later scope. [Final closure](../../specs/013-level-centric-management/closure.md)
now records same-source production/lifecycle acceptance under this placement.

L6 GameFramework owns the single non-owning PlayLevelManager and identical getters,
exact callback epoch/outer issuer/candidate ceilings and managed lifecycle; L6
SceneFramework owns Level main-only opening semantics/codecs/charged preparation.
L4 owns generic tagged root callbacks, fresh-World sequencing, reusable AssetId
admission and the existing one 64-record session history separate from World-table
reset. L5 keeps technical groups and extraction; L3 keeps generic edge validation,
bytes/claims/packets/fences and no native Level handle. Core/identity/Forge roles and
compile directions are unchanged, including the existing L4-to-L5 owner edge.

Operational native callbacks and exact factory/lease forwarding precede independent
Sandbox/ContentValidation v1 proof providers with bounded in-memory entries. No
shared semantic provider/facade/tool extraction precedes both actual proofs. Fixed
proof entries are not themselves full dynamic-admission acceptance. Production
root/version and manager source now implement those later contracts. Sixteen admitted slots, four retained
owners, the existing unique 4 MiB pool and all other aggregate bounds are retained.

### General placement procedure

Ask, in order:

1. **What is its lifetime?** Process → L4. Session/game instance → L4. One world
   → L5. One entity → L5 (component). One frame → the layer that produces it.
2. **Does it interpret what something *means* in a game?** Yes → L6, or L7 if it
   is specific to one game.
3. **Is it a technical capability many consumers need, with no knowledge of the
   simulation?** Yes → L3.
4. **Does it decide *when*, not *what*?** → L4.
5. **Does it belong to the simulation container itself?** → L5.
6. **Is it content — a shader, mesh, texture, level, config?** → L7, owned by
   the project that authored it. Shared engine content goes under
   `Engine/Shaders` only when more than one project needs it.

## Worked placements

These are the questions that were answered wrongly before. Recorded so the same
mistakes are not repeated.

| Question | Layer | Reason |
|---|---|---|
| `RenderScene` snapshot data | L3 `RenderCore` | technical render data, no simulation knowledge |
| View and projection matrix maths | L3 `RenderCore` | render maths, many future consumers |
| The extraction loop, World → `RenderScene` | **L5 `World`** | the simulation pushes down into a service; mirrors `UPrimitiveComponent` → `FScene` |
| Which entities are drawable | **L5** record on the entity | belongs to the simulation container, like a component |
| Which entity is the viewpoint | **L6**, temporarily L7 | a game rule: who the player sees through |
| Field of view, near and far plane | same layer as the viewpoint | parameters of that game rule |
| Drawing commands | L3 `Renderer` | consumes the snapshot only |
| Frame phase order, snapshot buffer ownership | L4 `EngineRuntime` | decides *when*, owns what crosses phases |
| Clip-space and backend quirks | L3 `ForgeBackend/Private` | backend detail, never public |
| The sample triangle's shader | L7 `Projects/Sandbox/Content` | project content |
| `GameMode`, `Pawn`, `Controller` | L6 | gameplay semantics, still unbuilt |

## What this changes

Two statements elsewhere are wrong under this model and are corrected by the
same change that accepts this document:

1. `01-architecture-overview.md` lists **"transform hierarchy and
   scene-to-render extraction"** under Framework responsibilities. Extraction
   moves to L5 (`World`); the transform hierarchy is already there. Framework
   keeps scene *composition* and serialization policy — deciding what a level
   contains — which is gameplay semantics.
2. [ADR-0009](Decisions/0009-render-scene-boundary.md) decision **D2** places the
   extraction loop in the game project. It moves to L5. The game keeps only the
   game rule: which entity is the viewpoint and with what field of view.

## Deliberate gaps

Named so their absence is not mistaken for an oversight.

- **L2 Object Runtime is filled, and it has no garbage collector.** ADR-0011
  put typed objects, one generation-checked identity per object, an explicitly
  owned object table, class-level type identity, and construction from a type
  name at L2 — and stopped there. There is **no garbage collector**, no
  reference counting, no reachability declaration, no strong or weak pointer
  type, no property reflection, no serialization format, and no code
  generation. ADR-0008's rejection of tracing collection is reaffirmed by
  ADR-0011, not narrowed, and now covers L2 as well as L5. Safety comes from
  the handle rather than from a collector: a stale `ObjectId` resolves to null,
  exactly as a stale `EntityId` does. Destruction is explicit and applied only
  at a named safe point, so frame cost stays bounded by what was asked for
  rather than by the size of the live graph. Anything that "needs
  reflection" — an editor, a script VM, save games, level serialization,
  replication — is a new decision, not an extension.
- **No entity is an `Object`.** L2 gives the tiers above it typed objects; L5
  entity storage stays slot-based, contiguous, and free of virtual dispatch.
  ADR-0011 rejected the alternative explicitly.
- **`World` is not yet an `Object`.** ADR-0011 stage 3 makes it one and gives it
  a single identity, and it is gated on having a consumer that references a
  World *through* the object system. Until then `WorldId` survives and
  `EntityId` stays 12 bytes.
- **L6 is implemented for GameFramework and SceneFramework.** Legacy L7 callers
  may still consume L5/L4 public contracts directly; ordinary managed authoring
  uses checked PlayWorld/PlayLevel values without native integration roots.
- **L5 has no component model.** One built-in transform record per entity today.
  A second built-in — a drawable record — arrives with feature 006. A general
  component mechanism stays forbidden until at least two consumers beyond the
  built-ins require it (ADR-0008).
- **No dedicated `Platform` module.** OS access is currently confined to
  `ForgeBackend/Private` and `Launcher/Private/FoundationHost`. A `Platform`
  module at L1 is created when a second consumer needs it.

## References

- Unreal Engine architecture layers, as summarized by the repository owner
  (2026-08-15): the Platform → Core → Object Runtime → Engine Runtime → World →
  Gameplay Framework → Game stack, and the rule that engine services sit beside
  the world rather than beneath the gameplay framework. Consulted for layering
  and vocabulary only.
- [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md) — World ownership at L5, sequenced by L4
- [ADR-0008](Decisions/0008-handle-based-entity-core.md) — the handle-based entity core; why entity storage is slot-based, and the garbage-collector rejection ADR-0011 reaffirms
- [ADR-0011](Decisions/0011-object-runtime-and-owned-object-model.md) — what fills L2, and the L5-to-L2 edge it opens
- [ADR-0009](Decisions/0009-render-scene-boundary.md) — the render boundary; D2 corrected by this document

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

## Implemented P1 source checkpoint (2026-11-01)

RenderCore and Renderer are implemented L3 services. RenderCore owns typed
mesh/material GPU residency over Asset/GraphicsRHI; Renderer owns declared
pipeline/batch submission. EngineRuntime owns AssetSessionService and scope/
completion sequencing. Launcher owns the bounded byte worker and native input
adapter at the accepted private boundary. AssetCooker is a standalone host tool.
These source changes preserve World slot storage/parenting and the same-frame
snapshot; no P2 jobs, publication, retention or gameplay machinery is introduced.

## Accepted P2 ownership (ADR0021-0023)

EngineRuntime/L4 owns bounded work admission/fences and leased publication, with
owner-thread apply and current-thread render consumption by default. Asset/L3
owns captured cooked preparation; World/L5 owns compact placement/visibility
captures and revision-checked apply. Neither calls upward or receives an executor
pointer. RenderCore/L3 owns technical demand/GPU residency pins; Renderer consumes
them without World pointers. Core/L1 owns generic bounded diagnostic values/sinks,
not lifecycle vocabulary or scheduling policy. Launcher owns export/IO and full
bounded evidence witnesses. No render thread, fixed-step loop, ECS, editor or
World:Object stage3 is enabled by this checkpoint.

## Feature012 foundation source checkpoint (2026-11-04)

After T009 concrete project proof, L5 technical Level groups and native qualified
membership are implemented; identity layouts and owner-only safe points remain.
L3 has counted catalogs/generic JETCOOK2 validation and unique residency ownership
with explicit pins. L6 has root PlayLevel access, parent-Level arena/provider seats
and charged source storage. L4 carries default-compatible operation/boot/resource
values and publishes explicit packet pins. Full deferred/managed streaming and
per-Level residency reclamation remain later tasks; Eager behavior remains current.

## Feature012 recovery checkpoint (2026-11-05)

L4 owns bounded World/Level arbitration, cancellation acknowledgement, saved-World
preflight and explicit retained-cleanup retry. L6 exposes session-only status and
AssetId recovery while worldless, enforces candidate/cleanup ceilings and latches
author attempts. SceneFramework preserves committed declarations while it
prepares provisional destination plans in the existing source pool. The old
World remains published through safe preflight failures; no second simulation
World, upward dependency or new Forge role is introduced.

## Feature012 shared-resource checkpoint (2026-11-05)

L4 owns per-Level Asset scope routing and copied resource/reservation statistics.
It sets RenderSceneBuilder's bounded lower-scope table; L5 only emits a technical
ordinal during extraction and retains its existing Core/RenderCore dependencies.
L6 owns resident definition/configuration demands and checked author inspection.
L3 owns typed shared resources, scoped claims, exact generation-qualified packet
pins, serial-qualified retirement and reusable cache slots. No native Level handle
enters a packet or GPU retirement record. Filesystem codec checks remain explicitly
host-only, using the same project registrations rather than constructing gameplay.

## Feature012 preload and presentation checkpoint (2026-11-05)

L4 reconciles the minimum Loaded target and retains an independent preparation
token through plan/cancellation acknowledgement and terminal-history eviction.
L6 SceneFramework retains validated configuration and scoped demands without
constructing gameplay; GameFramework exposes checked preload/status and queued
Level visibility. L5 owns the additional extraction gate, committed at the
existing WorldTransition. Member flags, updates and viewpoint selection remain
independent. This implements accepted ADR-0025 without a new layer, allocator
allowance, parser dependency or native graphics capability.

## Feature013 Phase 3-4 source checkpoint (2026-11-06)

Phase 3 direct-Level v2 startup/tool/boot/closure/provider behavior is verified in
[US1 evidence](../../specs/013-level-centric-management/evidence/us1-startup.md).
Phase 4 implements the L6 invocation-bound manager and identical game/object
getters, verified across the final compiler/platform checkpoint in
[US2 evidence](../../specs/013-level-centric-management/evidence/us2-manager.md).
The accepted target paragraphs above include later work: full replacement/fault
acceptance, dynamic AssetId admission, source migration and final production
resource/lifecycle acceptance remain subsequent tasks. Older foundation-checkpoint
paragraphs are historical and do not override this later source checkpoint.

The manager adds no owner, pool, native public include, Core responsibility or
upward edge. One application arena records the exact outer callback/object issuer;
manager values capture its epoch/qualification/permission ceiling without allocating
validation slots. Candidate intents reuse native staging/history; lookup and
visibility remain restricted to that candidate. Copied Level status reports an
included unadmitted asset as Unloaded without admitting a slot. Dynamic load/preload
of such assets is still a later increment. Existing eager/World-root paths retain
their original identities and semantics; no production content migration is implied.

## Feature013 Phase 5-6 source checkpoint (2026-11-06)

Direct replacement is verified in [US3 evidence](../../specs/013-level-centric-management/evidence/us3-open-level.md).
Dynamic admission/selective-close source and its final verification status are
recorded in [US4 evidence](../../specs/013-level-centric-management/evidence/us4-stream-level.md).
This supersedes the earlier Phase 3-4 delivery limits above; production migration,
P2 preparation/presentation acceptance and final resource workloads remain later.

L4 reuses its sixteen-record membership table and one 64-record session history.
Included AssetIds receive nonwrapping admission rank/generation; native LevelIds
remain separate stored mappings for L6 membership and L3 scope/extraction routing.
Terminal association reclamation waits for native/member/CPU/preparation and staged
intent drain, preserves terminal token outcomes and never retries content itself.
L6 prepares only the requested population/technical demands for streams. World
replacement keeps the session game, closes in reverse admission order with persistent
last and all Stop before Release, and distinguishes safe preflight preservation
from worldless post-close recovery and retained unsafe cleanup. Same-main candidate
opens reserve independent commit/rollback tokens. No new owner, pool, Core/Forge
role, public manager dependency or layer edge is introduced. Native World/Level handles
remain in L4/L6; L3 packets receive only existing technical scope/resource values.
## Feature013 Phase 7 source migration (2026-11-06)

Both project consumers now select Level-root data and use the checked manager for
Level-centric operations, with explicit old World-root compatibility confined to
legacy fixture paths. Session-owned score/cycle data survives fresh main opens;
population references are rebound after each publication. Original authored
World/Common/leaf files and identities are preserved. Host-only migration plans,
real-codec receipts and per-file journals gate source publication and recovery.
This adds no Runtime parser, Core/Forge capability, new pool or dependency edge.
Windows production workloads now observe 120 stream cycles, 12 Worlds and 81
historical visual tuples per project with real packet/fence/upload and exact trim
witnesses. [Migration](../../specs/013-level-centric-management/evidence/migration.md)
and [resource/package evidence](../../specs/013-level-centric-management/evidence/us6-resources-packaging.md)
record current platform status; full P2/final acceptance remains separate.

## Current Feature013 source placement (2026-11-06)

The preceding phase checkpoints are historical; all nine phases now implement and
verify the accepted Level-centric contracts, with [final traceability](../../specs/013-level-centric-management/evidence/traceability.md).
L6 owns retained-config semantics, manager permissions and
managed lifecycle; L4 keeps sequencing and one World; L5 keeps technical groups and
extraction; L3 retains byte/resource/fence ownership independently of logical close.

Final diagnostic probes preserve these owners. FoundationHost alone interprets
debug host controls and invokes actual surface reload/reset/shutdown. The L6
application arena may retain inert expired borrows for negative session-reset
checks in opt-in probe mode, never as an ambient manager. Its existing metadata
reservation accounts for those fields. Projects own their probe-only updating
member and workload state. No Core manager, global current World, L3 Level handle,
parser/native ordinary header, new module/pool or additional upward edge is added.
