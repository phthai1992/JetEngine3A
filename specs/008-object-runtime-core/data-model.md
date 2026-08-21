# Phase 1 Data Model: Object Runtime Core

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Contract**: [contracts/object-runtime-contract.md](contracts/object-runtime-contract.md)

Every type below lives in `JetEngine::ObjectRuntime` at layer L2. Storage shapes
marked *private* are implementation detail and may change without a contract
change, exactly as `World`'s slot storage may.

---

## `ObjectId` — public value

| Field | Type | Meaning |
|---|---|---|
| `index` | `std::uint32_t` | Slot position in the issuing table |
| `generation` | `std::uint32_t` | Which occupancy of that slot. `0` means invalid; live occupancies are `>= 1` |

**Operations**: default construction (invalid), `IsValid()`, equality,
inequality. Nothing else — no dereference, no comparison ordering, no arithmetic.

**Rules**

- A default-constructed value is the invalid identity, matching `EntityId`'s
  convention so the two handles read the same way.
- Holding one keeps nothing alive and copying one affects no object.
- It names a slot in **one** table. Using it against a different table is a
  rejection, not a resolution (FR-005). A table rejects a foreign identity the
  same way it rejects a stale one: the caller cannot tell which happened.
- `index` is meaningful only together with `generation`. Neither half alone
  identifies anything, which is the property ADR-0011 relies on when it explains
  why a bare index could not carry a World's identity.

**Why no world tag**, unlike `EntityId`: there is one table per session and its
indices are already unambiguous. `EntityId` needs a tag because every World
numbers its slots from zero independently.

---

## `Object` — public base class

| Member | Type | Meaning |
|---|---|---|
| `id_` | `ObjectId` | The identity the table assigned. Invalid until creation returns |

**Shape**: virtual destructor; copy constructor, copy assignment, move
constructor, and move assignment all deleted; protected default constructor so
only derived types and the table can produce one.

**Operations**: `Id()`, `GetClass()` (virtual, installed by the declaration
macro).

**Rules**

- An object exists only inside a table. There is no supported way to create one
  that no table knows about.
- **An object must not use its own identity inside its constructor.** The table
  stamps `id_` after construction returns (research R10). Reading `Id()` in a
  constructor yields the invalid identity, and a test pins this so the rule is
  discovered by a failing assertion rather than by a confusing bug.
- Destruction runs the virtual destructor. A destructor may request the
  destruction of other objects; those requests are serviced in the same flush
  (research R4).

---

## `ClassInfo` — public, one shared instance per class

| Field | Type | Meaning |
|---|---|---|
| `name` | `const char*` | The class's registered name. Stable for the process |
| `parent` | `const ClassInfo*` | The base class's description, or null at the root |
| `size` | `std::size_t` | `sizeof` the class, for diagnostics |
| `create` | function pointer | Constructs one instance, or null when the class is not constructible by name |

**Identity is by address.** Two `ClassInfo` values are the same class if and only
if they are the same object, which is why `StaticClass()` returns a reference to a
function-local static rather than a value.

**Rules**

- The parent chain terminates at `Object`, whose `parent` is null. A cycle is
  impossible because each link is fixed at compile time by the macro's second
  argument.
- `create` being null is a normal state, not an error. `World` will be such a
  class when stage 3 arrives; the demonstrated Sandbox type will not be.
- `ClassInfo` carries **no field information**. That is the boundary between
  class-level identity, which this feature builds, and property reflection, which
  ADR-0011 rejects (FR-021).

### The declaration macros

`JET_OBJECT_BODY(ThisClass, ParentClass)` in the class body installs `Super`,
`StaticClass()`, and the `GetClass()` override.
`JET_OBJECT_IMPL(ThisClass, ParentClass)` in one translation unit defines
`StaticClass()` and the factory. Exactly one declaration-site marker and one
definition-site marker per class, and no build step, no generated file, and no
per-class registry entry beyond them (FR-018).

---

## `ClassRegistry` — public, owned by the session

| Field | Type | Meaning |
|---|---|---|
| entries *(private)* | name → `const ClassInfo*` | The classes that can be named |

**Operations**: `Register(const ClassInfo&)`, `Find(name) -> const ClassInfo*`,
`Count()`.

**Rules**

- Population is **explicit**. Nothing self-registers through a static
  initializer (research R6), so two tests can hold independent registries and
  initialisation order is never a question.
- Registering the same name twice is a rejection, not a silent replacement — a
  duplicate name means two classes would answer to it.
- The registry stores a pointer to a `ClassInfo` that outlives it by
  construction, since every `ClassInfo` is a function-local static.
- An unregistered name resolves to null, which the table turns into the invalid
  identity (FR-020).

---

## `ObjectTable` — public, owner and resolver

### Slot *(private)*

| Field | Type | Meaning |
|---|---|---|
| `owned` | `Core::Owned<Object>` | Set in owned mode; null in registered mode |
| `borrowed` | `Object*` | Set in registered mode; null in owned mode |
| `generation` | `std::uint32_t` | Starts at `1` on a freshly appended slot; advances only on release |
| `alive` | `bool` | The slot currently holds an object |
| `pendingDestroy` | `bool` | Destruction requested; the object is still alive and resolvable |

### Table *(private)*

`slots`, a free list of reusable indices, a pending-destroy queue of indices, and
a safe-point depth counter.

### Operations *(public)*

| Operation | Effect |
|---|---|
| `Create<T>(args...)` | Allocates a slot, constructs a `T`, stamps its identity, returns it. Owned mode |
| `CreateByName(registry, name)` | Resolves the name through the supplied registry and creates through its factory. Returns the invalid identity for an unknown name or a null factory. Owned mode |
| `Register(Object&)` | Records identity and type for an externally-owned instance. Registered mode |
| `Unregister(ObjectId)` | Releases a registered slot **immediately** and advances its generation |
| `Resolve(ObjectId)` | Returns `Object*` or null. Never observes storage for a rejected identity |
| `Destroy(ObjectId)` | Records a destruction request; the object stays alive until the flush |
| `DestroyImmediate(ObjectId)` | Destroys at once. Valid only while a safe-point marker is open |
| `FlushPendingDestroy()` | Applies every recorded request |
| `AliveCount()`, `PendingDestroyCount()` | Observability, and the leak guard |
| `SafePointScope` | RAII marker; opening one makes `DestroyImmediate` legal |

### Slot state machine

```text
                    Create                Destroy              FlushPendingDestroy
   ┌─────────┐  ──────────────►  ┌───────┐  ─────────►  ┌──────────────┐  ─────────►  ┌─────────┐
   │  Empty  │                   │ Alive │              │ PendingDestroy│              │  Empty  │
   │         │  ◄──────────────  │(owned)│  ◄───────────│ (still alive) │              │ gen + 1 │
   └─────────┘   DestroyImmediate└───────┘   (no path back — destruction is monotone)  └─────────┘
        │                                                                                    │
        │        Register              Unregister (immediate)                                │
        └──────────────────►  ┌────────────┐  ────────────────────────────────────────────► ─┘
                              │   Alive    │
                              │(registered)│
                              └────────────┘

   Empty ── generation at maximum ──► Retired  (never returned to the free list)
```

**Rules**

- A freshly appended slot starts at generation `1`. Creation **never** advances
  the generation; only release does. This is what makes every identity issued for
  a previous occupancy permanently rejectable, and it mirrors
  `World::CreateEntity` exactly.
- Resolution checks in this order: index range, then alive, then generation. A
  failure at any step returns null and reads nothing further (FR-003).
- `Destroy` on an object already pending is a safe no-op that reports success and
  does not queue the slot twice — the same rule `World::DestroyEntity` follows.
- `Destroy` on an invalid, stale, or foreign identity reports failure and mutates
  nothing.
- A registered slot's release is immediate because its owner is about to destroy
  the instance; deferring it would leave the table holding a pointer to freed
  memory for the rest of the frame (FR-010).
- The flush walks by index and re-reads the queue length, so a request appended
  by a destructor is serviced in the same flush. It terminates because an object
  is destroyed at most once and destruction creates nothing (research R4).
- A slot whose generation reaches the maximum is retired rather than reused, so
  an identity can never be revalidated (research R5).
- Table teardown destroys remaining owned objects in reverse creation order and
  leaves registered entries alone — the table never owned those. The outstanding
  count is observable so a leak is visible rather than silent (FR-014).

---

## Ownership and destruction order at the session

`EngineRuntime::Impl` declares the table **before** `worldContext_`, so at
teardown the World and its entities are destroyed first and the objects that may
name them second. The reverse order would let an object's destructor call into a
World that no longer exists.

```text
Session construction:   ObjectTable → ClassRegistry → WorldContext
Session teardown:       WorldContext → ClassRegistry → ObjectTable
```

## Per-frame position

```text
DeferredRelease:
  1. ObjectTable::FlushPendingDestroy()             ← new, inside a SafePointScope
  2. WorldContext::FlushCurrentWorldRelease()
  3. WorldContext::SettleCurrentWorldTransforms()
```

Step 1 precedes step 2 so that an object destroyed in the flush, whose destructor
requests entity destruction, has that entity released in the **same** frame
rather than the next. Step 3 stays last because the World must be settled before
`Extract` reads it.
