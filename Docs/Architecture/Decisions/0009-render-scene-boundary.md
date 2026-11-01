# 0009: Add the RenderCore and Renderer modules and cross the render boundary with an immutable scene snapshot

- Status: Accepted
- Date: 2026-08-15
- Decision owners: Core Engine (`EngineRuntime`, new `RenderCore`, new `Renderer`), `GraphicsRHI` and `ForgeBackend`, Projects (`Sandbox`), Windows build, Android build, and architecture/test infrastructure owners
- Scope: two new Engine runtime modules; the `World` public contract and its dependency row; the `GraphicsRHI` public contract; the `IGameInstance` public contract; the `Extract` and `Render` frame phases; the `EngineRuntime` dependency row in `02-module-map.md`; both authored build manifests
- Layer placement: governed by [09-runtime-layers.md](../09-runtime-layers.md)
- Supersedes: one clause of [ADR-0008](0008-handle-based-entity-core.md) — see *Correcting one clause of ADR-0008*
- Superseded by: 0015 for resource retirement/bindings and upload-capacity coupling; 0016 for built-in content; 0018 for view-construction failure semantics

## Approval gate

> Governance gate satisfied: the repository owner approved this ADR for every
> affected-owner scope with the explicit response `duyệt ADR-0009` on
> 2026-08-15. That approval is the recorded review evidence that changed this
> ADR to `Accepted`; implementation may proceed via the implementing feature
> spec.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core Engine (`EngineRuntime`, `RenderCore`, `Renderer`) | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |
| `GraphicsRHI` and `ForgeBackend` | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |
| Projects (`Sandbox`) | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |
| Windows build | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |
| Android build | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |
| Architecture/test infrastructure | Thai Pham (repository owner) | 2026-08-15 | Explicit response `duyệt ADR-0009` after this ADR was presented for review |

> Lineage update 2026-10-31: ADR0015/0016/0018 supersede only the named clauses. World-to-render extraction and the same-frame snapshot remain authoritative; accepted targets are not yet implemented.

## Context

[ADR-0007](0007-engine-owned-world-lifetime.md) moved the `World` container into
the Engine and reserved two frame phases, `Extract` and `Render`, for a renderer
that did not exist. [ADR-0008](0008-handle-based-entity-core.md) filled `World`
with entities, transforms, and hierarchy. Feature 005 delivered that storage.
Both phases are still empty.

The only thing JetEngine draws is one hardcoded triangle with no transform, from
`EngineRuntime::Private::BuiltinTriangle` — a path ADR-0007 introduced
explicitly as temporary so that `IGameInstance` could drop its graphics device,
frame, and presentation-surface members. `EngineRuntime` is not a renderer and
`EngineRuntime/README.md` says so; the code sits there only because no module
owns rendering yet.

The document that used to name this work,
`Docs/Architecture/07-core-engine-roadmap.md`, was removed on 2026-08-15. Its
sequencing rules moved to `07-implementation-sequencing.md`; its plan did not
survive, because three of its items had become unimplementable as written:

1. It placed an active-camera record — vertical field of view, near plane, far
   plane, and an active flag — inside the Engine `World` module. ADR-0007 and
   ADR-0008 both name *camera* as gameplay vocabulary that `World` must not own,
   and since feature 005 that ban is enforced mechanically by
   `Tests/Architecture/verify-world-vocabulary.ps1`. Implementing the item as
   specified would fail an architecture gate, not merely a review.
2. It placed World-to-snapshot extraction in a `SceneFramework` module that
   depends on `GameFramework`. `Framework/Source/GameFramework` contains no
   source, only a `README.md`. ADR-0008 deliberately deferred that object layer
   and did not authorize building it.
3. Its baseline table and its own item notes disagreed about whether the World
   suite had run on Android arm64.

Four implementation facts constrain any option and are recorded here because
they were established by reading the pinned foundation, not assumed:

- `World::UpdateTransforms()` has exactly one production caller —
  `SandboxGameInstance::OnWorldOpening` — so cached world matrices are computed
  once when a World opens and never again. There is no per-frame settle step,
  and any transform a game changes during `Tick` would never reach a renderer.
- The pinned The Forge `Common_3/Graphics/Interfaces/IGraphics.h` exposes no
  push-constant command. Its binding commands are `cmdBindRenderTargets`,
  `cmdBindPipeline`, `cmdBindDescriptorSet`, `cmdBindIndexBuffer`, and
  `cmdBindVertexBuffer`; per-draw constants go through the shader-resource-table
  model (`BEGIN_SRT`, `DECL_CBUFFER`, `DESCRIPTOR_TYPE_ROOT_CONSTANT`).
- ModifiedSonyMath offers `Matrix4::perspectiveLH`, `perspectiveRH`, and
  `perspectiveLH_ReverseZ`, taking a horizontal field of view and an inverted
  aspect ratio. Direct3D 12 and Vulkan disagree about the direction of the Y
  axis in normalized device coordinates, but the pinned foundation absorbs that
  difference itself: its Vulkan `cmdSetViewport` submits a negative-height
  viewport, and `ForgeBackend` already calls it. JetEngine therefore needs one
  projection, not one per target.
- `Extract` and `Render` are documented in `08-core-lifecycle-design.md` as
  phases that never mutate world state, and that rule is named there as the
  mechanism by which a render thread becomes possible later.

Under Constitution principle IV, adding a module and changing a public contract
are each independently listed triggers requiring an accepted ADR. This decision
does both. It does not require a constitution amendment: the constitutional
constraint that "Renderer MUST consume extracted render-scene data and MUST NOT
traverse gameplay objects" is satisfied, not modified.

## Decision drivers

- A project must be able to create entities and see them without owning any
  `GraphicsRHI` frame, device, or command work.
- The Engine `World` module must stay free of gameplay semantics, and the
  vocabulary ban must keep being enforceable by the existing scanner.
- No module may be created that has no implemented consumer; ADR-0008 deferred
  the Framework object layer and this decision must not smuggle it in.
- What crosses the render boundary must not make a future render thread a public
  contract change.
- Backend-specific knowledge must stay behind engine-owned descriptors
  (Constitution principle II).
- Every capability must be unit-testable headless (Constitution principle VI).
- Public contracts must state ownership, borrow duration, and invalidation
  (Constitution principle V).

## Considered options

### A. Where the viewpoint lives

1. An active-camera record inside `World` — the removed roadmap's plan.
2. A camera record inside `RenderCore`.
3. A camera record inside a Framework module.
4. **No camera record anywhere.** The boundary carries a view matrix and a
   projection matrix; which entity supplies the viewpoint is game-side state.

### B. Who turns World state into a render snapshot

1. `SceneFramework`, depending on `GameFramework`.
2. A new Engine module depending on both `World` and `RenderCore`.
3. The game, through a callback the Engine owns and invokes.
4. **`World` itself, pushing down into a `RenderCore` builder.**

> Option 4 was added on 2026-08-15, after
> [09-runtime-layers.md](../09-runtime-layers.md) was accepted; B3 had been
> selected before the layer model existed. See the second correction note at the
> end of *Consequences*.

### C. What crosses the boundary

1. A borrowed read-only view over `World` storage.
2. A persistent scene mirror updated incrementally, as Unreal's `FScene` is.
3. **An immutable per-frame value snapshot, written into a buffer the engine
   owns and reuses.**

## Decision

**A4, B4, and C3 are selected.** They introduce the following rules.

### Two new Engine runtime modules

`Engine/Source/Runtime/RenderCore` owns render-scene data and the matrix
helpers that build it. It may depend on `Core` and `GraphicsRHI`. It must not
depend on `World`, on any Framework module, or on a project.

`Engine/Source/Runtime/Renderer` owns frame construction. It may depend on
`RenderCore`, `GraphicsRHI`, and `Core`. It must not depend on `World`.

`EngineRuntime` may depend on `RenderCore` and `Renderer`. The `EngineRuntime`
row of `02-module-map.md` currently permits only `Core`, `Application`, `World`,
and `GraphicsRHI`; this ADR extends it. The layer ordering in
`03-dependency-rules.md` already permits the edge, so the two documents are
brought into agreement rather than changed in substance.

### No camera record in any module

The render boundary carries:

```cpp
struct RenderView final {
    Math::Mat4 view       = Math::Mat4::identity();
    Math::Mat4 projection = Math::Mat4::identity();
};
```

`RenderCore` provides `MakeViewFromWorld` (the affine inverse of a viewpoint's
world matrix) and `MakePerspective`. Neither takes an entity, and neither
records which entity was used. Field of view, near plane, far plane, and the
choice of viewpoint are game-side state.

The engine word for this concept is **view**. *Camera* remains Framework
vocabulary, remains banned inside `World`, and is additionally banned inside
`RenderCore` and `Renderer` so that the rule is mechanically enforced in every
module this ADR creates.

### `World` pushes down into the render service

Extraction belongs to the World Runtime layer, which calls **down** into an
engine service. `World` gains a second built-in record and one read-only
operation:

```cpp
// World/Public/World.h
// Second built-in, alongside the transform record. Not a component system.
bool SetDrawable(EntityId id, bool drawable);
[[nodiscard]] bool IsDrawable(EntityId id) const noexcept;

// Appends one item per alive drawable entity, in slot order, using each
// entity's cached world placement. Const: this reads World and writes only the
// builder. Stops appending when the builder reports its cap is reached.
void ExtractRenderScene(RenderCore::RenderSceneBuilder& builder) const;
```

`World` names no view, no camera, and no viewpoint. It fills **items only**.
Its header forward-declares the builder, so no `RenderCore` header enters a
`World` public include.

### The view is a game rule, resolved by the runtime

Which entity the world is seen through, and with what field of view, is
gameplay — it belongs above the simulation. `IGameInstance` gains one small
query, and nothing else:

```cpp
struct ViewpointDesc final {
    World::EntityId entity{};              // invalid: nothing is drawn this frame
    float verticalFovRadians = 1.0F;
    float nearPlane = 0.1F;
    float farPlane  = 1000.0F;
};

virtual ViewpointDesc CurrentViewpoint() const { return {}; }
```

In the `Extract` phase `EngineRuntime` begins the builder, asks the game for its
viewpoint, resolves it into a `RenderView` through `RenderCore`'s helpers using
the current render extent for the aspect ratio, and then asks `World` to append
its items. The game never sees a builder, a matrix, a render extent, or any
graphics type; the default returns an invalid entity, so a game that draws
nothing and a headless host both remain valid.

When `Framework` gains its object layer, `CurrentViewpoint` is what a camera
component answers — the seam does not move.

No Framework module is created by this decision.

### The snapshot is a value

```cpp
struct RenderItem final {
    std::uint64_t objectId = 0;
    Math::Mat4    world    = Math::Mat4::identity();
};

struct RenderScene final {
    RenderView              view{};
    std::vector<RenderItem> items{};
};
```

`RenderScene` must contain no pointer, no `EntityId`, and no handle that
requires `World` to interpret. `objectId` is an opaque, stable value derived
from an `EntityId` for ordering and diagnostics; a renderer must never resolve
it back against `World`.

`EngineRuntime` owns exactly one `RenderScene` buffer. It is refilled every
frame through `RenderSceneBuilder`, which clears without releasing capacity so
that a steady-state frame performs no heap allocation. The snapshot is valid
from the start of `Extract` until the end of `Render` and is invalid outside
that window. The contract does not promise a single buffer, so double-buffering
it — or moving `Render` and `Present` to another thread — is a private change.

### Transform propagation becomes an engine step

`EngineRuntime` calls `World::UpdateTransforms()` at the **end of the
`DeferredRelease` phase**, after the release flush. Releasing an entity detaches
its children and therefore dirties transforms, so the world must settle before
anything reads it; placing the call in `Extract` instead would make that phase
write, which the accepted lifecycle rule forbids. The one-shot call in
`SandboxGameInstance::OnWorldOpening` is removed.

### Backend coordinate differences stay inside the backend

The pinned foundation already normalizes the Direct3D 12 / Vulkan disagreement
about the Y axis of normalized device coordinates: its Vulkan implementation of
`cmdSetViewport` submits a negative-height viewport, and `ForgeBackend` already
routes through that call. One projection matrix is therefore correct on both
targets, and `RenderCore::MakePerspective` takes no convention parameter.

No public contract describes the difference, and no module outside
`ForgeBackend/Private` may encode it. If a future backend does not normalize it,
the normalization is added there, behind the same private boundary — not by
widening a public contract.

### BuiltinTriangle is deleted

The feature that lands `Renderer` moves the vertex buffer, pipeline,
surface load/unload, and draw behaviour into it and deletes
`EngineRuntime::Private::BuiltinTriangle`, completing the removal strategy
ADR-0007 recorded. `SceneRenderer` deliberately keeps the same lifecycle shape —
`Initialize`, `LoadSurface`, `UnloadSurface`, `Render`, `Shutdown` — so the
existing surface-lifecycle tests keep applying.

### Correcting one clause of ADR-0008

ADR-0008's *What is deliberately not adopted from Unreal* section states that
"the planned camera record (roadmap 003.17) will be the second built-in", while
its own vocabulary rule reserves *camera* for Framework and forbids it inside
`World`. Those two sentences cannot both be executed. This ADR supersedes the
first: there is no second built-in record, because there is no camera record.
The rest of ADR-0008 — the handle-based entity core, the vocabulary rule, the
deferred-release destruction model, and the two-consumer condition on a generic
component system — remains authoritative and unchanged. ADR-0008's text is not
edited; accepted decision text is historical.

That condition now binds more tightly, not less: with the second built-in gone,
a generic component system needs two consumers that do not yet exist.

## Rationale

**A4 dissolves the blocked question instead of answering it.** The removed
roadmap over-specified: it required a data record *and* a selection rule
("at most one active camera"), while the render boundary consumes neither — it
consumes two matrices. Once the boundary is stated as matrices, "which module
owns the camera" has no subject. `World` needs no change, the vocabulary gate
stays green, and no accepted ADR needs superseding beyond the single
self-contradictory clause above. This is also the layering Unreal actually uses:
`APlayerCameraManager` resolves a viewpoint into `FMinimalViewInfo`, and the
renderer sees `FSceneView` matrices — the gameplay object never crosses.

**B4 puts extraction at the layer that owns the simulation.** The question was
framed as "who can see both `World` and `RenderCore`", and answered by looking
for a module in the middle. That framing was wrong: nothing needs to sit in the
middle, because the simulation is *above* the render service and may call down
into it. `World` reaching `RenderCore` is a downward edge, and it is exactly
how Unreal works — `UPrimitiveComponent`, at the World Runtime layer, pushes a
proxy into `FScene` at the rendering layer, and the renderer never looks back
up.

The other three options each misplace the work. B1 puts it in Gameplay
Framework, whose subject is `GameMode`, `Pawn`, and `Controller` — it is not a
bridge to rendering, and it would also require building the object layer
ADR-0008 deferred. B2 invents a module whose only reason to exist is that the
edge was assumed to be illegal. B3 puts a loop over engine storage inside a
game; games attach components, they do not walk the scene. What genuinely *is*
a game rule — which entities are drawable, and which one the world is seen
through — stays above `World`, expressed as a flag the game sets and a viewpoint
the game reports.

**C3 is what makes concurrency a private matter later.** C1 would hand the
renderer a window onto live gameplay storage, which is exactly what
Constitution's "Renderer MUST NOT traverse gameplay objects" forbids and what
makes a render thread impossible without a contract break. C2 is the design
JetEngine will probably need eventually — it is what `FScene` is for — but it
answers a question nobody has asked: there is one consumer, no visibility
workload, and no measured cost to justify persistent mirrors and incremental
updates. Because C3's snapshot is produced behind a builder and consumed as
`const RenderScene&`, adopting C2 later is a change of producer, not of
boundary.

## Consequences

### Positive

- A project can create entities and see them without including a `GraphicsRHI`
  header for ordinary lifecycle or rendering.
- The `Extract` and `Render` phases gain their first production content, and the
  temporary `BuiltinTriangle` seam that ADR-0007 recorded as debt is repaid.
- Extraction sits at the layer that owns the simulation, so no game and no
  Framework module has to be built to make rendering work, and the piece that
  moves into Framework later is only the viewpoint question.
- `World` gains a drawable record and an extraction pass, and gains no view or
  camera semantics; the vocabulary scanner keeps working and now covers two more
  modules.
- The render-thread seam is established while the engine is still single
  threaded, which is the only cheap moment to establish it.
- The Direct3D 12 / Vulkan coordinate difference — a defect that would otherwise
  surface as "Android renders upside down" with no obvious owner — has exactly
  one home, inside the private backend adapter, and a named check.
- No Framework module is built speculatively, so ADR-0008's deferral holds.

### Negative

- `World` gains a new downward dependency on `RenderCore`. It is a legal
  direction, but it is a real edge and the boundary gate must enforce that it
  never reverses.
- The drawable record is the second special-cased built-in, not an instance of a
  general mechanism. ADR-0008's two-consumer condition on a component system now
  has one of its two consumers.
- Extraction is a flat pass over every alive entity. That is correct at this
  scale and wrong at a large one; it is the first thing visibility work replaces.
- Rebuilding the snapshot every frame is wasted work for a mostly static scene.
  This is accepted deliberately and is the first thing to revisit under
  profiling.
- `IGameInstance` grows for the second time since ADR-0007. The additive default
  keeps existing implementations compiling, but the public-contract compile
  guards in both manifests must track it.
- Two more build targets exist in both authored manifests, each with its own test
  target, on both platforms.
- Per-draw constants are left unresolved by this ADR. The pinned foundation's
  shader-resource-table model is the only available mechanism and its per-frame
  cost is unmeasured.

### Follow-up work

- [x] Record affected-owner approval for every row of the approval gate and
  change this ADR's status to `Accepted`. Approved 2026-08-15.
- [x] On acceptance, change the ADR-0008 index row to
  `Accepted; partially superseded by 0009` and add this ADR to the index.
- [x] On acceptance, extend the `EngineRuntime` row in `02-module-map.md` and
  add `RenderCore` and `Renderer` rows describing the ownership above. The
  `SceneFramework` row now records its own deferral as well.
- [x] On acceptance, update `04-runtime-lifecycle.md` and
  `08-core-lifecycle-design.md` so the `Extract` and `Render` phases are no
  longer described as reserved and empty, and so the `UpdateTransforms`
  position is recorded. Both mark the content as decided and not yet
  implemented, so neither document claims behaviour that does not exist.
- [x] Run a spike, before implementing `MakePerspective`, that establishes the
  projection convention each backend requires. Record the result in the
  implementing feature's research notes. Run 2026-08-15;
  `specs/006-render-scene-boundary/research.md` R1. It disproved the premise this
  ADR was drafted on, and the decision text was corrected in place — see the
  correction note at the end of *Consequences*.
- [x] Run a spike, before implementing per-draw constants, that establishes
  whether one uniform buffer per frame-in-flight with per-draw offsets, or a
  root-constant descriptor set, is the portable mechanism. Implement exactly
  one of them. Run 2026-08-15; research R2 selected one uniform buffer per
  frame-in-flight holding the view-projection matrix and an array of 128 item
  matrices, updated once per frame-in-flight at load time and never per draw,
  with a single instanced draw selecting each item's row. Neither sketched
  option survived unchanged: per-draw dynamic offsets are not exposed by the
  pinned descriptor surface, and `firstInstance` indexing is not portable
  because Direct3D 12 excludes it from the instance identifier while Vulkan
  includes it.
- [ ] Extend `Tests/Architecture/verify-world-vocabulary.ps1` to scan
  `RenderCore` and `Renderer`, or add an equivalent gate, so the camera ban in
  those modules is mechanical rather than reviewed.
- [ ] Delete `EngineRuntime::Private::BuiltinTriangle` in the feature that lands
  `Renderer`, and update `EngineRuntime/README.md` when it goes.
- [x] Open the implementing feature spec through the standard speckit flow.
  Opened as `specs/006-render-scene-boundary/` on 2026-08-15.

One decision in this ADR was corrected during implementation planning, on the
same terms ADR-0008 recorded its own correction. As drafted, this ADR required a
public `GraphicsRHI::ClipSpaceConvention` descriptor, on the assumption that
JetEngine would have to encode the Direct3D 12 / Vulkan difference itself. The
spike this ADR mandated showed otherwise: the pinned foundation's Vulkan
`cmdSetViewport` submits a negative-height viewport, and `ForgeBackend` already
routes through it, so one projection matrix is correct on both targets. The
rule was replaced by *Backend coordinate differences stay inside the backend*,
which serves the same purpose — the knowledge exists in exactly one place —
without adding a public type that would have carried one meaningful value and no
consumer able to branch on it. This narrows the decision in the direction it
already argued for, and no implementation had been written against the earlier
text.

A second decision was corrected on 2026-08-15, before any implementation. As
drafted, this ADR selected option **B3** — the game performs extraction through
an `OnExtractRenderScene` callback. That was chosen because the question had been
framed as "which module can see both `World` and `RenderCore`", and the answer
was sought among modules sitting *between* them. The framing was wrong.
[09-runtime-layers.md](../09-runtime-layers.md), accepted the same day, makes the
layers explicit: the simulation sits **above** the engine services and calls down
into them, exactly as Unreal's `UPrimitiveComponent` pushes into `FScene`. With
that stated, option **B4** — `World` pushes into a `RenderCore` builder — is
available and correct, and no module in the middle is needed. The decision text
now records B4. The game keeps only what is genuinely a game rule: which entities
are drawable, and which one the world is seen through. The revisit condition
that spoke of "a second project implements extraction" was aligned to the same
correction: what a second project would demonstrate is the game-side seam —
drawable marks and a viewpoint — because no project implements extraction
under B4.

Both corrections changed *where work is placed*, not what this ADR set out to
achieve; the render boundary, the value-snapshot rule, and the absence of a
camera record are unchanged.

## Validation

- **Headless unit tests, `RenderCore/Tests`**: a builder fills and refills a
  scene without releasing capacity; the item cap is rejected rather than
  overflowing; `MakeViewFromWorld` inverts a non-identity, non-uniformly-scaled
  placement within the pinned epsilon; `MakePerspective` produces the expected
  matrix and rejects degenerate inputs. These run on Windows/SSE and
  Android/NEON, exactly as the transform-convention tests from feature 003 do.
- **Headless unit tests, `World/Tests`**: `ExtractRenderScene` appends one item
  per alive drawable entity and none for entities that are not drawable, not
  alive, or foreign; it leaves the World observably unchanged; it stops cleanly
  when the builder reports its cap.
- **Headless contract tests, `EngineRuntime/Tests`**: the extraction pass runs
  exactly once per frame and only in the `Extract` phase; `CurrentViewpoint` is
  asked exactly once per frame; the same World state produces byte-identical
  snapshots across frames, in the same order; an invalid viewpoint entity yields
  a frame that draws nothing rather than an undefined view; a game that
  implements nothing still runs and shuts down; the snapshot is empty when no
  World is open.
- **Phase-order tests**: `UpdateTransforms` runs after the release flush and
  before `Extract`; a transform changed during `Tick` is visible in the snapshot
  of the same frame.
- **Command-list tests, `Renderer/Tests`**: two items are drawn with two distinct
  transforms and one shared view-projection; no transform is hardcoded in
  `Renderer`.
- **Architecture gates**: the vocabulary scanner covers `World`, `RenderCore`,
  and `Renderer`; the foundation-boundary scanner and the public-contract
  compile targets confirm no Forge, graphics-device, or frame type entered
  `IGameInstance`; the build manifests declare no edge from `RenderCore` or
  `Renderer` to `World`, Framework, or a project.
- **Cross-platform gate**: Windows and Android both render two entities from the
  same World state; a resize preserves the World; an Android surface recreation
  preserves entity identities and transforms; final shutdown releases
  `Renderer` resources before the graphics device; `Projects/Sandbox` includes
  no `GraphicsRHI` public header for ordinary game lifecycle or rendering.

## Revisit conditions

- Profiling shows per-frame snapshot rebuilding dominates — the persistent
  mirror of option C2 reopens as a successor ADR.
- Visibility, sorting, or instancing work begins — `RenderItem` grows bounds and
  sort keys, and a structure-of-arrays layout becomes worth its contract change.
- A second project supplies drawable marks and a viewpoint — confirm the seam
  held, and lift the shared game-side pieces (the viewpoint rule a camera
  component will answer) into a Framework module at that point, not before.
  Extraction itself lives in `World` under decision B4 and does not move.
- A render thread is proposed — confirm the value-snapshot rule was sufficient,
  or record where it leaked. The seam is additionally bounded by the pinned
  foundation's `IApp` model: The Forge calls `Update` and `Draw` on its own
  schedule, so a render thread must live behind the `Draw` callback or change
  the `FoundationHost` boundary first — a private change with respect to
  JetEngine's public contracts, but not with respect to the foundation host.
- Any consumer needs per-entity data that neither `World` nor a game-side side
  table can carry — the generic-component-system question reopens under
  ADR-0008's two-consumer condition.
- The pinned The Forge revision changes its resource-binding model — the
  per-draw constant mechanism is revalidated.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
  (principles I, II, IV, V, VI, and the Renderer constraint in Architectural
  Constraints)
- [ADR-0006](0006-public-forge-math-gateway.md) — the pinned math conventions
  the view and projection helpers rely on
- [ADR-0007](0007-engine-owned-world-lifetime.md) — World ownership, the frame
  phases, and the `BuiltinTriangle` removal strategy this ADR completes
- [ADR-0008](0008-handle-based-entity-core.md) — the entity core this boundary
  reads from, and the one clause corrected above
- [Module Map](../02-module-map.md) and [Dependency Rules](../03-dependency-rules.md)
- [Core Lifecycle Design](../08-core-lifecycle-design.md) — the read-only rule
  for `Extract` and `Render`
- [Implementation Sequencing](../07-implementation-sequencing.md) — replaced
  `07-core-engine-roadmap.md`, whose plan this ADR does not inherit
- Unreal Engine architecture (external reference only): `FScene`,
  `FPrimitiveSceneProxy`, `FSceneView`, and `FMinimalViewInfo` — consulted for
  the game/render separation and for the viewpoint-as-matrices boundary,
  explicitly not for its scene-proxy machinery or render-command queue
