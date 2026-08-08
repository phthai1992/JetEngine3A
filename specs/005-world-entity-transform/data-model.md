# Data Model: World Entity and Transform Storage

**Feature**: 005-world-entity-transform | **Date**: 2026-08-08

All storage below is owned privately by `World`
(`Engine/Source/Runtime/World`). The public contract exchanges only
`EntityId` values and copies of math values — see
[contracts/world-entity-contract.md](contracts/world-entity-contract.md).

## EntityId (public value type)

| Field | Type | Meaning |
|---|---|---|
| `world` | `std::uint32_t` | Tag of the issuing World: the low 32 bits of its `WorldId`; `0` only for the invalid identity |
| `index` | `std::uint32_t` | Slot index inside that World's storage |
| `generation` | `std::uint32_t` | Which occupancy of that slot this identity names; `0` only for the invalid identity |

**Rules**

- Default construction is `{0, 0, 0}` — the single invalid identity;
  `IsValid()` is `world != 0 && generation != 0`.
- Equality compares all three fields; no ordering, arithmetic, or
  conversions. Size is 12 bytes.
- Observation-only: carries no lifetime (same doctrine as `WorldId`).
- An identity is alive only in the World that issued it. Each World stamps
  every identity it issues with its own tag and rejects any identity whose
  tag differs, so an identity carried across a world transition into a
  different World is rejected exactly like a stale one (FR-003, and the
  cross-world edge case). Slot indices and generations alone cannot provide
  this: two Worlds both number slots from 0 and generations from 1, so
  `{index: 0, generation: 1}` would otherwise be alive in both.
- `WorldId` is process-wide monotonic and never reused, so the low 32 bits
  distinguish worlds until 2^32 world opens in a single process — outside
  any realistic session (recorded as a spec assumption).
- **Precondition — the derived tag must be non-zero.** A `World` whose
  `WorldId` has zero low 32 bits (`WorldId{0}`, which means "no world", or
  the unreachable 2^32-th open) would stamp `world = 0` into every identity
  it issues, making all of them read as *invalid* — a silent, confusing
  failure rather than a rejected operation. The constructor asserts the tag
  is non-zero. `WorldContext` already issues ids from 1 upward, so this is a
  guard against hand-constructed Worlds in tests, not a production path.

## Entity slot (private record, one per storage index)

| Field | Type | Meaning |
|---|---|---|
| `generation` | `std::uint32_t` | Current occupancy number of this slot. **Initialized to 1 when the slot is first appended**; incremented only when the slot is released at the flush. Never incremented by `CreateEntity`. |
| `alive` | `bool` | Slot currently holds an entity |
| `pendingDestroy` | `bool` | Destruction requested; applied at the next release flush |
| `transform` | Transform record | See below; valid only while `alive` |

**Liveness predicate**: `IsAlive(id)` ⇔ `id.world == worldTag_` ∧ `id.index`
in range ∧ `slot.alive` ∧ `slot.generation == id.generation`. A
pending-destroy entity is still alive (FR-004).

**Why generation is never bumped on create**: a freshly appended slot already
carries a valid generation (1), and a recycled slot carries the value its
release assigned. Bumping again at create would either double-consume the
generation space or — if slots were instead appended at 0 — issue an
identity with `generation == 0`, which is by definition the invalid
identity.

## Transform record (private, embedded in the slot)

| Field | Type | Initial value | Meaning |
|---|---|---|---|
| `local` | `Math::Transform` | identity (explicitly initialized) | Local placement: translation, rotation (quaternion, radians), scale |
| `world` | `Math::Mat4` | identity (explicitly initialized) | Cached world placement; valid as of the last `UpdateTransforms()` |
| `parent` | `EntityId` | invalid | Optional parent; invalid means root |
| `dirty` | `bool` | `true` | `world` needs recomputation at the next update |

**Composition rule** (pinned convention, ADR-0006 / roadmap 003.05):
`world = parentWorld * ToWorldMatrix(local)` where `ToWorldMatrix` composes
translation × rotation × scale; a root's `world = ToWorldMatrix(local)`.

## World storage additions (private members)

| Field | Type | Meaning |
|---|---|---|
| `worldTag_` | `std::uint32_t` | Low 32 bits of this World's `WorldId`, computed once at construction; stamped into every issued identity and checked by every operation |
| `slots_` | `std::vector<EntitySlot>` | All slots, contiguous; grows monotonically |
| `freeList_` | `std::vector<std::uint32_t>` | Indices available for reuse |
| `pendingDestroy_` | `std::vector<std::uint32_t>` | Slot indices awaiting the release flush |

Removed by this feature: `pendingRelease_`, `released_`
(`std::unordered_set<ReleaseToken>`) and the whole `ReleaseToken` API.

## State transitions

### Slot lifecycle

```text
Free (gen = g, where a newly appended slot has g = 1)
  └─ CreateEntity            → Alive (gen unchanged)   [identity {worldTag_, index, g} issued]
Alive
  ├─ DestroyEntity           → Alive + pendingDestroy               [still IsAlive == true]
  └─ World teardown          → released with the World              [no flush needed]
Alive + pendingDestroy
  ├─ DestroyEntity again     → no-op (safe, deterministic)
  └─ FlushPendingRelease     → Free (gen = g+1)                     [children detached to roots first]
```

- Generation increments **at release**, never at request — the identity
  stays observable exactly as long as the entity exists.
- At flush, every surviving child of a released parent has `parent` cleared
  to invalid and `dirty` set (keeps `local`, becomes a root — FR-017).

### Dirty propagation

```text
SetLocalTransform(e)   → e.dirty = true
SetParent / ClearParent(e) → e.dirty = true
UpdateTransforms():
  effectiveDirty(e) = e.dirty ∨ effectiveDirty(parent(e))   (memoized per call)
  recompute world for every effectively dirty alive entity, parents first
  clear all dirty flags
```

### World-phase gating (extends the existing `WorldPhase`)

| Operation | Created | Playing | EndingPlay | Destroyed |
|---|---|---|---|---|
| `CreateEntity` | ✔ | ✔ | ✘ named rejection (FR-008) | ✘ |
| `DestroyEntity` (alive id) | ✔ | ✔ | ✔ (subsumed by teardown if never flushed) | — |
| Transform get/set, parenting | ✔ | ✔ | ✔ | — |
| `UpdateTransforms` | ✔ | ✔ | ✔ (no-op acceptable) | — |

World teardown releases every remaining entity regardless of pending state
(FR-009); World destruction semantics from 004 are unchanged.

## Validation rules (mapped to FRs)

| Rule | FR |
|---|---|
| Default identity invalid; equality on all three fields | FR-002 |
| Liveness check mutates nothing; stale ids report not-alive | FR-003, FR-006 |
| Identities issued by another World are rejected via the world tag | FR-003 |
| Destroy is request-then-flush at the release safe point only | FR-004, FR-007 |
| Duplicate/invalid destroy request: safe no-op | FR-005 |
| Create rejected in EndingPlay/Destroyed | FR-008 |
| New entity: identity local + identity world, dirty | FR-010 |
| Reject transform ops on invalid/stale ids without mutation | FR-011 |
| Handles and copies only; storage private | FR-012 |
| Pinned TRS composition, both platforms | FR-013 |
| Reject self-parent, dead participants, cycles — without mutation | FR-014 |
| `parent.world * child.local`; roots from local alone | FR-015 |
| Local/parent change dirties self + descendants | FR-016 |
| Parent release detaches surviving children to roots | FR-017 |
| Identity/liveness/transform survive surface replacement | FR-018 |
