# Feature Specification: Render Scene Boundary

**Feature Branch**: `006-render-scene-boundary`

**Created**: 2026-08-15

**Status**: Ready for implementation

**Input**: User description: "Render scene boundary — authorized by ADR-0009 (accepted 2026-08-15). Add two Engine runtime modules: RenderCore (immutable per-frame render-scene data: RenderView with view+projection matrices, RenderItem, RenderScene, a RenderSceneBuilder that refills without releasing capacity, plus MakeViewFromWorld and MakePerspective helpers) and Renderer (SceneRenderer consuming a RenderScene snapshot plus a borrowed FrameContext). Add GraphicsRHI::ClipSpaceConvention reported by IGraphicsDevice so the Direct3D 12 / Vulkan NDC difference lives in exactly one engine-owned descriptor. Add IGameInstance::OnExtractRenderScene(const RenderSceneExtractContext&) invoked exactly once per frame in the Extract phase, with a const World reference, so the game — not the engine, and not any Framework module — decides which entities are drawn. EngineRuntime owns the single reused RenderScene buffer and calls World::UpdateTransforms() at the end of the DeferredRelease phase, replacing the one-shot call in SandboxGameInstance::OnWorldOpening. Move the triangle GPU ownership out of EngineRuntime::Private::BuiltinTriangle into Renderer and delete BuiltinTriangle. Add the smallest per-draw constant path so each item gets its own MVP. There is no camera record in any module: the viewpoint is a game-side entity plus game-side field-of-view values. Extend the gameplay-vocabulary architecture gate to cover RenderCore and Renderer. Two spikes must run before their dependent work: (1) which projection convention each backend requires, and (2) whether per-draw constants go through a per-frame uniform buffer with per-draw offsets or a root-constant descriptor set, given that the pinned The Forge has no cmdBindPushConstants and uses the SRT model. Done when two World entities with different transforms render on both Windows and Android from the same World state, a resize preserves the World, an Android surface recreation preserves entity identities and transforms, shutdown releases Renderer resources before the graphics device, and Projects/Sandbox includes no GraphicsRHI public header for ordinary game lifecycle or rendering."

> **Note on the input above**: it is the verbatim planning input and predates two
> recorded corrections. Research [R1](research.md) removed the
> `ClipSpaceConvention` descriptor it names, and ADR-0009 decision **B4**
> replaced `OnExtractRenderScene` — extraction lives in `World`, and the game
> reports only a viewpoint. The requirements below are the authority.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - See what the world contains (Priority: P1)

As a game developer, I can nominate which of my entities should be drawn and which entity the world is seen from, and they appear on screen at their world placements — without my project ever touching a graphics device, a frame, a command recorder, or a presentation surface.

**Why this priority**: This is the whole point of the feature and the first time anything the engine draws comes from data a game authored rather than from a constant compiled into the engine. Every other story here either keeps this one correct across frames and platforms or removes what it replaces. It is also the moment the engine stops being a lifecycle harness.

**Independent Test**: From a headless test host, populate a world with entities at distinct placements, mark two of them drawable, report a viewpoint, run one frame, and inspect the resulting render snapshot and the recorded draw commands — one item per drawable entity, each carrying its own placement, all sharing one view. No GPU required. A real frame on screen then confirms the same data reaches the display.

**Acceptance Scenarios**:

1. **Given** a playing world with two entities marked drawable at different placements and a third reported as the viewpoint, **When** a frame runs, **Then** the frame's render snapshot contains exactly two items, each carrying that entity's world placement, and one view derived from the viewpoint entity's world placement.
2. **Given** that snapshot, **When** the frame is drawn, **Then** each item is positioned by its own recorded placement and no placement originates from the drawing code itself. *(Corrected during planning: this scenario originally required "two separate draws". Draw-call topology is not a contract — research R2 selected a single instanced draw with a per-item matrix array, which is the pinned foundation's own pattern — and the topology changes again when items stop sharing one geometry.)*
3. **Given** a world where nothing is marked drawable, **When** a frame runs, **Then** the snapshot has no items, the frame completes normally, and the session continues.
4. **Given** no world is open, **When** a frame runs, **Then** no extraction runs, the game is not asked for a viewpoint, the snapshot is empty, and the frame completes normally.
5. **Given** the extraction pass is running, **When** it completes, **Then** the world is observably unchanged — no entity created, destroyed, reparented, or moved by it.
6. **Given** a drawable entity destroyed earlier in the same frame, **When** extraction runs, **Then** it contributes no item, the remaining items are still produced, and the frame does not fail.
7. **Given** more drawable entities than the stated upper bound allows, **When** the bound is reached, **Then** the excess is dropped deterministically, the frame does not fail, and the drop is observable to diagnostics.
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

As a game developer, the world I compose renders identically whether it is running on Windows or on Android — same orientation, same framing, same placement on screen.

**Why this priority**: The two supported targets disagree about the coordinate convention of the space geometry is projected into. If that difference is not pinned and measured, the first Android build renders mirrored or inverted and nothing in the engine says whose fault it is. It is separated from User Story 1 because a single-platform slice is genuinely useful first, and because the convention has to be established by measurement before it can be relied on.

**Independent Test**: Run the projection and view-construction expectations as headless tests on both instruction sets, then run one visual confirmation on each platform with a known asymmetric arrangement of entities, so a mirrored or inverted result cannot pass.

**Acceptance Scenarios**:

1. **Given** the same world state and the same viewpoint, **When** a frame is drawn on each supported platform, **Then** the visible result matches in orientation, framing, and on-screen placement. *(Depth ordering is deliberately excluded: no depth buffer exists in this feature, so overlapping items resolve in submission order on both platforms and the criterion would pass without measuring anything.)*
2. **Given** the projection and view expectations, **When** they run on each supported instruction set, **Then** they agree within the pinned numeric tolerance.
3. **Given** a game supplying field-of-view and depth-range values, **When** the projection is built, **Then** the game supplies neither the aspect ratio nor the target's coordinate convention.
4. **Given** a degenerate field-of-view or an inverted depth range, **When** the projection is requested, **Then** the request is rejected deterministically rather than producing a silently wrong image.

---

### User Story 4 - The project stops owning GPU work (Priority: P2)

As a game developer, my project contains no graphics resources, no drawing code, and no reference to graphics contracts — drawing is entirely the engine's job.

**Why this priority**: The engine currently carries the sample's drawing in a private path it was never meant to own, explicitly recorded as debt. This story repays it. It is separable because it changes who owns existing behaviour rather than adding behaviour, and it is verified structurally rather than visually.

**Independent Test**: Scan the project's sources and build inputs for any reference to graphics contracts used for ordinary lifecycle or drawing; confirm zero. Confirm the engine's temporary private drawing path no longer exists, and that the existing presentation-surface lifecycle tests still pass unchanged.

**Acceptance Scenarios**:

1. **Given** the project's sources and build inputs, **When** they are scanned, **Then** no graphics contract is referenced for ordinary game lifecycle or drawing. Its shader content is not part of this check — content is what a project is supposed to own.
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

- **FR-001**: A game MUST be able to mark which of its entities are drawable, and to report which entity the world is seen through and with what field of view and depth range, without referencing any graphics device, frame, command recorder, presentation surface, matrix, or render extent.
- **FR-002**: The simulation container — not the game and not a framework module — MUST perform the extraction pass that turns its drawable entities into snapshot items, exactly once per frame, in the frame phase reserved for building the render snapshot, and MUST NOT run it when no world is playing.
- **FR-003**: The extraction pass MUST be read-only with respect to world state, and the contract MUST express that restriction rather than only documenting it.
- **FR-004**: The render snapshot MUST be a self-contained value: no reference into world storage, and nothing that requires the world to interpret it.
- **FR-005**: The render snapshot MUST be valid only from the moment it is built until the end of that frame's drawing step, and the contract MUST state that lifetime.
- **FR-006**: Building the snapshot from an unchanged world MUST produce identical contents in an identical order on every frame.
- **FR-007**: A steady-state frame MUST perform no new memory allocation to build the snapshot.
- **FR-008**: The engine MUST bring every entity's world placement up to date once per frame, after all destruction for that frame has been applied and before the snapshot is built.
- **FR-009**: A placement changed during a gameplay update MUST be reflected in the same frame's snapshot, for the entity itself and for every descendant.
- **FR-010**: The drawing step MUST read only the snapshot and MUST NOT read world state.
- **FR-011**: Each drawn item MUST be positioned by its own recorded placement; no placement may originate in the drawing code.
- **FR-012**: The simulation container MUST NOT store, select, or name a viewpoint. Which entity the world is seen through is a game rule reported from above it, and the runtime resolves that report into matrices.
- **FR-013**: The runtime MUST supply the view extent's aspect ratio when a projection is built, so a game never states it and never learns the render extent.
- **FR-014**: Knowledge of how supported targets differ in their projection coordinate convention MUST reside in exactly one place, and that place MUST NOT be a public contract. Research [R1](research.md) established that the place is the private graphics adapter, which already normalizes the difference, so one projection is correct on both targets.
- **FR-015**: The same world state MUST produce a matching visible result on every supported platform.
- **FR-016**: An entity that is not alive MUST contribute no snapshot item, and an invalid, destroyed, or foreign identity presented as the viewpoint MUST produce a frame that draws nothing rather than an undefined view. Neither may fail the frame.
- **FR-017**: The number of drawable items MUST have a stated upper bound; reaching it MUST drop the excess deterministically, MUST NOT fail the frame, and MUST be observable to diagnostics.
- **FR-018**: Degenerate viewpoint or view-extent values MUST be rejected deterministically rather than producing an undefined image.
- **FR-019**: A game that describes nothing to draw, and a host with no graphics device at all, MUST both still run and shut down normally.
- **FR-020**: The project MUST NOT own graphics code or reference graphics contracts for ordinary game lifecycle or drawing. Project-authored *content*, including its shaders, stays project-owned — that is the standing rule in `Engine/Shaders/README.md` and this feature does not change it.
- **FR-021**: The engine's temporary private drawing path MUST be removed once its behaviour has a permanent owner.
- **FR-022**: Rendering resources MUST be released before the graphics device at shutdown, and MUST be re-established when a presentation surface is replaced.
- **FR-023**: The render modules MUST NOT depend on the world container, on a framework module, or on a project, and their build inputs MUST make that checkable.
- **FR-024**: The architecture gate that forbids reserved gameplay vocabulary MUST cover the new render modules.

### Key Entities

- **Render snapshot**: everything one frame needs in order to be drawn — a viewpoint and an ordered set of drawable items. Built by the engine: the simulation container contributes its drawable entities and the game contributes only its reported viewpoint (FR-002, FR-012). Owned by the engine, consumed by the drawing step, and self-contained by rule.
- **Drawable item**: one thing to draw, carrying a stable opaque identifier for ordering and diagnostics, and the world placement to draw it at. The identifier is never resolved back against the world.
- **Drawable record**: a per-entity mark saying this entity should appear in the snapshot. Owned by the simulation container alongside the transform record; set from above it. The second built-in record, not an instance of a component system.
- **Viewpoint**: the pair of transformations that turn world placements into what is seen. Reported per frame from above the simulation as an entity plus field-of-view and depth-range values, and resolved by the runtime into matrices. Not stored by the simulation container.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Two entities placed differently in the same world are visibly distinct and correctly positioned on both supported platforms, from identical world state.
- **SC-002**: A placement changed during a gameplay update appears in the same frame's snapshot in 100% of automated trials, for the entity and for all of its descendants.
- **SC-003**: Building the snapshot from an unchanged world 1,000 consecutive times produces identical contents and ordering every time, and the item storage's capacity is unchanged from the second frame onward. *(Capacity stability is the measurable stand-in for FR-007's no-allocation intent. Counting allocations directly would need an instrumented allocator the engine does not have; claiming a number nothing measures would be worse than measuring the proxy and saying so.)*
- **SC-004**: The project's sources and build inputs contain zero references to graphics contracts for ordinary game lifecycle or drawing, verified mechanically rather than by review.
- **SC-005**: The projection and view expectations agree within the pinned numeric tolerance on both supported instruction sets.
- **SC-006**: A window resize preserves the world, its entity identities, and their placements, and drawing continues; a device presentation-surface loss and recreation resumes drawing the same entities at the same placements.
- **SC-007**: Session shutdown releases rendering resources before the graphics device, asserted by an ordering test, and 20 consecutive surface replacement cycles complete with no failed frame and no growth in the count of live rendering resources. *(Originally written against "the platform's validation layer". Nothing in JetEngine enables or reads one today, so that wording named a mechanism the project does not have. Enabling the Direct3D 12 debug layer and Vulkan validation is worth doing and is its own piece of work, not a hidden prerequisite of this feature.)*
- **SC-008**: The full architecture gate set passes, including the vocabulary gate extended over the new render modules.

## Assumptions

- [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md), accepted 2026-08-15, authorizes the two new engine modules, the extraction seam, the value-snapshot rule, and the absence of a viewpoint record. This specification implements that decision and does not reopen it.
- The existing built-in triangle geometry is reused as the temporary drawable primitive. No mesh, material, texture, shader authoring, or asset loading is in scope; those follow the asset foundation.
- No visibility culling, sorting, batching, instancing, or lighting is in scope. Snapshot ordering is whatever order the game described, and that order is required only to be stable.
- No framework module is created. Extraction belongs to the simulation container per [09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md); the gameplay framework's future job here is only to answer which entity the world is seen through, which the sample project answers directly while that layer has no source.
- The engine remains single-threaded. The value-only snapshot rule exists so that a render thread stays a private change later, but no concurrency is introduced here.
- Raw input remains unwired. The viewpoint entity is placed programmatically by the game, not driven by a player. Interactive control is a separate feature.
- Both required spikes were run on 2026-08-15 and are resolved in [research.md](research.md). No implementation task may reopen them. R1 found that the pinned foundation already normalizes the projection coordinate difference inside its own backend, so one projection serves both targets and no engine-owned convention type is added — ADR-0009's decision text was corrected in place to match. R2 selected one uniform buffer per frame-in-flight holding the view-projection matrix and an array of item matrices, consumed by a single instanced draw.
- The two Android verification obligations deferred by feature 005 — a native ARM64 run, and a real-device surface-resume run — are inherited. This feature's Android criteria (SC-001, SC-005, SC-006) face the same hardware constraint, and any leg that cannot be run on ARM silicon must be recorded in this feature's closure the same way rather than claimed.
- The drawable upper bound is a fixed, documented constant chosen to be far above the sample's needs; it exists to make overflow a defined outcome, not to express a performance target.
