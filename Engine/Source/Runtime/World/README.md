# World

- Status: implemented for the core lifecycle milestone (004-core-lifecycle-architecture) and the entity/transform milestone (005-world-entity-transform)
- Layer: Engine
- Owns: `WorldId`, `WorldGeneration`, `WorldDesc`, the `World` container, `WorldPhase` (`Created`, `Playing`, `EndingPlay`, `Destroyed`), accumulated World time, entity identity and storage (`EntityId`), the per-entity transform record, the parent relationship, and the deferred-release queue
- Allowed dependencies: `Core` (including the approved `Core/Public/Math.h` gateway); `Application` (for the `FrameTime` value type only — see note below)
- Forbidden dependencies: `Framework`, `Projects`, `EngineRuntime`, `GraphicsRHI`, any graphics/rendering type, and gameplay semantics (game mode, game state, controller, pawn, character, camera)

This module owns World identity, lifecycle phase, accumulated time, object
storage, and dispatch only. Gameplay semantics built on top of a World — game mode, game state, controller, pawn, character — remain in
`Framework/Source/GameFramework`, which depends downward on this module's
public contract per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md).
The reserved-vocabulary rule is enforced mechanically by
`Tests/Architecture/verify-world-vocabulary.ps1`, which scans this directory.

`World::Tick` takes `Application::FrameTime` by const reference, per the
contract in `08-core-lifecycle-design.md`. `FrameTime` is a dependency-free
value type (`<cstdint>` only), and `Application` has no dependency on `World`,
so this edge does not create a cycle and does not pull any host, window, or
graphics concept into `World`.

`BeginPlay`, `Tick`, `FlushPendingRelease`, and `EndPlay` are reachable only
by the engine (`EngineRuntime`'s `WorldContext`, the sole friend besides a
narrow test-only access point declared in `World/Tests/WorldTestAccess.h`),
never by Framework or by a game implementation. Construction itself is
public — `WorldContext` is the only production caller, but this keeps `World`
directly unit-testable without a friend grant. A World is created or
destroyed only in the engine's transition frame phase; a World-owned object
is released only in the release frame phase. See
`Docs/Architecture/08-core-lifecycle-design.md` and
`Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md` for the full
design and the ADR that authorizes this module.

## Entity identity and lifetime

Implements [ADR-0008](../../../../Docs/Architecture/Decisions/0008-handle-based-entity-core.md).
The full API contract lives in
`specs/005-world-entity-transform/contracts/world-entity-contract.md`.

`EntityId` is a 12-byte value of three `std::uint32_t` fields — `world`,
`index`, `generation` — and carries **no lifetime**. It names an entity; it
keeps nothing alive. Holding one past its entity's release is safe and
detectable: `IsAlive` reports `false` and every operation rejects it without
observing or mutating storage.

- **World tag.** Every identity carries the low 32 bits of the issuing World's
  `WorldId`. Two Worlds both number slots from 0 and generations from 1, so
  `{index: 0, generation: 1}` would otherwise name a live entity in both —
  exactly what happens when a game retains an identity across a world
  transition. Presenting a foreign identity is rejected like a stale one, and
  callers cannot distinguish the two cases.
- **Constructor precondition.** A `World` whose `WorldId` has zero low 32 bits
  would stamp `world = 0` into every identity it issued, making them all read
  as *invalid* rather than making operations reject. The constructor asserts
  the derived tag is non-zero.
- **Generation.** A newly appended slot starts at generation 1. The generation
  advances **only** when a slot is released at the flush, never on creation.
  That is what makes every identity issued for a previous occupancy
  permanently rejectable once the slot is reused.
- **Rejection order.** Every operation checks the world tag, then the index
  range, then the slot's alive flag, then the generation — in that order, so a
  foreign identity is refused before its index is ever used to index storage.

## Phase gating

| Operation | Created | Playing | EndingPlay | Destroyed |
|---|---|---|---|---|
| `CreateEntity` | yes | yes | rejected (invalid identity returned) | rejected |
| `DestroyEntity` on a live identity | yes | yes | yes | — |
| Transform get/set, parenting | yes | yes | yes | — |
| `UpdateTransforms` | yes | yes | yes | — |

Population happens during `OnWorldOpening`, while the World is in phase
`Created`, before begin-play. Creation is refused once the World is ending
play, which gives the documented "no new objects while ending play" rule its
first enforcement point. Destruction requests stay accepted during
`EndingPlay` so a closing callback needs no phase branch: anything it requests
is either applied at the final flush or subsumed by teardown.

## Release safe point

Destruction is always a request. `DestroyEntity` validates the identity, marks
the slot pending, and returns; the entity **stays alive and observable** until
the engine's `DeferredRelease` frame phase calls `FlushPendingRelease` through
`WorldContext`. A second request for an already-pending entity is a safe no-op
that still reports success; an invalid, stale, or foreign identity reports
failure and mutates nothing.

At the flush, for each pending slot: surviving children are detached to roots
(keeping their local placement, marked dirty), the slot is cleared, its
generation advances, and the index returns to the free list. World teardown
releases every remaining entity with the storage, without individual requests.

The synthetic `ReleaseToken` / `RequestRelease` / `WasReleased` /
`PendingReleaseCount` seam that stood in before an object model existed was
**removed** in feature 005, as ADR-0008 required. Entity destruction is now the
deferred-release queue's only producer.

## Transforms and hierarchy

Every entity implicitly owns exactly one transform record from creation: a
local placement (`Math::Transform` — translation, quaternion rotation in
radians, scale), a cached world matrix (`Math::Mat4`), an optional parent
identity, and a dirty flag. Local and world both start as the identity.

- `ToWorldMatrix` (`Public/EntityTransform.h`) composes translation × rotation
  × scale per the pinned convention (ADR-0006). The same
  expectations asserted in `Core/Tests/ForgeMathConventionTests.cpp` are
  mirrored in `WorldTests` and run on Android as well as Windows.
- `SetParent` requires both participants alive and different, and walks the
  proposed parent's ancestor chain to refuse direct and transitive cycles. Any
  rejection leaves every existing relationship untouched. An entity whose
  destruction is already pending is still alive, so it is a legal participant.
- Slots store a parent identity only — there are no child links. Children are
  discovered by scanning alive slots, which is what detach-on-release and
  dirty propagation use.
- `UpdateTransforms` resolves each alive entity's *effective* dirtiness (its
  own flag or any ancestor's), then recomputes effectively-dirty entities
  parents-first as `parent.world * ToWorldMatrix(local)`; a root uses its local
  placement alone. Clean entities keep their cached matrix untouched. It is a
  no-op on an empty or already-clean World.

**Every math value must be explicitly initialized.** `Math::Transform` and
`Math::Mat4` are SIMD-aligned and their default constructors deliberately leave
garbage. Compare floating-point results with an epsilon, and never assume
`Math::Vec3` is 12 bytes.

## Layer position

`World` is the **World Runtime** layer — the simulation container. Per
[09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md) it
sits above the engine services and may call **down** into them; it never
interprets what an entity means in a game, and gameplay vocabulary stays
forbidden here and is rejected mechanically by
`Tests/Architecture/verify-world-vocabulary.ps1`.

**Decided by [ADR-0009](../../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md),
not yet implemented**: a second built-in record marking an entity drawable, and
a `const` extraction pass that appends one item per alive drawable entity into a
`RenderCore` builder. That pass is why this module gains a downward dependency
on the `RenderCore` public contract. The reverse edge stays forbidden, and no
view semantics enter here — which entity the world is seen through is decided
above this layer.

## Ownership rules

`World` owns all entity storage. No public operation returns a pointer or
reference into it: every read returns a copy through an out-parameter, every
identity is a value. `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp`
asserts this at compile time. All operations have frame-thread affinity per the
engine's single-threaded policy; none blocks or dispatches.

## Accepted target and implementation status

The entity container remains slot-based and WorldContext-owned. ObjectId domain migration does not turn World into an Object or widen EntityId. Accepted content extraction changes are separate tasks from World storage/parenting optimization; this P1 checkpoint leaves storage optimization to the P2 contribution below.

SetRenderContent stores opaque mesh/material AssetIds in generation-tagged
render-only records. Extraction copies those values and world transforms into
the complete snapshot, without a population cap or a World pointer. Unmarking
or releasing an entity clears its render content. This adds no asset IO, GPU
ownership, material interpretation or gameplay vocabulary to World.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

## P2 measured storage contribution

Settlement retains dirty-state scratch and an iterative ancestor path. Active
and drawable indices stay sorted by slot, preserving extraction order. Batch
release detaches children in one active scan, then prunes both lists once.
Survivors keep local placement. Saturated generations retire permanently.
No public borrow, identity layout, extraction API or threading contract changes.
Sorted membership edits can move indices. Scratch and slots retain high-water
capacity until World destruction; sparse iteration does not reclaim dead slots.
WorldScaleBenchmark has a separate main/global allocation instrumentation and
must not be linked into the normal unit-test runner. It is catalogued on both
platforms. See specs/010-architecture-remediation/p2-world-measurements.md.

<!-- module-contract-v1 -->
## Module ownership

World owns entity slots, placement hierarchy, drawable selection and captured settlement data; gameplay vocabulary stays above World.

## Module contract

The owning [contract source](Public/World.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Invalid EntityId operations reject. Stale settlement apply returns Cancelled; capture admission returns CapacityExceeded without partial publication.

## Module compatibility

EntityId remains12 bytes and public reads copy out. Captured work is move-only, compact over live rows and bounded to4 MiB; no ECS or World:Object stage3 is introduced. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## Captured settlement (ADR0021)

CaptureSettlement creates one move-only, at-most4 MiB private snapshot over live
rows. Parent references become indices into that compact capture, so sparse
high-water slots and unrelated render content are not copied. Prepare runs only
on these owned placement/visibility values and uses pre-reserved iterative scratch.
ApplySettlement checks World identity/generation/revision on the owner before
copying dirty results and replacing the sorted drawable selection. Mutation after
capture returns Cancelled without applying the stale result. Capture admission
failure permits the sequencer to retain the existing owner-thread settle path.
Every admitted work must be fenced before apply, replacement or destruction.
This adds no general component model or World:Object inheritance.

## Feature012 foundation checkpoint (ADR-0025)

World now owns a fixed 16-slot native Level table. Slot zero is the persistent
compatibility root, and no-argument entity creation targets it. LevelId carries
full World identity/generation plus slot/generation; exhausted generations retire.
Entities store membership without changing the 12-byte EntityId or making entities
Objects. Creation/close/publication/reuse are private owner operations routed by
WorldContext; public callbacks receive only inert IDs and technical entity access.
Cross-Level parenting rejects. Closing disables admission/extraction and queues
normal native disposal; reuse requires the deferred entity flush to finish.
Published/visible group flags gate extraction independently of each drawable.

These are technical groups. Gameplay hooks, document schemas, codecs and loading
policy remain outside World. Full asynchronous/selective managed sequencing is a
later increment; the existing eager World/transform lifecycle stays intact.

## Queued Level presentation

QueueLevelVisible records owner-thread intent on a live Level generation. The
runtime owner commits it at WorldTransition after author invocations unwind.
Extraction requires publication, Level visibility and member drawable state.
Closing/reused groups discard pending gates; visibility never changes member
transforms or simulation/lifecycle permission.

## Queued Level presentation

QueueLevelVisible records owner-thread intent on a live Level generation. The
runtime owner commits it at WorldTransition after author invocations unwind.
Extraction requires publication, Level visibility and member drawable state.
Closing/reused groups discard pending gates; visibility never changes member
transforms or simulation/lifecycle permission.
