# Feature Specification: Render Scene Boundary

**Feature Branch**: `006-render-scene-boundary`

**Created**: 2026-08-15

**Status**: Draft

**Input**: User description: "Render scene boundary — authorized by ADR-0009 (accepted 2026-08-15). Add two Engine runtime modules: RenderCore (immutable per-frame render-scene data: RenderView with view+projection matrices, RenderItem, RenderScene, a RenderSceneBuilder that refills without releasing capacity, plus MakeViewFromWorld and MakePerspective helpers) and Renderer (SceneRenderer consuming a RenderScene snapshot plus a borrowed FrameContext). Add GraphicsRHI::ClipSpaceConvention reported by IGraphicsDevice so the Direct3D 12 / Vulkan NDC difference lives in exactly one engine-owned descriptor. Add IGameInstance::OnExtractRenderScene(const RenderSceneExtractContext&) invoked exactly once per frame in the Extract phase, with a const World reference, so the game — not the engine, and not any Framework module — decides which entities are drawn. EngineRuntime owns the single reused RenderScene buffer and calls World::UpdateTransforms() at the end of the DeferredRelease phase, replacing the one-shot call in SandboxGameInstance::OnWorldOpening. Move the triangle GPU ownership out of EngineRuntime::Private::BuiltinTriangle into Renderer and delete BuiltinTriangle. Add the smallest per-draw constant path so each item gets its own MVP. There is no camera record in any module: the viewpoint is a game-side entity plus game-side field-of-view values. Extend the gameplay-vocabulary architecture gate to cover RenderCore and Renderer. Two spikes must run before their dependent work: (1) which projection convention each backend requires, and (2) whether per-draw constants go through a per-frame uniform buffer with per-draw offsets or a root-constant descriptor set, given that the pinned The Forge has no cmdBindPushConstants and uses the SRT model. Done when two World entities with different transforms render on both Windows and Android from the same World state, a resize preserves the World, an Android surface recreation preserves entity identities and transforms, shutdown releases Renderer resources before the graphics device, and Projects/Sandbox includes no GraphicsRHI public header for ordinary game lifecycle or rendering."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - See what the world contains (Priority: P1)

As a game developer, I can nominate which of my entities should be drawn and which entity the world is seen from, and they appear on screen at their world placements — without my project ever touching a graphics device, a frame, a command recorder, or a presentation surface.

**Why this priority**: This is the whole point of the feature and the first time anything the engine draws comes from data a game authored rather than from a constant compiled into the engine. Every other story here either keeps this one correct across frames and platforms or removes what it replaces. It is also the moment the engine stops being a lifecycle harness.

**Independent Test**: From a headless test host, populate a world with entities at distinct placements, nominate a viewpoint, run one frame, and inspect the resulting render snapshot and the recorded draw commands — one draw per nominated entity, each carrying its own placement, all sharing one view. No GPU required. A real frame on screen then confirms the same data reaches the display.

**Acceptance Scenarios**:

1. **Given** a playing world with two entities at different placements and one nominated as the viewpoint, **When** a frame runs, **Then** the frame's render snapshot contains exactly two drawable items, each carrying that entity's world placement, and one view derived from the viewpoint entity's world placement.
2. **Given** that snapshot, **When** the frame is drawn, **Then** two separate draws are recorded, each positioned by its own item placement, and no placement originates from the drawing code itself.
3. **Given** a game that nominates nothing to draw, **When** a frame runs, **Then** the snapshot is empty, the frame completes normally, and the session continues.
4. **Given** no world is open, **When** a frame runs, **Then** the game is not asked what to draw, the snapshot is empty, and the frame completes normally.
5. **Given** the description step is running, **When** it completes, **Then** the world is observably unchanged — no entity created, destroyed, reparented, or moved by it.
6. **Given** a nominated identity that is invalid or already destroyed, **When** the description step runs, **Then** that identity is skipped, the remaining items are still described, and the frame does not fail.
7. **Given** more drawable items are described than the stated upper bound allows, **When** the bound is reached, **Then** the excess is dropped deterministically, the frame does not fail, and the drop is observable to diagnostics.
8. **Given** any frame's snapshot, **When** it is inspected, **Then** it holds no reference into world storage and nothing that requires the world to interpret it.

---

### User Story 2 - Placements stay current every frame (Priority: P1)

As a game developer, when I move an entity during a gameplay update, its new placement — and every descendant's — is what gets drawn that same frame, with no call I have to remember to make.

**Why this priority**: Today the world's cached placements are computed exactly once, when a world opens, from a call the sample project makes by hand. Any entity a game moves afterwards would be drawn at its old placement forever. Without this story, User Story 1 renders a scene that silently stops matching the world the moment anything moves. It is separable because it is fully observable in the snapshot with nothing drawn at all.

**Independent Test**: From a headless test host, move an entity and reparent another during a gameplay update, then inspect the same frame's snapshot and confirm both the moved entity and every affected descendant carry updated world placements — with no drawing involved.

**Acceptance Scenarios**:

1. **Given** an entity whose local placement is changed during a gameplay update, **When** that same frame's snapshot is built, **Then** the item for that entity carries the updated world placement.
2. **Given** a parent whose local placement is changed during a gameplay update, **When** that same frame's snapshot is built, **Then** every descendant's item carries a world placement reflecting the change.
3. **Given** an entity destroyed during a gameplay update whose children survive, **When** that same frame's snapshot is built, **Then** the surviving children's items carry placements computed as roots, and the destroyed entity contributes no item.
4. **Given** a frame in which nothing moved, **When** the placements are brought up to date, **Then** no placement is recomputed observably differently from the previous frame.
5. **Given** the sample project, **When** it opens a world, **Then** it no longer brings placements up to date itself; the engine does it every frame.

---

### User Story 3 - The same world looks the same on both platforms (Priority: P2)

As a game developer, the world I compose renders identically whether it is running on Windows or on Android — same orientation, same framing, same depth ordering.

**Why this priority**: The two supported targets disagree about the coordinate convention of the space geometry is projected into. If that difference is not pinned and measured, the first Android build renders mirrored or inverted and nothing in the engine says whose fault it is. It is separated from User Story 1 because a single-platform slice is genuinely useful first, and because the convention has to be established by measurement before it can be relied on.

**Independent Test**: Run the projection and view-construction expectations as headless tests on both instruction sets, then run one visual confirmation on each platform with a known asymmetric arrangement of entities, so a mirrored or inverted result cannot pass.

**Acceptance Scenarios**:

1. **Given** the same world state and the same viewpoint, **When** a frame is drawn on each supported platform, **Then** the visible result matches in orientation, framing, and depth ordering.
2. **Given** the projection and view expectations, **When** they run on each supported instruction set, **Then** they agree within the pinned numeric tolerance.
3. **Given** a game supplying field-of-view and depth-range values, **When** the projection is built, **Then** the game supplies neither the aspect ratio nor the target's coordinate convention.
4. **Given** a degenerate field-of-view or an inverted depth range, **When** the projection is requested, **Then** the request is rejected deterministically rather than producing a silently wrong image.

---

### User Story 4 - The project stops owning GPU work (Priority: P2)

As a game developer, my project contains no graphics resources, no drawing code, and no reference to graphics contracts — drawing is entirely the engine's job.

**Why this priority**: The engine currently carries the sample's drawing in a private path it was never meant to own, explicitly recorded as debt. This story repays it. It is separable because it changes who owns existing behaviour rather than adding behaviour, and it is verified structurally rather than visually.

**Independent Test**: Scan the project's sources and build inputs for any reference to graphics contracts used for ordinary lifecycle or drawing; confirm zero. Confirm the engine's temporary private drawing path no longer exists, and that the existing presentation-surface lifecycle tests still pass unchanged.

**Acceptance Scenarios**:

1. **Given** the project's sources and build inputs, **When** they are scanned, **Then** no graphics contract is referenced for ordinary game lifecycle or drawing.
2. **Given** the engine's temporary private drawing path, **When** the feature completes, **Then** it no longer exists and nothing references it.
3. **Given** the existing presentation-surface lifecycle expectations, **When** they run against the new drawing owner, **Then** they pass without being rewritten.
4. **Given** the new render modules, **When** the gameplay-vocabulary gate runs, **Then** it covers them and fails if reserved gameplay vocabulary enters them.
5. **Given** the new render modules, **When** their declared dependencies are inspected, **Then** none depends on the world container, on a framework module, or on a project.

---

### User Story 5 - Drawing survives losing and regaining the screen (Priority: P3)

As a game developer, when the player rotates the device, backgrounds the app, or resizes the window, my entities come back on screen exactly where they were.

**Why this priority**: The engine already preserves worlds, entities, and placements across a presentation-surface replacement; this story confirms that drawing resumes on top of that guarantee rather than quietly resetting or leaking. It is last because it validates the combination rather than adding capability, and because its device leg depends on hardware.

**Independent Test**: Drive a surface teardown and recreation from the automation host, then confirm the same entities are described and drawn with the same placements afterwards, and that resources from the previous surface were released.

**Acceptance Scenarios**:

1. **Given** a running session with entities being drawn, **When** the window is resized, **Then** the world, its entities, and their placements are unchanged, and drawing continues with the new extent.
2. **Given** a running session on a device, **When** the presentation surface is lost and later recreated, **Then** the same entity identities and placements are described afterwards, and drawing resumes.
3. **Given** a surface replaced between the moment a snapshot is built and the moment it would be drawn, **When** the frame proceeds, **Then** the frame is abandoned safely and the next frame draws normally.
4. **Given** a session shutting down, **When** teardown runs, **Then** rendering resources are released before the graphics device, and the platform's validation reports no leak or use-after-free.

---

### Edge Cases

- **No world open, or a world still opening**: the game is not asked what to draw; the frame completes with an empty snapshot.
- **The viewpoint entity is destroyed or was never nominated**: the game supplies no view; the frame completes without drawing items rather than drawing them from an undefined viewpoint.
- **A drawable identity belongs to a different world**: rejected on the same terms as any other foreign identity, and skipped.
- **Zero-sized or unavailable presentation surface**: the frame is skipped, as it already is today, and no snapshot work is wasted.
- **Drawable count exceeds the stated bound**: excess dropped deterministically, never truncated silently to a caller that believes everything was accepted.
- **Degenerate viewpoint values** — zero or negative field of view, near plane at or beyond the far plane, zero-sized view extent: rejected deterministically.
- **An entity is destroyed during the gameplay update and also nominated as drawable**: the destruction has already been applied when the snapshot is built, so the identity is skipped.
- **Two frames in a row with an unchanged world**: identical snapshots, and no new memory allocated for the second.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: A game MUST be able to describe, once per frame, the set of things to draw and the viewpoint to draw them from, without referencing any graphics device, frame, command recorder, or presentation surface.
- **FR-002**: The engine MUST ask the game for that description exactly once per frame, in the frame phase reserved for building the render snapshot, and MUST NOT ask when no world is playing.
- **FR-003**: The description step MUST be read-only with respect to world state, and the contract MUST express that restriction rather than only documenting it.
- **FR-004**: The render snapshot MUST be a self-contained value: no reference into world storage, and nothing that requires the world to interpret it.
- **FR-005**: The render snapshot MUST be valid only from the moment it is built until the end of that frame's drawing step, and the contract MUST state that lifetime.
- **FR-006**: Building the snapshot from an unchanged world MUST produce identical contents in an identical order on every frame.
- **FR-007**: A steady-state frame MUST perform no new memory allocation to build the snapshot.
- **FR-008**: The engine MUST bring every entity's world placement up to date once per frame, after all destruction for that frame has been applied and before the snapshot is built.
- **FR-009**: A placement changed during a gameplay update MUST be reflected in the same frame's snapshot, for the entity itself and for every descendant.
- **FR-010**: The drawing step MUST read only the snapshot and MUST NOT read world state.
- **FR-011**: Each drawn item MUST be positioned by its own recorded placement; no placement may originate in the drawing code.
- **FR-012**: No engine module may store a record describing a viewpoint or select one. The viewpoint MUST be derived from a game-chosen entity's world placement together with game-supplied field-of-view and depth-range values.
- **FR-013**: The engine MUST supply the view extent's aspect ratio and the target's coordinate convention when a projection is built, so a game never states either.
- **FR-014**: Knowledge of how supported targets differ in their projection coordinate convention MUST reside in exactly one engine-owned description, reported by the graphics contract.
- **FR-015**: The same world state MUST produce a matching visible result on every supported platform.
- **FR-016**: An invalid, destroyed, or foreign identity presented while describing what to draw MUST be skipped without failing the frame.
- **FR-017**: The number of drawable items MUST have a stated upper bound; reaching it MUST drop the excess deterministically, MUST NOT fail the frame, and MUST be observable to diagnostics.
- **FR-018**: Degenerate viewpoint or view-extent values MUST be rejected deterministically rather than producing an undefined image.
- **FR-019**: A game that describes nothing to draw, and a host with no graphics device at all, MUST both still run and shut down normally.
- **FR-020**: The project MUST NOT own graphics resources or reference graphics contracts for ordinary game lifecycle or drawing.
- **FR-021**: The engine's temporary private drawing path MUST be removed once its behaviour has a permanent owner.
- **FR-022**: Rendering resources MUST be released before the graphics device at shutdown, and MUST be re-established when a presentation surface is replaced.
- **FR-023**: The render modules MUST NOT depend on the world container, on a framework module, or on a project, and their build inputs MUST make that checkable.
- **FR-024**: The architecture gate that forbids reserved gameplay vocabulary MUST cover the new render modules.

### Key Entities

- **Render snapshot**: everything one frame needs in order to be drawn — a viewpoint and an ordered set of drawable items. Built by the game, owned by the engine, consumed by the drawing step, and self-contained by rule.
- **Drawable item**: one thing to draw, carrying a stable opaque identifier for ordering and diagnostics, and the world placement to draw it at. The identifier is never resolved back against the world.
- **Viewpoint**: the pair of transformations that turn world placements into what is seen. Derived per frame from a game-chosen entity and game-supplied field-of-view and depth-range values. Not stored by any engine module.
- **Target coordinate convention**: an engine-owned description of how a supported target's projected space is oriented, reported by the graphics contract and consumed when a projection is built.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Two entities placed differently in the same world are visibly distinct and correctly positioned on both supported platforms, from identical world state.
- **SC-002**: A placement changed during a gameplay update appears in the same frame's snapshot in 100% of automated trials, for the entity and for all of its descendants.
- **SC-003**: Building the snapshot from an unchanged world 1,000 consecutive times produces identical contents and ordering every time, with zero new memory allocations after the first frame.
- **SC-004**: The project's sources and build inputs contain zero references to graphics contracts for ordinary game lifecycle or drawing, verified mechanically rather than by review.
- **SC-005**: The projection and view expectations agree within the pinned numeric tolerance on both supported instruction sets.
- **SC-006**: A window resize preserves the world, its entity identities, and their placements, and drawing continues; a device presentation-surface loss and recreation resumes drawing the same entities at the same placements.
- **SC-007**: Session shutdown releases rendering resources before the graphics device, with no leak or use-after-free reported by the platform's validation layer across at least 20 surface replacement cycles.
- **SC-008**: The full architecture gate set passes, including the vocabulary gate extended over the new render modules.

## Assumptions

- [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md), accepted 2026-08-15, authorizes the two new engine modules, the extraction seam, the value-snapshot rule, and the absence of a viewpoint record. This specification implements that decision and does not reopen it.
- The existing built-in triangle geometry is reused as the temporary drawable primitive. No mesh, material, texture, shader authoring, or asset loading is in scope; those follow the asset foundation.
- No visibility culling, sorting, batching, instancing, or lighting is in scope. Snapshot ordering is whatever order the game described, and that order is required only to be stable.
- No framework module is created. Extraction stays in the sample project until a second project demonstrates the logic is independent of that game, per the Constitution's rule on moving reusable code out of a project.
- The engine remains single-threaded. The value-only snapshot rule exists so that a render thread stays a private change later, but no concurrency is introduced here.
- Raw input remains unwired. The viewpoint entity is placed programmatically by the game, not driven by a player. Interactive control is a separate feature.
- Two spikes precede their dependent work and are recorded in the plan's research notes: the projection coordinate convention each target requires, and the mechanism for supplying each draw its own placement. Exactly one mechanism is implemented for the latter.
- The two Android verification obligations deferred by feature 005 — a native ARM64 run, and a real-device surface-resume run — are inherited. This feature's Android criteria (SC-001, SC-005, SC-006) face the same hardware constraint, and any leg that cannot be run on ARM silicon must be recorded in this feature's closure the same way rather than claimed.
- The drawable upper bound is a fixed, documented constant chosen to be far above the sample's needs; it exists to make overflow a defined outcome, not to express a performance target.
