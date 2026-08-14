# Contract: World Entity and Transform API

**Feature**: 005-world-entity-transform | **Date**: 2026-08-08
**Consumers**: game instances (via the borrowed `World&` in
`IGameInstance::OnWorldOpening` and during play), `EngineRuntime`
(`WorldContext`), and — next sequence — `SceneFramework` extraction.

Sketches, not final signatures (the house convention from
`08-core-lifecycle-design.md`). Types live in
`Engine/Source/Runtime/World/Public/`.

## Ownership, lifetime, and threading (Constitution principle V)

- `World` owns all entity storage. No public operation returns a pointer or
  reference into that storage; every read returns a copy, every identity is
  a value.
- `EntityId` is observation-only: it names an entity but keeps nothing
  alive. Holding an identity past its entity's release is safe and
  detectable (`IsAlive` → `false`; operations reject).
- All operations have frame-thread affinity, per the engine's documented
  single-threaded policy. No operation blocks or dispatches.
- Destruction is applied only inside the engine-driven `DeferredRelease`
  frame phase (via the existing engine-only `FlushPendingRelease` seam,
  reachable through `WorldContext`). Game code can request, never apply.
- World teardown releases all remaining entities. Every identity carries the
  tag of the World that issued it, so presenting one to a different World —
  for example holding an identity across a world transition — is rejected
  like any stale identity rather than silently naming an unrelated entity.

## `EntityId` — `World/Public/EntityId.h` (new)

```cpp
struct EntityId final {
    std::uint32_t world = 0;        // low 32 bits of the issuing WorldId; 0 => invalid
    std::uint32_t index = 0;
    std::uint32_t generation = 0;   // 0 => invalid; alive entities are >= 1

    [[nodiscard]] constexpr bool IsValid() const noexcept;  // world != 0 && generation != 0
    friend constexpr bool operator==(EntityId, EntityId) noexcept;
    friend constexpr bool operator!=(EntityId, EntityId) noexcept;
};
```

- Default-constructed ⇒ invalid (FR-002). No ordering, arithmetic, or
  conversions. 12 bytes.
- The `world` tag is what makes cross-world use a checked rejection instead
  of an accidental hit (FR-003): slot indices and generations restart per
  World, so they alone cannot distinguish `{0, 1}` in one World from `{0, 1}`
  in another.
- A `World` must never be constructed with a `WorldId` whose low 32 bits are
  zero; its constructor asserts this. Such a World would issue identities
  that read as invalid rather than rejecting operations — a silent failure
  mode, so it is a precondition rather than a runtime result.

## Transform value + helper — `World/Public/EntityTransform.h` (new)

```cpp
// Exchanged by value through the World API. Always explicitly initialized.
// Math::Transform is the ADR-0006 alias of the pinned affine transform
// (translation, quaternion rotation in radians, scale).

[[nodiscard]] Math::Mat4 ToWorldMatrix(const Math::Transform& local);
```

- Composes translation × rotation × scale per the pinned convention
  (ADR-0006). Covered by new cases in `WorldTests` that mirror the pinned
  expectations of `Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp`,
  and run on both Windows/SSE and Android/NEON (FR-013, SC-002).

## `World` additions — `World/Public/World.h` (extended)

```cpp
class World final {
public:
    // ... existing identity/phase/time observers unchanged ...

    // Entity lifetime -------------------------------------------------
    [[nodiscard]] EntityId CreateEntity();          // invalid id on rejection
    [[nodiscard]] bool IsAlive(EntityId id) const noexcept;
    bool DestroyEntity(EntityId id);                // request; applied at DeferredRelease

    // Local transform -------------------------------------------------
    bool SetLocalTransform(EntityId id, const Math::Transform& local);
    [[nodiscard]] bool GetLocalTransform(EntityId id, Math::Transform& out) const;

    // Hierarchy -------------------------------------------------------
    bool SetParent(EntityId child, EntityId parent);
    bool ClearParent(EntityId child);
    [[nodiscard]] bool GetParent(EntityId child, EntityId& out) const;

    // World placement -------------------------------------------------
    void UpdateTransforms();
    [[nodiscard]] bool GetWorldMatrix(EntityId id, Math::Mat4& out) const;

    // Observability ---------------------------------------------------
    [[nodiscard]] std::size_t AliveEntityCount() const noexcept;
    [[nodiscard]] std::size_t PendingDestroyCount() const noexcept;
};
```

**Removed** (ADR-0008 follow-up): `ReleaseToken`, `RequestRelease`,
`WasReleased`, `PendingReleaseCount`.

## Operation semantics

| Operation | Preconditions | Success postcondition | Rejection (returns `false` / invalid id; mutates nothing) |
|---|---|---|---|
| `CreateEntity` | phase ∈ {Created, Playing} | New alive entity; identity local + identity world transform, dirty; distinct valid id | phase ∈ {EndingPlay, Destroyed} (FR-008; diagnostic recorded) |
| `IsAlive` | none | — (const, never mutates) | n/a — returns `false` for invalid, stale, foreign, or released ids |
| `DestroyEntity` | id alive | Entity marked pending; still alive until flush; applied exactly once at `DeferredRelease` | invalid, stale, or foreign-world id ⇒ `false`, nothing mutated (an already-pending id is not a rejection — see note) |
| `SetLocalTransform` | id alive | Stored local replaced; entity dirty | invalid/stale id |
| `GetLocalTransform` | id alive | `out` = copy of local | invalid/stale id (`out` untouched) |
| `SetParent` | child alive; parent alive; parent ≠ child; no cycle | Relationship set; child dirty | any precondition fails — relationships unchanged (FR-014) |
| `ClearParent` | child alive | Child is a root; child dirty | invalid/stale id |
| `GetParent` | child alive | `out` = parent id (invalid if root) | invalid/stale id (`out` untouched) |
| `UpdateTransforms` | none | Every alive entity's world matrix satisfies `parent.world * ToWorldMatrix(local)` (roots: local alone); all dirty flags cleared | n/a — no-op on empty/clean worlds |
| `GetWorldMatrix` | id alive | `out` = copy of cached world matrix (as of last update) | invalid/stale id (`out` untouched) |

**Note on duplicate destroy**: a second `DestroyEntity` on an
already-pending entity is a *safe no-op* per FR-005. Contract: it returns
`true` (the destruction is and remains scheduled), applies exactly once, and
mutates nothing further. `DestroyEntity` on an invalid, stale, or
foreign-world id returns `false`.

**Note on `IsAlive` rejection order**: every operation checks the world tag
first, then the index range, then the slot's alive flag and generation. An
identity failing any check is rejected identically — callers cannot
distinguish "destroyed" from "belongs to another World", and neither
observes nor mutates storage.

**Release flush behavior** (engine-only, `DeferredRelease` phase): each
pending entity's surviving children are detached to roots (keeping `local`,
marked dirty, world recomputed from local alone at the next update — FR-017);
the slot's generation increments so every outstanding identity for it is
permanently rejectable (FR-006).

## Contract guards

- The existing public-contract compile checks extend to assert the entity
  API exposes no pointer/reference into storage and no Forge or gameplay
  vocabulary (FR-012, FR-020).
- `Tests/Architecture/verify-world-vocabulary.ps1` (new) mechanically
  enforces the reserved-word ban (actor, pawn, controller, game mode,
  camera) in `Engine/Source/Runtime/World`.
