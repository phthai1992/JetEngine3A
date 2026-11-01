# 0011: Add an L2 Object Runtime, make World an engine object with one identity, and keep entity storage slot-based

- Status: Accepted
- Date: 2026-08-20
- Decision owners: Core Engine (new `ObjectRuntime` module, `World`, `EngineRuntime`), Framework (`GameFramework`), Projects (`Sandbox`), Launcher, Windows build, Android build, and architecture/test infrastructure owners
- Scope: one new Engine runtime module at layer L2; the `World` public contract, which gains an object base and loses `WorldId`; the `EntityId` layout, which widens from 12 to 16 bytes; `EngineRuntime::GameWorldId()` and the launcher's world diagnostics; the `DeferredRelease` frame phase, which gains a second producer and a pinned internal order; `WorldTransition`, which is declared a second safe point; the L2 row, the L5 dependency rules, and the "Deliberate gaps" section of `09-runtime-layers.md`; the Engine module table in `02-module-map.md`; both authored build manifests
- Layer placement: governed by [09-runtime-layers.md](../09-runtime-layers.md)
- Supersedes: one bullet of [ADR-0008](0008-handle-based-entity-core.md), and its `EntityId` correction note — see *What this changes in ADR-0008 and confirms in ADR-0007*
- Superseded by: 0012 for apply/client authority, close capabilities and release admission; 0013 for ObjectId domain/layout

## Approval gate

> Governance gate satisfied: the repository owner approved this ADR for
> every affected-owner scope with the explicit response `duyệt` on
> 2026-08-20. That approval is the recorded review evidence that changed
> this ADR to `Accepted`; implementation may proceed via the implementing
> feature specs. This ADR adds a module, changes two public contracts, and
> changes a public lifecycle phase — three independently listed triggers
> under Constitution principle IV.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core Engine (new `ObjectRuntime`, `EngineRuntime`) | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Engine `World` public contract, including `EntityId` | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Launcher world diagnostics | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Framework (`GameFramework`) | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Projects (`Sandbox`) | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Windows build | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Android build | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |
| Architecture/test infrastructure | Thai Pham (repository owner) | 2026-08-20 | Explicit response `duyệt` after this ADR was presented for review |

> Lineage update 2026-10-31: ADR0012/0013 supersede only the named authority/lifetime and object identity clauses. No GC is introduced. World:Object stage 3 remains deferred; its historical layout is not authorization to widen EntityId now.

## Context

[09-runtime-layers.md](../09-runtime-layers.md), accepted on 2026-08-15, names
eight runtime layers and records that exactly one of them is empty:

> **L2 Object Runtime is empty on purpose.** No `UObject`, no reflection, no
> garbage collector, no code generation. ADR-0008 chose generation-checked
> handles plus a deferred-release safe point instead.

That gap is real and deliberate, but its reason is narrower than the way the gap
is written. ADR-0008 decided the shape of the **entity storage** inside the
Engine `World` — the data on the hottest loop in the engine — and rejected
`UObject` *for that storage* on three grounds: pointer identity without a
collector makes stale references undefined behaviour, virtual dispatch per object
sits on the tick loop, and an engine-tier `Actor` base would pull gameplay
meaning into a module the boundary scanner must keep gameplay-free.

All three arguments are about the *contents* of the World. None of them is an
argument about the `World` container itself, and none is an argument about the
polymorphic object graph a gameplay framework or an asset system manages.

### What exists today

- `World/Public/EntityId.h` — a `{world, index, generation}` value handle of
  three `std::uint32_t`, structurally the same idea as Unreal's
  `FWeakObjectPtr` (object index plus serial number). The identity keeps nothing
  alive, and a stale identity is a checked rejection rather than undefined
  behaviour.
- `World/Public/WorldId.h` — a 64-bit `WorldId`, process-wide monotonic and
  never reused, issued by `WorldContext::NextProcessWorldId()`. Its low 32 bits
  become `World::worldTag_` and are stamped into every `EntityId`. The same
  header declares `WorldGeneration`, a separate counter that advances once per
  successfully opened World.
- `World` is a plain C++ class with no base, owned by `WorldContext` (L4) as a
  `Core::Owned<World>`, created and destroyed only in the `WorldTransition`
  frame phase per [ADR-0007](0007-engine-owned-world-lifetime.md).
- `WorldId` leaves the module in exactly one shape: `EngineRuntime::GameWorldId()`
  returns it as a `std::uint64_t`, and the launcher's
  `FoundationHostLifecyclePolicy` records it in `world.open` diagnostics.
- `Framework/Source/GameFramework` holds a `README.md` and no source. L6 has
  never been built.
- No common object base, no runtime type identity, no object table, and no way
  to construct a type from a name.

### What Unreal actually does, and where JetEngine differs

`UWorld` is a `UObject`. So is `AActor`, and so is `UActorComponent`. But the
data the renderer consumes is **not**: `FScene` and `FPrimitiveSceneProxy` are
plain structs, populated by pushing transforms down out of the object graph.

JetEngine's per-entity slot storage — the transform record, the drawable flag,
and the linear pass in `World::ExtractRenderScene` — corresponds to *that flat
half*, not to `AActor`. Read that way, JetEngine is not sitting below Unreal's
object tier; it is **missing the object tier that sits above its flat storage**,
and it is missing an object identity on the container itself.

Unreal also has exactly **one** identity per object, `{ObjectIndex,
ObjectSerialNumber}`. It needs no second one because it has no entity tier: an
actor reference is a pointer or a `TWeakObjectPtr`, and it embeds no world tag —
you reach the world through `GetWorld()`. JetEngine's compact, self-validating
`EntityId` is a capability Unreal lacks, and the world tag is the price of it.

The repository owner stated on 2026-08-20 that `World` is an engine object and
should be modelled as one, and that the layers should be used the way Unreal
uses them. This ADR implements that reading in the half where it is true — the
container and the tiers above it — while keeping the flat half flat, which is
what Unreal also does.

### The constraint that shapes the memory model

The repository owner stated the product direction on 2026-08-20: **JetEngine will
have no editor and no scripting language.** Objects are constructed from code and
from configuration. Offline tooling may be written to inspect configuration or
open a simple scene, and such a tool is a separate program under
`Engine/Source/Programs/`, not a runtime capability.

That constraint decides more than it first appears. In Unreal, the garbage
collector is not the goal — it is a *consequence*. `UObject` exists to serve the
editor, Blueprints, transactions, hot reload, and property replication, all of
which require **property-level reflection**; once every object reference is
already described by reflection data, tracing collection is the natural next
step. JetEngine has none of those consumers and refuses reflection, so adopting
the consequence without the cause would be building the most expensive and most
error-prone half of the system for benefits that do not apply here.

An earlier draft of this ADR proposed a tracing mark-and-sweep collector. It was
withdrawn before review on the strength of the argument in *Rationale*, and the
option is preserved in *Considered options* so the reasoning survives.

## Decision drivers

- `World` is an engine object and its contract should say so; a gameplay tier
  should reference it the same way it references anything else.
- **One object should have one identity.** Two identities on the same object is a
  standing invitation to compare the wrong one.
- A gameplay tier needs typed, polymorphic objects with stable identity; entity
  slots provide identity without type.
- Configuration must be able to name a type and get an instance.
- Stale references must remain checked rejections, not undefined behaviour, in
  the new tier exactly as they are in the old one — including across a world
  transition, which is the case `EntityId`'s world tag exists for.
- Entity storage must keep the properties features 005 and 006 rely on:
  contiguous slots, no virtual dispatch per entity, no allocation during `Tick`,
  and an extraction pass that reads storage linearly.
- **ADR-0007's World lifetime rule must survive intact.** A World is created and
  destroyed only in `WorldTransition`, before `Tick`, so that every later phase
  in the frame sees a consistent World.
- An object must never outlive something it holds a borrow on.
- Frame cost must stay deterministic. There is no editor to absorb a pause and
  no managed heap already imposing one.
- No hidden global state, and no header-parsing code generator.

## Considered options

### A. The memory model

1. **Explicit single ownership, with destruction deferred to a safe point and
   every reference a generation-checked handle.**
2. Tracing mark-and-sweep collection at that same safe point — the Unreal shape.
3. Intrusive reference counting plus weak handles.
4. Status quo: no object tier at all.

### B. Runtime type identity

1. **A hand-declared `ClassInfo` chain installed by a macro pair, plus a
   name-keyed registry with an optional factory.**
2. C++ `dynamic_cast` and `typeid`.
3. A header-parsing code generator, the UHT equivalent.

### C. Where the object table lives

1. A process-wide global array, the `GUObjectArray` shape.
2. **An `ObjectTable` instance owned by `EngineRuntime` and passed explicitly.**
3. One table per `World`.

### D. How far the object model reaches

1. Gameplay and asset objects only; `World` and entity storage both untouched.
2. **`World` is an `Object`; entity storage stays slot-based.**
3. `World` and every entity are Objects — the plain `AActor` model.

### E. Who owns the World, once it is an Object

1. `ObjectTable` owns it like any other object.
2. **`WorldContext` keeps ownership; the table only names and types it.**

### F. How the World's identity reaches entity handles

1. Keep `WorldId` as a separate never-reused 32-bit tag alongside the World's
   `ObjectId`, giving the World two identities.
2. **Widen `EntityId`'s world field to carry the World's full `ObjectId`
   (`{index, generation}`), and delete `WorldId`.**
3. Drop the world tag from `EntityId` entirely, as Unreal does.

## Decision

**A1, B1, C2, D2, E2, F2.**

### The module

A new Engine runtime module `Engine/Source/Runtime/ObjectRuntime`, namespace
`JetEngine::ObjectRuntime`, placed at **L2 Object Runtime** — the layer
`09-runtime-layers.md` reserved and left empty. It is named after the layer
rather than after `CoreUObject` so the vocabulary stays JetEngine's.

| May depend on | Must not depend on |
|---|---|
| `Core` (L1), including the `Core/Public/Math.h` gateway | every module above it: `World`, `EngineRuntime`, `GraphicsRHI`, `RenderCore`, `Renderer`, `ForgeBackend`, any Framework module, any project |

`World` (L5) **may** depend on `ObjectRuntime` (L2). That edge points downward
and needs no exception; the earlier draft of this ADR banned it as policy, and
the ban is withdrawn.

### Safe points

Object destruction is applied only at a **safe point**: a moment in the frame
when nothing is traversing object or entity storage. There are exactly two, and
both already exist:

| Phase | Runs | Applies |
|---|---|---|
| `WorldTransition` | before `Tick` | World creation and destruction (ADR-0007), and the immediate destruction described below |
| `DeferredRelease` | after `Tick`, before `Extract` | the ordinary pending-destroy flush |

`Extract`, `Render`, and `Present` are never safe points, because they read state
that must not change under them.

### Stage 1 — identity, table, base class

- `ObjectId { std::uint32_t index; std::uint32_t generation; }`, generation `0`
  meaning invalid, with the same observation-only semantics `EntityId` has: the
  identity keeps nothing alive, and a stale identity resolves to null. Because
  the generation advances on every release, `{index, generation}` is unique over
  the life of the process.
- `class Object` — virtual destructor, non-copyable, non-movable, knows its own
  `ObjectId`, which the table assigns.
- `class ObjectTable`, with **two registration modes**:
  - **Owned** — `Create<T>(args...)` allocates and owns the instance as
    `Core::Owned<Object>`, and destroys it at a safe point.
  - **Registered** — `Register(Object&)` and `Unregister(ObjectId)` record
    identity and type for an instance whose lifetime is owned elsewhere. The
    table stores a non-owning pointer. The external owner must `Unregister`
    before destroying, and `Unregister` takes effect immediately.

  Both modes increment the slot's generation on release, so a stale `ObjectId`
  is rejected identically whichever mode produced it. The two modes exist
  because JetEngine has real owners; Unreal needs no such distinction only
  because its collector owns everything.
- **Every reference between objects is an `ObjectId`**, validated on use. There
  is no strong pointer type and no weak pointer type, because with explicit
  ownership the distinction has nothing to express.
- Two destruction operations, not one:
  - `Destroy(ObjectId)` records a request, applied at the `DeferredRelease`
    flush. This is the default and the only form ordinary code should use.
  - `DestroyImmediate(ObjectId)` destroys at once. It is **legal only inside a
    safe point**, and it exists for one situation: an owner must destroy what it
    owns *before* a dependency those objects borrow disappears in that same
    phase. Its only anticipated caller is the world-closing path described under
    *Constraints on the future L6 object layer*. Using it outside a safe point is
    a defect, not a style choice.
- The pinned internal order of `DeferredRelease`:

  ```text
  DeferredRelease:
    1. ObjectTable::FlushPendingDestroy()            (new)
    2. WorldContext::FlushCurrentWorldRelease()      (existing)
    3. WorldContext::SettleCurrentWorldTransforms()  (existing)
  ```

  A gameplay object destroyed in step 1 releases the entity it owns from its
  destructor, and that release is a *request* on the World; putting object
  destruction first lets step 2 apply it in the same frame. Step 3 must stay last
  because the World must be fully settled before `Extract` reads it.

### Stage 2 — class-level type identity and construction by name

- `struct ClassInfo` carrying a name, a parent pointer, a size, and an optional
  factory function pointer. The factory is null for classes that are not
  constructible from configuration — `World` is one of them.
- A macro pair — `JET_OBJECT_BODY(ThisClass, ParentClass)` in the declaration
  and `JET_OBJECT_IMPL(ThisClass, ParentClass)` in the definition — installs
  `Super`, a `StaticClass()` returning a function-local static `ClassInfo`, a
  `GetClass()` override, and the factory where one applies.
- `Cast<T>` and `IsA<T>` walk the parent chain comparing `ClassInfo` addresses.
- `ClassRegistry` maps a name to a `const ClassInfo*`, so configuration naming
  `"PlayerPawn"` resolves to a class and `ObjectTable` can construct it.
- **Class-level identity only.** No property table, no field registration, no
  serialization format, no replication. A class that loads from configuration
  parses its own configuration in a hand-written function.

### Stage 3 — `World` becomes an engine object with one identity

- `class World final : public ObjectRuntime::Object`, declaring
  `JET_OBJECT_BODY(World, Object)` with a null factory.
- `WorldContext` keeps ownership exactly as ADR-0007 specifies: it holds the
  `Core::Owned<World>`, and it creates and destroys the World **only** in
  `WorldTransition`. On creation it calls `ObjectTable::Register` immediately;
  before destruction, in the same phase, it calls `Unregister`.
- **`WorldId` is deleted.** `WorldContext::NextProcessWorldId()` and
  `World::worldTag_` go with it. The World's only identity is the `ObjectId` its
  `Object` base carries.
- **`EntityId` widens from 12 to 16 bytes**, its world field becoming the
  World's full `ObjectId`:

  ```cpp
  struct EntityId final {
      ObjectRuntime::ObjectId world;  // the issuing World's object identity
      std::uint32_t index;            // slot index inside that World's storage
      std::uint32_t generation;       // occupancy of that slot
  };
  ```

  The full `ObjectId` is required, not just its index: table indices come from a
  free list and **are** reused, so a bare index would name two different Worlds
  over a process lifetime and silently revalidate an `EntityId` retained across a
  world transition — exactly the fault the world tag exists to prevent. The
  generation half is what restores the never-reused property `WorldId` provided.
- `World::FindAliveSlot` keeps its four checks in the same order, comparing
  `id.world` against `Id()` instead of against `worldTag_`.
- **The private storage layout is adjusted in the same change so the slot does
  not grow.** `Math::Transform` is 48 bytes and `Math::Mat4` is 64 under both
  the SSE and NEON paths, which leaves `TransformRecord` three spare tail
  bytes today and the widening needs four. The `dirty` flag therefore moves
  out of `TransformRecord` and joins `alive`, `pendingDestroy`, and
  `drawable` in `EntitySlot`, where per-slot flags already live. The record
  then ends exactly on 128 bytes and `EntitySlot` stays at 144. Both structs
  are private to `World`, so this is a layout change and not a contract
  change.
- **A World must be registered before it creates any entity**, because
  `CreateEntity` stamps `Id()` into the handle it issues. `WorldContext`
  registers immediately after construction, so this is an assertion, not a
  runtime path.
- `WorldGeneration` survives unchanged — it counts successful world openings and
  is not an identity. It moves into `World.h` when `WorldId.h` is deleted.
- `EngineRuntime::GameWorldId()` keeps its `std::uint64_t` signature and returns
  the World's `ObjectId` packed into 64 bits, still returning `0` when there is
  no World. The launcher's `world.open` diagnostics need no shape change.
- Entity storage is **not** affected: slots stay slots, no entity becomes an
  `Object`, and `ExtractRenderScene` keeps reading storage linearly and keeps
  packing its one-way identifier from index and generation only.

### Constraints on the future L6 object layer

These are decided here because they are consequences of this decision, and
recording them now is cheaper than rediscovering them. Building L6 remains
unauthorized by this ADR.

1. **An Actor's lifetime is bound to the World it has an entity in.** This is
   Unreal's rule — an actor belongs to a level, and closing the level destroys
   it. When a World closes, its actors are destroyed **first**, inside the same
   `WorldTransition` phase, using `DestroyImmediate`. They may not go through the
   `DeferredRelease` queue, because that flush runs *after* the World is already
   gone and after a `Tick` those actors must not see.
2. **Because of rule 1, an Actor may hold a borrowed `World&`** for its whole
   life. The borrow is sound by construction: the borrowed object outlives the
   borrower. Without rule 1 an Actor would have to resolve its World through the
   table on every call.
3. **Exactly one owner destroys an entity.** The Actor that created an entity
   destroys it in its destructor, and nothing else may call
   `World::DestroyEntity` on it. An entity destroyed behind an Actor's back
   leaves the Actor alive with a dead handle: every forwarded call then returns
   `false`, which is safe but confusing to debug.
4. **A component with its own placement owns its own entity**, and component
   attachment maps onto `World::SetParent`. There is one hierarchy — the entity
   hierarchy — not a component tree kept in sync with it.
5. An Actor without a spatial presence — a game mode, a game state, a manager —
   owns no entity, exactly as `AGameModeBase` has no meaningful transform.

### What is deliberately not adopted

- **No garbage collector.** ADR-0008's rejection of tracing collection is
  reaffirmed, not narrowed, and now applies to L2 as well.
- **No `ObjectPtr`/`WeakObjectPtr` split and no `CollectReferences`.**
- **No property reflection and no code generation.**
- **No `Object` per entity.** Entity storage stays slot-based; option D3 is
  rejected.
- **No global object array.** The table is owned by `EngineRuntime` and passed
  explicitly; a test constructs its own.
- **No object names, outers, or packages.** An optional debug name may exist for
  diagnostics; it carries no lookup or ownership meaning.
- **No `std::shared_ptr`.** `ObjectId` is a generation-checked handle under
  convention 1 of `03-dependency-rules.md`; owned objects sit under convention 2.
- **No per-object virtual `Tick`.** `World::Tick` is unchanged.
- **No change to World lifetime.** Creation and destruction stay in
  `WorldTransition`, owned by `WorldContext`.

### What this changes in ADR-0008 and confirms in ADR-0007

| Statement | Source | Status after this ADR |
|---|---|---|
| "No `UObject`-style common base class, no reflection system, and no header code generation." | ADR-0008 | **Narrowed.** The base-class ban now applies to **entity storage**, not to the `World` container, which becomes an `Object` with class-level identity. Property reflection and code generation remain forbidden everywhere. |
| "`EntityId` ships as three 32-bit fields — `world`, `index`, `generation` … The world tag makes that a checked rejection for four bytes." | ADR-0008's correction note | **Superseded.** The tag becomes the World's full `ObjectId`, and the handle costs four bytes more. The *reason* for the tag is unchanged and is the reason the full identity is needed rather than a bare index. |
| "No garbage collector." | ADR-0008 | **Unchanged and reaffirmed**, now covering L2 as well as L5. |
| Handle-based entity core, generation-checked identity, private slot storage | ADR-0008 | **Unchanged.** |
| "No per-object virtual `Tick` at the engine tier." | ADR-0008 | **Unchanged.** |
| "No generic component system yet." | ADR-0008 | **Unchanged.** This ADR adds no component mechanism. |
| A World is created or destroyed only by `WorldContext`, only in `WorldTransition` | ADR-0007 | **Confirmed unchanged**, and option E2 exists specifically to keep it. |

The generic-system rule in `07-implementation-sequencing.md` deserves a direct
answer rather than an exemption, and the honest answer is that stages 1 and 2
must ship together. **Stage 1 alone has no consumer but stage 2.** An object with
no type is indistinguishable from an entity slot, and nothing would have a reason
to hold one. Stages 1 and 2 together do have a real consumer — a project
constructing a configured type by name, destroying it, and observing a clean
teardown. Stage 3 is a second, independently reviewable feature with its own
consumers: `WorldContext`, the launcher diagnostics, and every existing World
test.

## Rationale

**D2 over D1.** `World` is an engine object with a lifetime, a type, and
consumers above it; modelling it as a bare C++ class with a bespoke identity was
an accident of build order, not a decision. Unreal makes `UWorld` a `UObject`
for the same reason, and the layer rules already permit the edge — L5 to L2
points downward.

**D2 over D3.** D3 is the plain `AActor` model: no entity tier, the World holds
objects directly. It is what Unreal does at the gameplay tier, and it is also
where Unreal's actor tick is slowest — the reason Mass Entity exists. Adopting
it would put a vtable and a heap allocation on every entity, replace the
contiguous transform array with pointer chasing, and force `ExtractRenderScene`
— built by feature 006 and refined by 007 — to be rewritten against a graph.
Unreal itself does not put its render data there. D2 takes the half of Unreal's
model that is about identity and type, and leaves the half that is about hot data
in the flat form Unreal also uses.

**E2 over E1.** If `ObjectTable` owned the World, destruction would land in
`DeferredRelease` — which runs *after* `Tick` and *before* `Extract`. Every phase
from `Extract` onward would then run against a destroyed World in the frame the
World was closed. ADR-0007 put World transitions before `Tick` precisely so the
whole frame sees one consistent World, and that invariant is worth more than the
uniformity of having one owner for everything.

**F2 over F1.** F1 was this ADR's earlier decision and it was the weaker call.
Two identities on one object means every comparison must first establish which
identity is being compared, and the failure is silent when the wrong one is
chosen. The cost of F2 is real but bounded, and it has now been measured rather
than assumed. With SSE and NEON, `Math::Transform` is 48 bytes and
`Math::Mat4` is 64, so `TransformRecord` today ends at offset 124 inside a
128-byte slot: **three spare tail bytes, and the widening needs four**.
Widening the handle alone would therefore push `TransformRecord` to 144
bytes and `EntitySlot` from 144 to 160 — 11 percent more storage on the
two hottest loops in the engine. Moving the `dirty` flag out of
`TransformRecord` into the flag cluster `EntitySlot` already carries removes
that cost completely: the record lands on exactly 128 bytes with no tail
padding, and the slot stays at 144. `ExtractRenderScene` never reads the
world field at all, and `WorldId` leaves the World module in exactly one
place, `GameWorldId()`, whose signature does not change. The migration is
small and it is smaller now than it will ever be again.

**F2 over F3.** F3 is how Unreal reaches one identity, and it works there because
Unreal has no entity handle to tag. Adopting it in JetEngine would delete the
check that stops an `EntityId` retained across a world transition from hitting an
unrelated entity in the new World — the exact scenario feature 004 exists to
support. That is trading a real safety property for a byte count.

**A1 over A2 — why the collector was cut.** Three arguments, in order of weight.

First, **the ownership shape does not call for it.** Configuration-driven
construction produces a tree, not a graph: a scene owns the objects it names, and
closing the scene destroys them. Tracing collection earns its cost when
reachability is genuinely undecidable locally — which is what an editor, a script
VM, or a Blueprint graph produces. This engine will have none of those.

Second, **safety comes from the handle, not from the collector.** In Unreal the
type that makes a stale reference survivable is `FWeakObjectPtr`, an index and a
serial number; the collector only decides *when* memory is freed. `ObjectId`
already provides that property in stage 1.

Third, **the failure mode is the wrong one to accept.** Without a code generator,
a collector needs a hand-written `CollectReferences` on every class. In Unreal
that hand-written path exists as `AddReferencedObjects`, it is a known bug
source, and it covers a small minority of classes because the generator covers
the rest. Making it the only path puts the most error-prone mechanism in the
system on 100% of classes, and a forgotten field collects a live object — a
silent, delayed, non-deterministic fault. Explicit `Destroy` fails loudly and
locally instead.

A hand-written *configuration schema* function is a different trade and is
acceptable, because it serves loading, validation, and offline tooling at once,
and because getting it wrong produces a load-time error rather than a
use-after-free-shaped one.

**A1 over A3.** Reference counting hides lifetime in the type signature, is
banned engine-wide by `03-dependency-rules.md` for that reason, and cannot
reclaim a cycle without a hand-designated weak side per relationship — the same
manual discipline as A1, plus per-assignment cost.

**A1 over A4.** Doing nothing leaves the gameplay tier with untyped slot
identities, which cannot express polymorphism and cannot be constructed from a
name.

**B1 over B2.** `dynamic_cast` gives a type test and nothing else: no class name
for diagnostics, no parent chain, no factory, and no registry — so it cannot
construct an object from a configuration string, which is the primary consumer.
Its cost also varies by toolchain and it disappears if RTTI is disabled.

**B1 over B3.** A code generator is the largest piece of machinery in Unreal's
object model and the one ADR-0008 was most emphatic about refusing. It needs a
build step JetEngine does not have, and its main payoffs — editor property
grids, replication, transactions — do not exist here.

**C2 over C1.** A global table is more convenient, and incompatible with two
rules this repository already enforces: the ban on hidden global state, and
Constitution principle VI's requirement that every capability be unit-testable
headless, which a process-wide table defeats because two tests cannot hold
independent object graphs.

**C2 over C3.** Assets outlive any single World, and with D2 the World is itself
an entry in the table — a per-World table could not hold it.

## Consequences

### Positive

- `World` is an engine object with a type and **one** identity, which is what the
  owner's mental model already assumed and what Unreal's layering does.
- L6 becomes buildable, and its five hardest lifetime questions are answered in
  advance rather than discovered during implementation.
- Configuration can name a type and get an instance, which nothing in the engine
  can do today.
- Stale references are checked rejections in the new tier, and the cross-world
  rejection `EntityId` provides today is preserved exactly.
- Frame cost stays deterministic: destruction is bounded by what was explicitly
  requested, with no mark phase proportional to the live object graph.
- Entity storage stays flat — no vtable, no barrier, no allocation added to
  `Tick`, `UpdateTransforms`, or `ExtractRenderScene`.
- ADR-0007's frame-consistency invariant survives untouched, and the second safe
  point it already created is now named as one.
- `03-dependency-rules.md` needs no new ownership mechanism.
- One header and one concept are **removed** (`WorldId.h`, `worldTag_`), so the
  net conceptual surface of `World` shrinks even as it gains a base class.

### Negative

- **`EntityId` grows from 12 to 16 bytes**, and its layout is a public
  contract change. It is not free: `TransformRecord` has only three spare
  tail bytes, so holding `EntitySlot` at its current 144 bytes requires the
  `dirty` flag to move out of `TransformRecord` in the same commit. Without
  that move the slot grows to 160 bytes, 11 percent, on the transform and
  extraction loops.
- **Every existing `World` unit test must construct an `ObjectTable`** and
  register the World, because `World(WorldId{30}, 1)` no longer compiles. This is
  a few lines per fixture and it makes the tests more representative, but it is
  real churn across six test files.
- **`ObjectTable` has two registration modes and two destruction operations.**
  `DestroyImmediate` is a sharp tool: legal only at a safe point, and misuse is a
  use-after-free rather than a rejected handle. Its contract must be stated in
  the header and covered by a test.
- **Every owned object must be destroyed by someone.** A forgotten `Destroy` is
  a leak that lives until the table is torn down. This is the cost of cutting the
  collector; the mitigation is the live-count assertion in *Validation*.
- Creation is chattier than Unreal's: `NewObject<T>(table, ...)`.
- Two lifetime models coexist: entity slots released through `World`, objects
  through `ObjectTable`.
- A class that loads from configuration writes its own parsing function; with
  many types this becomes repetitive, and the pressure to solve it with
  reflection will return.

### Follow-up work

- [x] Record affected-owner approval and change this ADR's status to `Accepted`. Approved 2026-08-20.
- [x] After acceptance, open one feature spec covering **stages 1 and 2
      together**, requiring a real consumer in `Projects/Sandbox`: construct an
      object from a configured type name, destroy it, and assert the table
      reports a zero live count after the flush. Stage 1 must not merge bare.
      Done by feature `008-object-runtime-core`: `SandboxConfiguredObject` is
      built by name on world open, used on every tick through its identity,
      released on world close, and `SandboxObjectConsumerTests` asserts
      `AliveCount()` returns to zero after the flush.
- [ ] **Still open.** Open **stage 3** only once it has a real consumer — something that
      references a World *through the object system*, such as configuration
      naming a World or an asset referring to one. It is deliberately not
      scheduled after stage 2: constraint 1 above binds an Actor's lifetime
      to its World, which makes constraint 2's borrowed `World&` sound, so
      even L6 does not need the World's `ObjectId`. Applying this ADR's own
      two-consumer reasoning to stage 3 is the reason it waits. When it does
      open, it covers: `World : Object`, registration in `WorldTransition`,
      the widened `EntityId`, the `dirty` flag move that keeps `EntitySlot`
      at 144 bytes, deletion of `WorldId.h`, and migration of
      `GameWorldId()` and the launcher diagnostics.
- [x] Add the L2 row to `02-module-map.md` and replace the "L2 — intentionally
      empty" row in `09-runtime-layers.md` including its "Deliberate gaps" entry,
      which must keep saying there is no garbage collector. Done by feature
      `008-object-runtime-core`; the module-map row added to the `World` row's
      allowed dependencies was **not** — a `World`-to-`ObjectRuntime` edge is
      stage 3, and `World` is untouched by 008. `EngineRuntime`'s row gained the
      dependency instead, which is the edge that actually exists.
- [x] Add to `03-dependency-rules.md`: `World` may depend on `ObjectRuntime`
      downward, and **no entity may become an `Object`**. No change to its
      pointer conventions or its "no hidden globals, no GC" sentence is required.
      Done by feature `008-object-runtime-core` as hard rules 18–20; the
      `shared_ptr` ban and the "no hidden globals, no GC" sentence stand
      unweakened, and the latter now cites this ADR alongside ADR-0008.
- [x] Record the two safe points in `08-core-lifecycle-design.md`, which today
      names only the deferred-release one. Done by feature
      `008-object-runtime-core`: a new *The two safe points* section names both,
      pins the three-step `DeferredRelease` order, and records that the table
      learns of a safe point only through a scope the L4 session opens.
- [x] Add `ObjectRuntime` and `ObjectRuntimeTests` to both authored build
      manifests and confirm Android arm64 native compilation. Done by feature
      `008-object-runtime-core`; both targets are authored **without**
      `UsesFoundationMath`, and both Android configurations build and link for
      arm64-v8a. The `World` target got **no** edge: that is stage 3, and 008
      changed no file under `Engine/Source/Runtime/World/`. The seven Windows
      and three Android consumers that do use the module name it explicitly,
      because reference lists in these manifests are flat.
- [x] Write `ObjectRuntime/README.md` stating ownership, dependencies, lifetime,
      and invariants. Done by feature `008-object-runtime-core`, with a
      thread-safety section and a *What this module is not* section naming every
      rejected mechanism.
- [x] **Correction, 2026-08-22.** *Safe points* above enumerates the two that
      exist **in the frame**, and 008 implemented exactly those. The session
      also closes a World from two places that are not in a frame —
      `BeginShutdown` and the startup-failure rollback — and did so with no
      scope open and no flush after. Two consequences, both now fixed on the
      session side with no change to this module's shape: the
      `DestroyImmediate` this ADR sanctions for the world-closing path succeeded
      during a world switch and returned `false` at shutdown, leaving objects
      alive past the World they were meant to precede; and the deferred request
      a game records in `OnWorldClosing` was never applied, so **every** clean
      shutdown reached `~ObjectTable` with a live count above zero — making the
      leak guard that replaces the collector trip on every run and therefore
      report nothing.

      **Why this is a correction and not a superseding ADR, under constitution
      principle IV.** The safe-point table above lists *appliers*, and
      `WorldTransition`'s entry is "World creation and destruction". Closing the
      last World applies that same listed thing, reached from a callback instead
      of a phase; no new kind of safe point is introduced, and the property the
      scope asserts holds more plainly there than in either phase, because no
      phase is executing at all. No module is added, no dependency direction
      changes, no public type changes, and no threading rule changes.
      `EngineRuntime::BeginShutdown` keeps its signature and its documented
      meaning. What changes is that this ADR's own stated promise — every owned
      object is released by someone, and a non-zero live count at teardown is a
      leak — begins to hold. The constitution's carve-out for "a private
      refactor that preserves all documented boundaries and contracts" is the
      one that applies; the boundaries are preserved and one contract stops
      being violated. Recorded here, and the subordinate documents that said
      "exactly two" — `08-core-lifecycle-design.md`, `09-runtime-layers.md`,
      `ObjectRuntime/README.md`, and 008's contract C5 — were updated in the
      same change. If the repository owner reads this as a decision rather than
      a defect, this entry is the place to say so.
- [x] **Correction, 2026-08-22.** `~ObjectTable` walked a single snapshot of the
      owned slots. Creating from a destructor is supported — `ReleaseSlot`
      clears the slot before running the destructor precisely so the dying
      object's own slot may be reused — so an object could appear in a slot no
      scan had seen, and be left for the slot vector's own destruction to
      destroy, after the teardown body had returned and every other member was
      already gone. No memory is lost; the destructor runs against a table that
      no longer exists, so any table call it makes is undefined. Teardown now
      re-scans until no owned slot remains. Contract clause C12 was added for
      it.

## Validation

- Headless unit tests in `ObjectRuntime/Tests`:
  - invalid and distinct `ObjectId`s; a stale identity resolves to null;
  - slot reuse increments the generation, and every identity for the previous
    occupancy is rejected — for both owned and registered slots;
  - `Destroy` is a request until the flush, and a second request is a safe no-op
    that still reports true;
  - `Unregister` and `DestroyImmediate` take effect at once and reject the
    identity from that moment, unlike a deferred `Destroy`;
  - the table reports a zero live count after every created object is destroyed
    and flushed — the leak guard the cut collector makes necessary;
  - `IsA`/`Cast` across a three-level hierarchy, including a rejected
    cross-branch cast;
  - an unknown class name fails construction and reports the invalid identity;
  - a class with a null factory cannot be constructed by name.
- Tests in `World/Tests`:
  - a World resolves through the table to itself and `IsA<World>()` holds;
  - a World's `ObjectId` is rejected after the World is unregistered;
  - **two Worlds created in sequence, the second reusing the first's table slot,
    never produce colliding entity identities** — a stale `EntityId` from the
    first is rejected by the second. This is the regression guard for F2 and the
    test that would fail if the world field carried only an index;
  - creating an entity on an unregistered World asserts.
- Static assertions pin `sizeof(EntityId)`, `sizeof(TransformRecord)`, and
  `sizeof(EntitySlot)`, so a future field addition is a deliberate change
  rather than a silent one. They must hold on **both** the Windows/SSE and
  Android/NEON builds, because the sizes above are properties of the SIMD
  math types and are not portable by assumption.
- `FramePhaseOrderTests` is extended to assert the pinned `DeferredRelease`
  order, and that World registration and unregistration happen only in
  `WorldTransition`.
- A test asserts that an object destroyed in the flush, whose destructor requests
  entity destruction, has that entity released in the **same** frame.
- Existing lifecycle tests continue to prove that a World identity survives an
  Android-style surface recreation, now through `ObjectId` rather than `WorldId`.
- Both authored build manifests are read by
  `Tests/Architecture/verify-foundation-boundary.ps1` to confirm `ObjectRuntime`
  declares no edge to any module above it.
- `Tests/Architecture/verify-world-vocabulary.ps1` continues to pass unchanged,
  and the same scan must reject *actor*, *pawn*, *controller*, and *game mode*
  inside `ObjectRuntime`.
- A public-contract compile guard confirms no public `World` operation returns a
  pointer or reference into entity storage — unchanged from ADR-0008 — and that
  `ObjectRuntime` public headers expose no Forge type and no `std::shared_ptr`.
- Android arm64 native compilation of `ObjectRuntime`, `World`, and their tests.

## Revisit conditions

- **A scripting language or an editor is proposed.** This is the condition that
  reopens tracing collection, and it reopens together with property reflection
  and code generation, because in every engine that has one it has all three.
- Save games, level serialization, or network replication is proposed —
  property-level reflection is a new ADR.
- Hand-written configuration parsing becomes repetitive enough to be a real
  maintenance cost — the reflection question reopens on its own merits.
- Leaks appear in practice despite the live-count guard — revisit A1 against A2
  with evidence, not anticipation.
- `sizeof(EntityId)` is measured to cost real frame time — revisit F2 against a
  narrower encoding, not against F3, which trades away a safety property.
- `DestroyImmediate` acquires a caller outside the world-closing path — the
  safe-point rule needs restating, or the new caller is a defect.
- Entity count or per-entity behaviour grows until slot storage is the limiting
  factor — D3 reopens, together with the component-system question ADR-0008
  deferred.
- L6 lands — confirm the five constraints above held, or record where they
  leaked.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md) (principles
  I, III, IV, V, VI)
- [ADR-0007](0007-engine-owned-world-lifetime.md) — World ownership and the
  `WorldTransition` rule this decision confirms, and the safe points it reuses
- [ADR-0008](0008-handle-based-entity-core.md) — the entity core this decision
  leaves intact, the base-class bullet it narrows, the `EntityId` correction note
  it supersedes, and the garbage-collector bullet it reaffirms
- [ADR-0009](0009-render-scene-boundary.md) — the extraction path that must stay
  linear and allocation-free
- [09-runtime-layers.md](../09-runtime-layers.md) — the L2 seat this decision
  fills and the L5-to-L2 edge it opens
- [03-dependency-rules.md](../03-dependency-rules.md) — pointer and ownership
  conventions, used unchanged
- Unreal Engine architecture (external reference only): `UWorld` and `AActor` as
  `UObject`s with a single `{index, serial}` identity, actors owned by the level
  and destroyed with it, `UClass` as class-level identity with a factory,
  `GUObjectArray` as the object table, and `FScene`/`FPrimitiveSceneProxy` as the
  flat render-side representation that is deliberately *not* a `UObject`.
  Consulted for the shape of the object tier and for vocabulary; explicitly not
  consulted for Unreal Header Tool, property reflection, packages and outers, or
  garbage collection.
