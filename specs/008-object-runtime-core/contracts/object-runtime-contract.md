# Contract: Object Runtime

**Feature**: [../spec.md](../spec.md) | **Plan**: [../plan.md](../plan.md) | **Data model**: [../data-model.md](../data-model.md)

What this module promises to its callers, stated as Constitution principle V
requires: who owns each thing, whether a reference is owned, borrowed, or
transferred, and when it becomes invalid. Every clause below is pinned by a named
test in [../quickstart.md](../quickstart.md).

Module: `Engine/Source/Runtime/ObjectRuntime`, namespace
`JetEngine::ObjectRuntime`, layer **L2**.

---

## C1 — Ownership

| Thing | Owner | Lifetime |
|---|---|---|
| An object created with `Create<T>` | the table | until its destruction request is flushed, or until the table is torn down — including one created *by a destructor during teardown*, which teardown keeps scanning for |
| An object passed to `Register` | **the caller** | the caller's own; the table only names and types it |
| The table | the engine session (`EngineRuntime::Impl`) | the whole session; a test may own its own instead |
| The class registry | the engine session | the whole session |
| A `ClassInfo` | the process | a function-local static; outlives every table and registry |
| An `ObjectId` | nobody | a value; it owns nothing and keeps nothing alive |

There is **no ambient table**. Whoever needs one is handed one. Two tables may
exist at once, and identities do not cross between them.

## C2 — What a resolved pointer means

`Resolve` returns a **borrow**, valid only until the next operation that could
release the object — a flush, an immediate destruction, an unregister, or table
teardown. It must never be stored past the expression that obtained it. The
supported way to hold a reference between objects is an `ObjectId`, resolved each
time it is used.

This is the same rule that makes `World` return copies rather than pointers into
entity storage, applied to a tier where returning the pointer is unavoidable
because the object is the thing being asked for.

## C3 — Identity semantics

- A default-constructed `ObjectId` is invalid, and resolving it yields null.
- Resolution checks index range, then aliveness, then generation. A rejection at
  any step returns null and reads nothing further.
- A caller **cannot distinguish** "never existed", "destroyed", and "belongs to
  another table". All three are the same answer: null.
- Slot reuse advances the generation, so every identity issued for a previous
  occupancy is permanently rejected. Creation never advances it.
- A slot whose generation reaches its maximum is retired and never reused.

## C4 — Destruction has two forms, and only one is for general use

**`Destroy(ObjectId)`** — the default. Records a request and returns. The object
stays alive and resolvable until the flush. Requesting destruction of an object
already pending is a safe no-op that reports success. Requesting destruction of
an invalid, stale, or foreign identity reports failure and mutates nothing.

**`DestroyImmediate(ObjectId)`** — destroys at once. **Valid only while a
`SafePointScope` is open.** It exists for one situation: an owner must destroy
what it owns before something those objects borrow disappears in the same phase.
Its only anticipated production caller is the world-closing path ADR-0011's L6
constraint 1 describes, which does not exist yet.

Calling it with no scope open is a **defect**. In a debug build it asserts; the
contract does not define release behaviour, because a program that does it is
already wrong.

## C5 — What a safe point is, and who opens one

A safe point is a moment when nothing is traversing object or entity storage. The
table cannot identify one itself — frame phases live at L4 and this module is at
L2 — so the caller declares it by opening a `SafePointScope`.

The engine session opens one in exactly three places:

| Where | Why it qualifies |
|---|---|
| `WorldTransition` | runs before `Tick`; no traversal is in flight |
| `DeferredRelease` | runs after `Tick` and before `Extract`; the existing release safe point |
| Closing a World from **outside** the frame loop — `BeginShutdown`, and the startup-failure rollback | no frame phase is executing at all, so nothing can be traversing anything |

`Extract`, `Render`, and `Present` are **never** safe points: they read state that
must not change under them.

The third row does to the last World exactly what `WorldTransition` does to any
other — end play, notify closing, destroy — and the game is given
`IGameInstance::OnWorldClosing` there in the same way. What it may ask for there
is therefore the same, and this clause is what makes that true rather than
accidental: without the scope, the `DestroyImmediate` C4 sanctions for the
world-closing path would succeed at a world switch and return `false` at
shutdown, on a path the game cannot distinguish from the inside.

Opening a scope is not permission to destroy carelessly. It is the caller
asserting a property the table cannot check.

## C6 — Registered mode

`Register(Object&)` records identity and type for an instance the caller owns.
The table stores a non-owning pointer.

The caller's obligation: **`Unregister` before destroying the instance.** A
registered instance destroyed without unregistering leaves the table holding a
pointer to freed memory, and the table cannot detect it.

`Unregister` takes effect **immediately**, not at the flush, precisely because
the caller is about to destroy the instance. Registering the same instance twice
is rejected and returns the invalid identity.

## C7 — Flush ordering

`FlushPendingDestroy` is called by the engine session as **step 1** of
`DeferredRelease`, before the World release flush and before the transform settle.

It is also called on the out-of-frame world-closing path named in C5, after the
close. No frame follows shutdown, so that is the only moment left in which a
request the game recorded in `OnWorldClosing` could be applied. **A session that
ends cleanly leaves the table reporting nothing alive**, which is what makes the
live count a usable leak guard rather than a number that is always non-zero.

An object destroyed in step 1 whose destructor requests entity destruction has
that entity released in step 2, in the same frame.

A destructor may request the destruction of other objects. Those requests are
serviced **in the same flush**. The walk terminates because an object is
destroyed at most once and destruction creates nothing.

## C8 — Construction and class identity

- An object **must not use its own identity inside its constructor**. `Id()`
  yields the invalid identity there; it becomes valid the moment `Create`
  returns.
- `Cast<T>` and `IsA<T>` walk the parent chain comparing `ClassInfo` addresses. A
  cast to an unrelated class yields null, never an invalid object.
- `CreateByName` takes a registry explicitly. An unregistered name, or a class
  whose factory is null, returns the invalid identity and constructs nothing.
- The tier records **no per-field information** about any class. This is the line
  between class-level identity and property reflection, and ADR-0011 puts
  reflection on the far side of it.

## C9 — Threading

The table and the registry are **not thread-safe** and have no thread affinity of
their own. The engine drives them from the frame thread. Any future use from
another thread is a new decision, not an allowed use of this contract.

## C10 — Boundaries this module holds

- It depends on `Core` and on nothing above it. Both authored manifests express
  that, and `verify-foundation-boundary.ps1` checks it.
- It is authored **without** the foundation math capability, so no Forge include
  root reaches its command line.
- No public header exposes a foundation type or a shared-ownership smart pointer.
- It contains no gameplay vocabulary, and `verify-world-vocabulary.ps1` covers it.

## C11 — What this contract does not cover

Named so a reader does not infer them from silence. Each is either deferred by
ADR-0011's follow-up work or rejected by it outright: garbage collection in any
form; strong and weak pointer types; reference declaration or collection;
property reflection, serialization, and replication; code generation; per-object
behaviour dispatch; object names, outers, and packages; and stage 3 of ADR-0011 —
`World` becoming an `Object`, the widened `EntityId`, and the deletion of
`WorldId`.

## C12 — Teardown

`~ObjectTable` destroys what it still owns, in reverse creation order within a
pass, and leaves registered entries alone.

It **re-scans until no owned slot remains**, because a destructor may create —
which the table supports, and which teardown is the one place that has to cope
with unaided: an object appearing then has no later moment in which anything
could release it. A single-snapshot walk would leave such an object to be
destroyed by the slot vector's own destruction, after the teardown body returned
and after every other member was gone; that loses no memory, but the destructor
runs against a table that no longer exists and any table call it makes is
undefined.

Reverse creation order holds within a pass. An object created during teardown is
released in a later pass than its creator — the only order available to it. A
destructor that creates unconditionally does not terminate, and no strategy
would: such a program has no final object to reach.
