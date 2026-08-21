# Phase 0 Research: Object Runtime Core

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-08-20

Every finding below was read out of the repository or the pinned foundation, not
assumed. Each records what was found, what it decides, and what it rules out.
No `NEEDS CLARIFICATION` remained after this phase.

---

## R1 — Where the table lives inside the engine session

**Found**: `EngineRuntime::Impl` (`EngineRuntime/Private/EngineRuntime.cpp`) holds
`WorldContext worldContext_;` as a direct member (line 520) and is itself held by
`EngineRuntime` behind a `Core::Owned` impl pointer. The deferred-release phase is
six lines (183-189):

```cpp
EnterPhase(FramePhase::DeferredRelease);
worldContext_.FlushCurrentWorldRelease();
Record("DeferredRelease");
worldContext_.SettleCurrentWorldTransforms();
Record("World.TransformSettle");
ClearPhase();
```

**Decision**: the table is a direct `ObjectTable` member of `Impl`, declared
*before* `worldContext_` so it is destroyed *after* it — the World and its
entities go away before the objects that may hold entity identities. The flush
call is inserted ahead of `FlushCurrentWorldRelease()` with its own `Record`
marker, so the pinned order is observable by the existing diagnostic harness
rather than only by reading code.

**Alternatives rejected**: a `Core::Owned<ObjectTable>` member (no benefit — the
table is never optional and never replaced); construction inside `WorldContext`
(wrong owner: the table outlives every World, `WorldContext` does not).

---

## R2 — How the game reaches the table

**Found**: `GameInstanceContext` (`IGameInstance.h`) already carries
`EngineRuntime& engine`, and its comment says the reference exists "so a game can
request a World transition from inside its own callbacks". `IGameInstance.h`
includes `EntityId.h`, so it already depends on a World public type.

**Decision**: `EngineRuntime` gains one public accessor returning
`ObjectRuntime::ObjectTable&`. The game reaches it through the engine reference it
is already handed. This is an L4→L2 compile edge, downward, needing no exception.

**Alternatives rejected**: adding a table reference to `GameInstanceContext`
(widens a struct that every game sees for a capability most callbacks do not
need); passing the table into each callback (same objection, repeated).

---

## R3 — Enforcing "immediate destruction only at a safe point" from L2

**Found**: `FramePhase` lives in `EngineRuntime/Public/FramePhase.h` at L4.
`ObjectRuntime` sits at L2 and may not depend on it, so the table **cannot** ask
which phase is running.

**Decision**: the table exposes a scoped safe-point marker — an RAII type opened
by whoever is running a safe point and closed when it ends. `DestroyImmediate`
asserts that a marker is open. L4 opens one during `WorldTransition` and around
the deferred-release flush. The table knows only *that* a safe point is open,
never *which* phase it is, so the layer boundary holds and the rule is testable
with no engine session.

**Alternatives rejected**: passing a phase enum down (an upward type dependency,
forbidden); documenting the rule with no enforcement (ADR-0011 requires misuse to
be detectable in a debug build); making every destruction deferred and deleting
the immediate form (removes the operation ADR-0011's L6 constraint 1 depends on).

---

## R4 — Whether the flush can be re-entered

**Found**: `World::FlushPendingRelease` walks `pendingDestroy_` with a range-for
and mutates only slots, never the queue, so it has no precedent for re-entry.
An object destructor, however, can request another object's destruction.

**Decision**: the flush walks by index and re-reads the queue length each
iteration, so a request appended by a destructor is serviced in the **same**
flush. Termination is guaranteed without any iteration cap: an object can be
destroyed at most once and destruction never creates an object, so the live set
strictly shrinks. The queue is cleared only after the walk completes.

**Alternatives rejected**: deferring destructor-issued requests to the next frame
(an owner's dependents would outlive it by a frame, which is the exact hazard
ADR-0011's ordering decision exists to remove); an iteration cap (unnecessary
given the termination argument, and it would convert a correct program into a
reported failure).

---

## R5 — What happens when a slot's occupancy counter saturates

**Found**: `World::EntitySlot` uses a `std::uint32_t generation` that only ever
increments, with no documented behaviour at the maximum. ADR-0011's revisit
conditions require this feature to document it.

**Decision**: a slot whose counter has reached the maximum is **retired** — it is
not returned to the free list, so its index is never issued again. This costs one
slot after roughly four billion release cycles of that single slot and makes
identity revalidation impossible by construction rather than by improbability.

**Alternatives rejected**: wrapping (revalidates every historical identity for
that slot in one step — the precise failure the design exists to prevent);
widening the counter to 64 bits (doubles the identity for a case that retirement
handles for free).

---

## R6 — How a class becomes known to the name registry

**Found**: the repository bans hidden global state
(`03-dependency-rules.md`), and Constitution principle VI requires headless
testability, which self-registering static initializers undermine — two tests
cannot hold independent registries if registration is process-wide.

**Decision**: the registry is an ordinary object, owned by the engine session
beside the table, and classes are registered into it explicitly. Construction by
name takes the registry as a parameter, so a test builds its own registry with
exactly the classes it wants. The declaration macros install class identity and
the factory; they do **not** register anything anywhere.

**Alternatives rejected**: self-registration through a static initializer (hidden
global, undefined initialisation order across translation units, untestable in
isolation); a registry owned by the table (couples "what exists" to "what can be
named", and the table would then need the registry even when nothing is
constructed by name).

---

## R7 — What the architecture scans need in order to cover a new module

**Found**: `Tests/Architecture/verify-world-vocabulary.ps1` scans a hardcoded
`$moduleRoots` list — currently `World`, `RenderCore`, `Renderer` — and its
fixtures under `fixtures/world-vocabulary/roots-*` mimic that layout so the
self-test proves each production root is visited.
`Tests/Architecture/verify-foundation-boundary.ps1` reads both authored manifests
with `Import-PowerShellDataFile` and checks `Includes` and `References` per named
project, using a `$forbiddenRenderReferences` list for the `RenderCore`-to-`World`
ban.

**Decision**: `ObjectRuntime` is added to the vocabulary scanner's `$moduleRoots`
and to its fixture layout, and the boundary scanner gains an `ObjectRuntime`
forbidden-edge list built the same way as the render one. Neither scanner picks up
a new module automatically, so both edits are required work, not optional polish.

**Alternatives rejected**: relying on review to notice an upward edge (ADR-0011
requires the restriction in a form the scans can check).

---

## R8 — Whether the module needs the foundation math capability

**Found**: the Windows manifest marks each project `UsesFoundationMath`, which is
what grants the foundation include root. `Core/Public/RuntimeResult.h` includes
only `<memory>`, `<string>`, `<utility>` — no math. Nothing in stages 1 and 2
handles a transform, a matrix, or a vector.

**Decision**: `ObjectRuntime` and `ObjectRuntimeTests` are authored **without**
the foundation math capability. This is a stronger boundary statement than a
comment: the module physically cannot include a Forge header, because the include
root is not on its command line.

**Alternatives rejected**: granting it for symmetry with neighbouring modules
(would silently permit exactly what Constitution principle II contains).

---

## R9 — What "configured type name" means in this feature

**Found**: nothing in the engine reads a configuration file. The only
configuration-shaped value that reaches a game today is
`WorldDesc { std::string name; std::uint64_t userTag; }`, and
`Projects/Sandbox/Config/` holds only a `README.md`.

**Decision**: the demonstration uses a type name as a **string the project
supplies**, exactly as a configuration file would later supply it, and nothing
more. No file format, no parser, no schema. The spec's assumption already permits
this; recording it here fixes the scope so the task list cannot grow a
configuration system.

**Alternatives rejected**: introducing a configuration file for the
demonstration (a whole subsystem, unauthorised by any ADR, and out of this
feature's scope).

---

## R10 — When an object learns its own identity

**Found**: `World::CreateEntity` builds the identity *after* the slot is prepared
and returns it by value; the entity itself never stores it.

**Decision**: the table allocates the slot, constructs the instance, then stamps
the identity into the `Object` base. An object therefore **must not use its own
identity inside its constructor** — the identity is valid from the moment creation
returns. This is a contract statement, pinned by a test, not an implementation
detail.

**Alternatives rejected**: passing the identity into every constructor (forces
every derived class to thread it through, and the table would still have to
reserve the slot first); a two-phase initialise hook (a whole lifecycle stage for
one field).
