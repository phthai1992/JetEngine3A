# ObjectRuntime — L2 Object Runtime

Namespace `JetEngine::ObjectRuntime`. The tier
[09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md)
reserved and left empty until
[ADR-0011](../../../../Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md)
filled it.

This module gives the engine typed objects with safe references, explicit
ownership, and construction from a type name. It is not `CoreUObject`: there is
no garbage collector, no property reflection, no code generation, no strong or
weak pointer type, and no global object array. Those are named in *What this
module is not* below so their absence is not mistaken for an oversight.

## What it owns

| Type | What it is |
|---|---|
| `ObjectId` | A `{index, generation}` value handle. Observation only: holding one keeps nothing alive, and a stale one resolves to null |
| `Object` | The common base. Virtual destructor, non-copyable, non-movable, knows the identity the table assigned it |
| `ClassInfo` | Class-level identity: name, parent, size, and an optional factory. Identity is by address |
| `ClassRegistry` | An explicitly populated name-to-class map, so configuration can name a type |
| `ObjectTable` | The owner and resolver: it hands out identities, answers resolution, records destruction requests, and applies them at a safe point |

## Dependencies

| May depend on | Must not depend on |
|---|---|
| `Core` (L1) — `Core::Owned` from `RuntimeResult.h` | every module above it: `World`, `EngineRuntime`, `GraphicsRHI`, `RenderCore`, `Renderer`, `ForgeBackend`, any Framework module, any project |

The module is authored **without** the foundation math capability in both
authored build manifests, so no foundation include root ever reaches its
command line: it is physically unable to include a foundation header rather
than merely forbidden from doing so. `Tests/Architecture/verify-foundation-boundary.ps1`
checks the manifest edges and the absence of shared ownership in the public
headers; `Tests/Architecture/verify-world-vocabulary.ps1` checks that no
gameplay vocabulary appears here — this tier supplies identity and type, never
what a type means in a game.

## Ownership and lifetime

- **Owned mode.** `Create<T>(args...)` allocates and owns the instance as a
  `Core::Owned<Object>`. The table destroys it at a safe point.
- **Registered mode.** `Register(Object&)` records identity and type for an
  instance whose lifetime is owned elsewhere; the table stores a non-owning
  pointer. The caller's obligation is to `Unregister` **before** destroying the
  instance. `Unregister` takes effect immediately, precisely because the owner
  is about to destroy what it holds. The table cannot detect a violation of
  this order.
- **Every reference between objects is an `ObjectId`**, validated on use.
  `Resolve` returns a **borrow**, valid only until the next operation that could
  release the object — a flush, an immediate destruction, an unregister, or
  table teardown. It must never be stored past the expression that obtained it.
- **An object must not use its own identity inside its constructor.** The table
  stamps the identity after construction returns, so `Id()` yields the invalid
  identity there and becomes valid the moment creation returns.
- The table is owned by the engine session (`EngineRuntime::Impl`), which
  declares it before its World slot so teardown destroys the World first and
  the objects second. A test constructs its own table; there is no ambient one,
  and identities do not cross between two tables.

## Destruction

Two operations, and only one is for general use.

`Destroy(ObjectId)` records a request and returns. The object stays alive and
resolvable until the flush. A repeated request for an object already pending is
a safe no-op that reports success. A request naming an invalid, released, or
foreign identity reports failure and mutates nothing. Destruction applies only
to objects the table owns: a registered instance is released by `Unregister`,
which its own owner calls.

`DestroyImmediate(ObjectId)` destroys at once and is **valid only while a
`SafePointScope` is open**. It exists for one situation: an owner must destroy
what it owns before something those objects borrow disappears in the same
phase. Calling it with no scope open is a defect; the table reports the
rejection rather than corrupting state, and returns `false`.

A safe point is a moment when nothing is traversing object or entity storage.
This module sits at L2 and frame phases live at L4, so the table cannot
identify a safe point itself — the caller declares one by opening a
`SafePointScope`. The table knows only *that* a safe point is open, never where
it is. The engine session opens one in three places: the `WorldTransition` and
`DeferredRelease` phases, and the path that closes a World from **outside** the
frame loop — `BeginShutdown`, and the startup-failure rollback. That third one
does to the last World exactly what `WorldTransition` does to any other, and the
game is given `OnWorldClosing` there the same way, so what it may ask for there
is the same. `Extract`, `Render`, and `Present` are never safe points.

The flush is step 1 of `DeferredRelease`, ahead of the World release flush and
the transform settle, so an object destroyed there that releases entity storage
from its destructor has that release applied in the same frame. The flush walks
by index and re-reads the queue length each iteration, so a request appended by
a destructor is serviced in the **same** flush; it terminates because a slot is
released at most once per occupancy and nothing enters the queue but a request.

The engine session also flushes on the out-of-frame world-closing path, because
no frame follows shutdown. Without that, a release the game requests in
`OnWorldClosing` would never be applied and every ordinary shutdown would reach
teardown with a live count above zero — which would make the leak guard below
useless, since it would trip on every clean run.

## Teardown

`~ObjectTable` destroys the owned objects it still holds, in reverse creation
order within each pass, and leaves registered entries alone — it never owned
those, and their owners are responsible for them.

**A non-zero `AliveCount()` immediately before teardown is a leak.** It is the
guard that cutting the collector makes necessary, and it means something only
because a clean run reaches teardown at zero.

Teardown re-scans until no owned slot remains, because a destructor may
**create**. That is supported: `ReleaseSlot` clears the slot before running the
destructor precisely so the dying object's own slot may be handed to something
that destructor creates. Walking a single snapshot would leave such an object in
the slot vector, and the slot vector is a member — its own destruction would
then destroy that object after the teardown body had returned and after every
other member was already gone. Nothing is lost in memory terms, which is why one
straggler looks harmless; what is wrong is that its destructor runs against a
table that no longer exists, so any table call it makes is undefined. The loop
ends as soon as a pass finds nothing. It does not terminate for a destructor
that creates unconditionally, and no other strategy would either: such a program
has no final object to reach.

## Invariants

- A freshly appended slot starts at generation `1`. **Creation never advances
  the generation; only release does.** That is what makes every identity issued
  for a previous occupancy permanently rejectable.
- Resolution checks index range, then aliveness, then generation, in that
  order, and returns null reading nothing further at the first failure. A caller
  cannot distinguish "never existed" from "released".
- A slot whose generation reaches its maximum is **retired** — never returned to
  the free list — so an identity can never be revalidated. This costs one slot
  after roughly four billion release cycles of that one slot.
- `AliveCount()` counts an object pending destruction as still alive, matching
  the rule `World` uses for entity slots. After everything created has been
  destroyed and flushed it returns zero; that is the leak guard which cutting
  the collector makes necessary.
- Table teardown destroys the owned objects it still holds in reverse creation
  order and leaves registered entries alone — it never owned those.
- `ClassRegistry` is populated **explicitly**. Nothing self-registers through a
  static initializer, so two tests can hold independent registries and
  initialisation order is never a question.
- Registering two different classes under one name is a rejection, not a silent
  replacement. Registering the same class again under its own name is a no-op
  that reports success.

## Thread safety

`ObjectTable` and `ClassRegistry` are **not thread-safe** and have no thread
affinity of their own. The engine drives both from the frame thread. Any future
use from another thread is a new decision, not an allowed use of this contract.

## What this module is not

Named so a reader does not infer them from silence. Each is either deferred by
ADR-0011's follow-up work or rejected by it outright.

- **No garbage collector**, in any form — no tracing collection, no reference
  counting, no reachability declaration, and no `CollectReferences`.
- **No strong or weak pointer type.** With explicit ownership the distinction
  has nothing to express; `ObjectId` already makes a stale reference a checked
  rejection rather than undefined behaviour.
- **No property reflection, no serialization, no replication, no code
  generation.** `ClassInfo` records no per-field information at all — that is
  the line between class-level identity, which this module builds, and property
  reflection, which ADR-0011 rejects. A class that loads from configuration
  parses it in a hand-written function.
- **No `std::shared_ptr`** anywhere in the public headers.
- **No object per entity.** Entity storage stays slot-based and no entity may
  become an `Object`.
- **No global object array**, no ambient table, no hidden global state.
- **No object names, outers, or packages.** A class name is a lookup key for
  construction by name and a diagnostic label; it carries no ownership meaning.
- **No per-object behaviour dispatch** — no tick, no update, no message routing.
- **No gameplay vocabulary.** The gameplay tier's vocabulary is reserved for
  Framework and is excluded from this module, exactly as it is excluded from
  `World`.
- **Stage 3 of ADR-0011 is not here**: `World` does not become an `Object`,
  `EntityId` does not widen, and `WorldId` is not deleted. That waits for its
  own consumer.

## Verification

- `ObjectRuntimeTests` — the module's headless suite: identity semantics,
  owned lifetime and slot reuse, registered mode and the safe-point rule, class
  identity, and construction by name. No graphics device is required by any of
  it.
- `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp` — the
  pinned three-step release order.
- `Projects/Sandbox/Source/Sandbox/Tests/SandboxObjectConsumerTests.cpp` — the
  project consumer: an object constructed from a supplied type name, released,
  and a live count back at zero.
- `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` — every public
  header includable on its own, with the shape of the public types pinned by
  static assertions.
