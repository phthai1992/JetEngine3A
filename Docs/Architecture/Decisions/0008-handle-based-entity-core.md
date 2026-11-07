# 0008: Adopt a handle-based entity core in the Engine World, reserving Actor semantics for Framework

- Status: Accepted
- Date: 2026-08-08
- Decision owners: Core Engine (`World`, `EngineRuntime`), Framework (`GameFramework`), Projects (`Sandbox`), Windows build, Android build, and architecture/test infrastructure owners
- Scope: `Engine/Source/Runtime/World` public contract and private storage, the future `Framework/Source/GameFramework` object layer, roadmap items 003.06-003.13, both authored build manifests
- Supersedes: none
- Superseded by: none

> Governance gate satisfied: the repository owner approved this ADR for every
> affected-owner scope with the explicit response `approve` on 2026-08-08.
> That approval is the recorded review evidence that changed this ADR to
> `Accepted`; implementation may proceed via the Sequence 2 feature spec.

## Approval gate

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core Engine (`World`, `EngineRuntime`) | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |
| Framework (`GameFramework`) | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |
| Projects (`Sandbox`) | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |
| Windows build | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |
| Android build | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |
| Architecture/test infrastructure | Thai Pham (repository owner) | 2026-08-08 | Explicit response `approve` after this ADR was presented for review |

## Context

`Docs/Architecture/08-core-lifecycle-design.md` deliberately deferred the object
model — "Actor/Component vs entity storage" — to this ADR. The accepted design
reserved a seat for it: the Engine `World` module owns object storage, and the
`DeferredRelease` frame phase owns destruction. Today that seat is empty. The
deferred-release queue's only producer is a synthetic test token
(`World::ReleaseToken`, documented in `World/Public/World.h` as a test-only
production seam), and the `Extract` phase has no World data to extract.

`Docs/Architecture/07-core-engine-roadmap.md` Sequence 2 (003.06-003.13)
sketched one concrete object model — a generation-checked `EntityId` with an
implicit per-entity `TransformComponent` — but was marked *superseded pending
ADR-0008* because that sketch presupposed the very decision this ADR exists to
make. The next vertical slice (two World entities rendering with different
transforms through RenderScene extraction) is blocked until this decision is
accepted.

The project direction, stated by the repository owner on 2026-08-08, is to use
Unreal Engine as an **architectural reference, not a porting target**: adopt its
proven layering and vocabulary where they fit JetEngine's constraints, and do
not reproduce its machinery. Unreal's object model at the gameplay tier —
`AActor`, `UActorComponent`, `APawn`, `AController` — is inseparable from
infrastructure JetEngine has explicitly chosen not to build: the `UObject`
reflection system, Unreal Header Tool code generation, and a garbage collector.
JetEngine already has a different answer to the problem the garbage collector
solves: engine-owned lifetime with a deferred-release safe point (ADR-0007,
`08-core-lifecycle-design.md`).

Two existing rules bound any option. ADR-0007's validation requires that the
Engine `World` module own "identity, lifecycle phase, accumulated time, object
storage, and dispatch only — no game mode, controller, pawn, camera, or other
gameplay rule may enter it," enforced by the architecture boundary scanner. And
the roadmap's sequencing rule — "add no generic system until at least two
implemented consumers require it" — forbids speculative component frameworks.

Under Constitution principle IV, choosing the object model changes the public
`World` contract and assigns a new responsibility split between Engine and
Framework, each an independently listed trigger requiring an accepted ADR
before implementation merges.

## Decision drivers

- The render vertical slice (roadmap Sequences 2-4) needs entities with
  world transforms that `SceneFramework` can extract into an immutable
  `RenderScene` without traversing gameplay types.
- ADR-0007's boundary must hold: the Engine `World` owns storage and dispatch
  only; gameplay semantics stay in Framework.
- The owner's stated direction: Unreal as reference — its layering and
  vocabulary — without its `UObject` reflection, code generation, or garbage
  collector.
- Stale-reference safety must come from the identity design itself, because
  there is no garbage collector to make dangling pointers survivable.
- Destruction must flow through the already-implemented `DeferredRelease`
  frame phase and give the deferred-release queue its first production
  producer, replacing the synthetic `ReleaseToken` seam.
- The roadmap's generic-system rule: no component registry, archetype
  machinery, or reflection layer before at least two implemented consumers
  require it.
- Every capability must be unit-testable headless (Constitution principle VI;
  the `HeadlessHost` already proves the lifecycle runs with no GPU).

## Considered options

1. **A handle-based entity core in the Engine `World`, with Actor semantics
   reserved for Framework.** `World` stores entities identified by a
   generation-checked `EntityId` value handle, each implicitly owning one
   built-in transform record. Storage is private to `World`. Framework later
   defines `Actor`, `Pawn`, and `Controller` as gameplay-layer concepts built
   on the entity contract.
2. **An Unreal-shaped polymorphic object model in the Engine `World`.** A
   virtual `Actor` base class owned by `World`, holding heap-allocated
   component objects, referenced by pointer, with per-object virtual `Tick`.
3. **A full entity-component-system now.** Archetype or sparse-set storage
   with a generic component registry — either engine-authored or by promoting
   the flecs copy that ships inside The Forge's source tree.

## Decision

Option 1 is selected.

### Engine tier: the entity core

The Engine `World` module gains, following the shape roadmap items
003.06-003.13 sketched:

- `EntityId`: a value type containing an index and a generation. It offers
  only invalid construction, validity inspection, and equality. It is an
  observation-only identity with no lifetime of its own, like `WorldId`.
- `World::CreateEntity()`, `World::IsAlive(EntityId)`, and
  `World::DestroyEntity(EntityId)`. Destruction is always a request: it is
  recorded at call time and applied only in the `DeferredRelease` frame phase,
  through the same queue the synthetic `ReleaseToken` seam exercises today.
  Entity destruction becomes that queue's first production producer, and the
  synthetic token API is removed in the same feature. A destroyed slot's
  reuse increments its generation, so a stale `EntityId` can never observe or
  mutate the entity that reused its slot.
- One implicit built-in transform record per entity: a local
  `Math::Transform`, a cached world `Math::Mat4`, an optional parent
  `EntityId`, and a dirty flag. `World` exposes narrow local-transform get/set
  operations, parent assignment that rejects self-parenting, dead entities,
  and cycles, and `World::UpdateTransforms()` propagating
  `parent.world * child.local` using the pinned Forge TRS convention
  (ADR-0006, roadmap 003.05/003.11).
- Storage layout is a private implementation detail of `World`. The public
  contract is handles and copies only; no public operation returns a pointer
  or reference into entity storage. This leaves the layout free to evolve —
  including toward contiguous or ECS-style storage — without a contract
  change.

### Vocabulary rule: "entity" below, "actor" above

The engine word is **entity**. The words *actor*, *pawn*, *controller*, *game
mode*, and *camera* are reserved for the Framework and remain forbidden inside
the Engine `World` module, exactly as ADR-0007's boundary scanner already
enforces. When `Framework/Source/GameFramework` gains its object layer, an
`Actor` is a gameplay-tier concept that owns an `EntityId` and gameplay
behavior — mirroring how Unreal layers `AActor` above its engine scene
representation, without JetEngine adopting `UObject` to do it. This ADR fixes
the layering and naming so the entity contract cannot preclude it; it does not
authorize building the Framework layer, which needs its own feature (and its
own ADR only if it changes a module boundary).

### What is deliberately not adopted from Unreal

- No `UObject`-style common base class, no reflection system, and no header
  code generation. Identity is a value handle, not a pointer to a reflected
  object.
- No garbage collector. The deferred-release queue at the `DeferredRelease`
  safe point is the destruction mechanism, per ADR-0007.
- No per-object virtual `Tick` at the engine tier. `World::Tick` advances
  World state; per-actor behavior dispatch is a Framework concern for the
  future object layer.
- No generic component system yet. The transform record is a built-in, not an
  instance of a component framework. The planned camera record (roadmap
  003.17) will be the second built-in. A generic component mechanism may be
  proposed only when at least two consumers beyond these built-ins require
  it, and that proposal supersedes this section by a new ADR.

### Effect on the roadmap

The *superseded pending ADR-0008* notice on roadmap Sequence 2 is lifted:
items 003.06-003.13 become the implementation sequence for this decision as
written, and 003.14 (entities survive surface recreation) remains their
validation gate. Sequences 3 and 4 are unaffected in content and remain
ordered after Sequence 2.

## Rationale

Option 1 is the only option that satisfies all drivers at once. It borrows
from Unreal the part of its architecture that survives translation — the
World-owns-objects layering ADR-0007 already adopted, and the reservation of
gameplay vocabulary for a higher tier — while replacing the machinery that
does not: generations replace the garbage collector as the stale-reference
answer, and the deferred-release phase replaces `MarkPendingKill`-style
destruction. It implements exactly what the render slice consumes (identity,
transform, hierarchy, deferred destruction) and nothing speculative, and its
private storage keeps every future layout option open.

Option 2 is the porting target the project direction rules out, and it fails
on structure, not taste: pointer identity without a garbage collector makes
stale references undefined behavior rather than a checked failure; per-object
virtual dispatch sits on the hottest loop in the engine (the same ground
ADR-0007 rejected an `IWorld` interface on); and an engine-tier `Actor` base
either stays semantically empty (adding nothing over a handle) or accretes
gameplay meaning inside the module the boundary scanner must keep
gameplay-free.

Option 3 answers a question nobody has asked yet. With exactly one built-in
record today and a second (camera) planned, there is no archetype pressure, no
query workload, and no second consumer to justify a generic registry — the
roadmap's sequencing rule exists precisely for this case. Promoting the
bundled flecs would additionally widen the Forge allowlist (ADR-0006 governs
math only) for a capability with no consumer. Because Option 1 hides storage
behind handles, an ECS remains reachable later as a private-layout evolution
or a successor ADR, at the moment measured needs justify it.

## Consequences

### Positive

- The render vertical slice is unblocked: Sequence 2 can start immediately,
  and `SceneFramework` extraction (Sequence 3) gets stable entity-derived
  object identity and world matrices to snapshot.
- The deferred-release queue and the `DeferredRelease` phase gain their first
  production producer, closing the synthetic-token seam ADR-0007 recorded as
  deliberate-but-unconsumed structure.
- Stale-handle misuse is a checked, testable failure (`IsAlive` false;
  operations reject) instead of undefined behavior.
- The Engine/Framework split is reinforced by a vocabulary rule the existing
  boundary scanner can enforce mechanically.
- Unreal-familiar layering is preserved for future Framework work, so the
  owner's reference architecture stays recognizable without importing its
  runtime machinery.

### Negative

- Handle-based access is chattier than pointer access: every operation
  round-trips through `World` with an `EntityId`, and gameplay code cannot
  hold a direct reference to entity state. This is the accepted price of
  stale-reference safety without a garbage collector.
- The Framework object layer (`Actor`, `Pawn`, `Controller`) remains unbuilt;
  until it exists, projects script against the low-level entity API, which is
  more primitive than the Unreal-style surface they will eventually see.
- Two built-in records (transform now, camera later) are special-cased rather
  than instances of a general mechanism. If component variety grows quickly,
  the special cases must be migrated under a future component-system ADR.
- `World`'s public contract grows for the first time since ADR-0007; both
  authored build manifests and the public-contract compile guards must track
  it.

### Follow-up work

- [x] Record affected-owner approval for this ADR and change its status to
  `Accepted` (same human gate as ADR-0006/0007). Approved 2026-08-08.
- [x] After acceptance, lift the supersession notice on roadmap Sequence 2 in
  `07-core-engine-roadmap.md` and note this ADR as its authority.
- [x] After acceptance, open the implementing feature spec (Sequence 2,
  roadmap 003.06-003.14) via the standard speckit flow. Opened as
  `specs/005-world-entity-transform/` on 2026-08-08.
- [x] Synchronize `02-module-map.md` and `08-core-lifecycle-design.md`'s
  "Deferred, but seated" table when the implementation lands. Both updated by
  feature 005-world-entity-transform, together with the roadmap baseline and
  items 003.06-003.14.
- [x] Remove the synthetic `ReleaseToken` API from `World/Public/World.h` in
  the same feature that introduces entity destruction. Removed by feature
  005-world-entity-transform; entity destruction is now the deferred-release
  queue's only producer.

One decision in this ADR was corrected during implementation planning:
`EntityId` ships as three 32-bit fields — `world`, `index`, `generation` —
rather than the two-field index/generation sketch above. Slot indices and
generations restart per World, so `{index: 0, generation: 1}` would name a live
entity in *every* World, and an identity carried across the world transition
feature 004 exists to provide would silently hit an unrelated entity. The world
tag makes that a checked rejection for four bytes. This narrows the handle's
guarantees in the direction the ADR already argued for and does not change the
decision it records.

## Validation

- Unit tests (headless, in `World/Tests`): invalid and distinct identities;
  create/is-alive; destroy-is-deferred until the `DeferredRelease` phase;
  slot reuse increments generation and stale handles are rejected without
  mutation; transform round-trip; self-parent, dead-parent, and cycle
  rejection; three-level hierarchy world-matrix propagation and dirty
  invalidation.
- The existing phase-order harness asserts entity destruction is applied only
  in the `DeferredRelease` phase, replacing the synthetic-token assertions.
- Lifecycle validation extends 003.14: `WorldId`, `EntityId`, and a
  non-identity transform survive an Android-style surface recreation; final
  shutdown still destroys the World.
- The architecture boundary scanner continues to fail if *actor*, *pawn*,
  *controller*, *game mode*, or *camera* semantics enter the Engine `World`
  module, and the public-contract compile guard confirms no public `World`
  operation returns a pointer or reference into entity storage.
- Transform math is covered by the pinned-convention tests from 003.05 on
  both Windows/SSE and Android/NEON.

## Revisit conditions

- A third built-in record, or any consumer needing per-entity data beyond
  transform and camera, is proposed — the generic-component-system question
  reopens as a new ADR.
- The Framework object layer lands — confirm the entity/actor vocabulary
  split held, or record where it leaked.
- Profiling of extraction or transform propagation shows the private storage
  layout is inadequate — evolve the layout behind the contract, or supersede
  this ADR if the contract itself must change.
- Scripting or serialization work demands runtime type information — any
  reflection mechanism is a new decision, not an extension of this one.
- A second game project exercises the entity API — confirms or contradicts
  the assumption that the low-level API is usable without the Framework
  layer.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
  (principles I, IV, VI)
- [ADR-0006](0006-public-forge-math-gateway.md) (pinned math conventions the
  transform record relies on)
- [ADR-0007](0007-engine-owned-world-lifetime.md) (World ownership, the
  deferred-release seam, and the gameplay-free `World` boundary)
- [Core Lifecycle Design](../08-core-lifecycle-design.md) (the deferred
  object-model seat this ADR fills)
- [Implementation sequencing rules](../07-implementation-sequencing.md) (current ordering rules;
  the former roadmap Sequence 2, items 003.06-003.14, is historical)
- Unreal Engine architecture (external reference only): `UWorld` ownership of
  actors, `AActor`/`UActorComponent` layering, and `APawn`/`AController`
  separation — consulted for layering and vocabulary, explicitly not for
  `UObject`, reflection, or garbage-collection machinery
