# Feature Specification: World Entity and Transform Storage

**Feature Branch**: `005-world-entity-transform`

**Created**: 2026-08-08

**Status**: Implemented and closed 2026-08-12 — see [closure.md](./closure.md).
Two verification obligations are deferred to hardware and named there: a native
ARM64 run closing SC-002, and a real-device surface-resume run closing the
device leg of SC-003.

**Input**: User description: "World entity and transform storage (roadmap Sequence 2, items 003.06-003.14), implementing accepted ADR-0008. Add to the Engine World module: a generation-checked entity identity handle; entity creation, liveness inspection, and deferred destruction through the existing deferred-release queue, replacing the synthetic release-token test seam; one implicit built-in transform record per entity with local-transform access, parent assignment rejecting self-parenting, dead entities, and cycles, and world-transform propagation per the pinned math convention. Public contract exposes handles and copies only. Entities, their identities, and their transforms must survive an Android-style presentation-surface replacement, and everything must be unit-testable headless on both platforms."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Populate and clear a world with safe entity identities (Priority: P1)

As a game developer, I can create entities in a world I am populating or playing, hold on to their identities, and request their destruction, and a retained identity for a destroyed entity is always rejected deterministically instead of silently touching some other entity.

**Why this priority**: This is the capability ADR-0008 exists to provide and the first time a World contains anything at all. Every other story in this feature stores its data on an entity, so identity and destruction safety are the foundation the rest stands on. It also gives the engine's deferred-release safe point its first production producer, replacing the synthetic test seam.

**Independent Test**: Populate a world with several entities, destroy some during gameplay updates, and verify after the frame's release safe point that destroyed identities report not-alive and are rejected by every operation, while surviving entities are unaffected — entirely from a headless test host.

**Acceptance Scenarios**:

1. **Given** a world open for population or play, **When** the game creates several entities, **Then** each returned identity is valid, distinct, and reports alive.
2. **Given** an entity destruction requested during a gameplay update, **When** the update completes, **Then** the entity still reports alive until the frame's designated release safe point and reports not-alive afterwards; no entity state is released while gameplay is executing.
3. **Given** a destroyed entity whose storage slot is later reused by a new entity, **When** the old identity is presented to any operation, **Then** the operation rejects it without observing or mutating the new entity.
4. **Given** a destruction request for an identity that is invalid, already pending destruction, or already destroyed, **When** the request is made, **Then** it is refused or absorbed as a safe no-op and no state changes.
5. **Given** a world ending play with entities still alive, **When** the world is destroyed, **Then** all remaining entities are released by the world's own teardown without individual destruction requests.
6. **Given** a world that is ending play or destroyed, **When** entity creation is attempted, **Then** it is rejected with a named failure and no entity is created.

---

### User Story 2 - Place entities in the world (Priority: P1)

As a game developer, I can give each entity a position, rotation, and scale and read it back, so that entities are things located in the world rather than bare identities.

**Why this priority**: A transform per entity is the minimum data that makes entities useful, and it is the exact data the next feature (render-scene extraction) will snapshot. Without it, User Story 1 produces identities with nothing to extract.

**Independent Test**: Create an entity, verify its transform defaults to identity, write a translation, rotation, and scale, read them back, and verify the values round-trip — headless, with no hierarchy involved.

**Acceptance Scenarios**:

1. **Given** a newly created entity, **When** its transform is read, **Then** both its local placement and its world placement are the identity.
2. **Given** an entity with a written local translation, rotation, and scale, **When** the local transform is read back, **Then** the values round-trip within numeric tolerance.
3. **Given** an invalid or destroyed identity, **When** a transform read or write is attempted, **Then** the operation is rejected and no stored transform changes.
4. **Given** any public transform read, **When** the result is returned, **Then** it is a copy; no public operation exposes a pointer or reference into world-owned storage.

---

### User Story 3 - Compose entities into hierarchies (Priority: P2)

As a game developer, I can attach one entity to another so that a child is placed relative to its parent, and the world computes final placements by propagating a parent's placement to its descendants.

**Why this priority**: Hierarchy is what turns individual placements into composed scenes and is required by the vertical slice's goal of two entities with different, correctly composed world transforms. It builds directly on Stories 1 and 2 but is separable: a world with only root entities is already useful.

**Independent Test**: Build a three-level chain, update transforms, and verify each level's world placement equals its parent's world placement composed with its own local placement; verify each invalid attachment is rejected — headless.

**Acceptance Scenarios**:

1. **Given** two alive entities, **When** one is assigned as the other's parent, **Then** the assignment succeeds and the child's world placement becomes its parent's world placement composed with the child's local placement after the next transform update.
2. **Given** an attachment that would create a cycle, attach an entity to itself, or attach to an invalid or destroyed identity, **When** the assignment is attempted, **Then** it is rejected and no relationship changes.
3. **Given** a three-level hierarchy with non-identity local placements, **When** transforms are updated, **Then** every level's world placement matches the composition rule within numeric tolerance.
4. **Given** a parent whose local placement changes, **When** transforms are next updated, **Then** every descendant's world placement reflects the change, and untouched independent entities are not recomputed observably differently.
5. **Given** a parent destroyed at the release safe point while its children survive, **When** the release completes, **Then** each surviving child becomes a root keeping its own local placement, and the next transform update computes its world placement from its local placement alone.

---

### User Story 4 - Entities survive losing and regaining the screen (Priority: P2)

As an engine developer, I can rely on entities, their identities, and their transforms being unaffected by a presentation-surface replacement, so that a mobile device taking the window away remains a presentation event rather than a gameplay event.

**Why this priority**: This extends an already-guaranteed lifecycle property (world survives surface replacement) to the world's new contents, and is the roadmap's stated validation gate for this sequence. It protects the other stories' guarantees on the platform where surfaces actually come and go.

**Independent Test**: Create an entity with a non-identity transform, drive an Android-style surface teardown and recreation through the existing lifecycle validation, and verify the world identity, entity identity, and transform are unchanged — then verify final shutdown still destroys the world and its entities.

**Acceptance Scenarios**:

1. **Given** a playing world containing an entity with a non-identity transform, **When** the presentation surface is torn down and recreated, **Then** the world identity, the entity identity, its liveness, and its transform are unchanged.
2. **Given** the same session, **When** final runtime shutdown runs, **Then** the world and all its entities are destroyed exactly as they are without a surface replacement having occurred.

### Edge Cases

- Destruction of the same entity is requested twice within one frame; the second request is a safe no-op and the release safe point applies the destruction exactly once.
- An entity is attached to a parent whose own destruction is already pending in the same frame; the attachment is accepted while the parent is alive, and the child is detached to a root when the destruction is applied at the release safe point.
- A transform update runs on an empty world or a world with no dirty placements; it completes as a no-op without error.
- An identity from one world is presented to a different world; it is rejected the same way as any stale identity, without mutation.
- Entity creation is attempted while the world is ending play; it is rejected with a named failure (the existing "no new objects while ending play" rule now has something to enforce).
- A local-transform write and a destruction request for the same entity occur in the same update; the write applies while the entity is alive and the destruction still applies at the release safe point.

## Requirements *(mandatory)*

### Functional Requirements

**Entity identity and lifetime**

- **FR-001**: The world MUST let its owner-facing consumers create entities while the world is open for population or playing, returning an identity that is valid, unique among alive entities, and stable for that entity's lifetime.
- **FR-002**: A default-constructed entity identity MUST be invalid, identities MUST be inspectable for validity and comparable for equality, and an identity MUST carry no lifetime of its own.
- **FR-003**: The world MUST report whether an identity refers to an alive entity without mutating any state; invalid identities and identities from other worlds MUST report not-alive.
- **FR-004**: Entity destruction MUST always be a request: recorded at call time, applied only at the frame's designated release safe point, and never during gameplay execution. The requesting caller MUST be able to observe the entity as alive until the safe point applies the destruction.
- **FR-005**: Requesting destruction of an invalid, already-pending, or already-destroyed identity MUST be a deterministic safe no-op that mutates nothing.
- **FR-006**: Reuse of a destroyed entity's storage slot MUST make every previously issued identity for that slot permanently rejectable, so a stale identity can never observe or mutate a successor entity.
- **FR-007**: Entity destruction MUST become the deferred-release safe point's production producer, and the synthetic release-token test seam MUST be removed from the world's public contract in this same feature.
- **FR-008**: Entity creation MUST be rejected with a named failure while the world is ending play or destroyed.
- **FR-009**: World teardown MUST release every remaining entity without requiring individual destruction requests, and world destruction semantics established by the existing lifecycle MUST be unchanged.

**Transforms**

- **FR-010**: Every entity MUST implicitly own exactly one transform record from creation, with local and world placements initialized to the identity.
- **FR-011**: The world MUST provide narrow read and write access to an entity's local placement (translation, rotation, scale); operations presented with invalid or destroyed identities MUST be rejected without mutating any stored placement.
- **FR-012**: Every public operation of the world MUST exchange identities and value copies only; no public operation may return a pointer or reference into world-owned entity storage, and the storage layout MUST remain private to the world.
- **FR-013**: Placement composition MUST follow the project's pinned math conventions (radians; translation, then rotation, then scale composition; the accepted matrix and multiplication conventions) and produce equivalent results on both supported platforms.

**Hierarchy**

- **FR-014**: The world MUST support assigning and clearing an entity's parent, and MUST reject self-parenting, invalid or destroyed participants, and any assignment that would create a cycle — all without mutating the existing relationships.
- **FR-015**: The world MUST provide a transform update that recomputes world placements so every entity's world placement equals its parent's world placement composed with its own local placement, and a root's world placement equals its local placement.
- **FR-016**: Changing an entity's local placement or parent MUST cause that entity and all its descendants to be recomputed by the next transform update.
- **FR-017**: When a parent's destruction is applied at the release safe point, each surviving child MUST be detached to become a root, keeping its local placement unchanged.

**Lifecycle integration and boundaries**

- **FR-018**: The world identity, every alive entity identity, entity liveness, and stored transforms MUST be unchanged by a presentation-surface replacement, extending the existing lifecycle validation; final runtime shutdown MUST still destroy the world and all its entities.
- **FR-019**: Every capability above MUST be exercisable and verifiable headless — with no graphics device, window, or presentation surface — through the existing headless validation approach.
- **FR-020**: The engine's world module MUST gain no gameplay vocabulary or semantics (actor, pawn, controller, game mode, camera); the existing architecture boundary enforcement MUST continue to pass unchanged in scope.

### Key Entities

- **Entity identity**: A small value that names one entity within one world. It distinguishes both *which world issued it* and *which occupancy of a storage slot it names*, so an identity retained past its entity's destruction — or carried across a world transition into a different world — is permanently rejectable. Carries no lifetime; observation only.
- **Entity**: The world-owned thing an identity names. Has exactly one transform record; owns no other data in this feature.
- **Transform record**: An entity's placement — a local placement (translation, rotation, scale), a derived world placement, an optional parent reference, and a needs-recompute marker. Owned and stored privately by the world.
- **Deferred-release queue**: The world's existing safe-point mechanism for applying destruction between gameplay updates. Gains entity destruction as its first production producer; loses its synthetic test seam.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: 100% of operations presented with a stale or invalid entity identity are rejected without side effects, across every automated suite; no test can construct a stale identity that observes another entity.
- **SC-002**: A world of at least three hierarchy levels with non-identity placements produces world placements matching the composition rule within numeric tolerance, with identical results on both supported platforms.
- **SC-003**: After an Android-style presentation-surface replacement, 100% of pre-existing entity identities, liveness states, and transforms are observably unchanged, while final shutdown still destroys the world.
- **SC-004**: Every behavior in this feature is verified by automated tests that run with no graphics device or window, and both platform builds remain green.
- **SC-005**: The synthetic release-token seam no longer exists in the world's public contract, and the deferred-release safe point is exercised exclusively by real entity destruction in all suites.
- **SC-006**: Destruction requested during a gameplay update is never applied during that update in any recorded frame — 100% of applications occur at the designated release safe point, as observed by the existing phase-order instrumentation.

## Assumptions

- Single-threaded access per the engine's existing threading model: all world operations occur on the thread that drives the frame, as today; no new concurrency guarantees are introduced.
- The generation mechanism's capacity is large enough that slot-reuse exhaustion is not reachable in realistic sessions; exhaustion behavior is out of scope.
- The world-distinguishing part of an identity is likewise wide enough that two worlds in one process cannot share it in a realistic session; exhaustion behavior is out of scope for the same reason.
- Destroying a parent detaches surviving children to roots (keeping local placements) rather than destroying them recursively or blocking the destruction; recursive destruction can be layered on later without contract changes.
- Entity capacity is bounded only by memory; no fixed entity budget or per-world limit is introduced.
- No component system, no gameplay object layer, no serialization, no render extraction, and no camera record are part of this feature (they are later roadmap items); the transform record is a built-in, not an instance of a generic mechanism.
- The existing lifecycle, frame-phase order, and world-transition behavior from the accepted core-lifecycle feature are unchanged except where this specification explicitly extends them (release-queue producer, surface-replacement validation).
