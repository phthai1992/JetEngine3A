# Feature Specification: Object Runtime Core

**Feature Branch**: `008-object-runtime-core`

**Created**: 2026-08-20

**Status**: Draft

**Input**: User description: "Object runtime core — authorized by ADR-0011 (accepted 2026-08-20), stages 1 and 2 only. Add `Engine/Source/Runtime/ObjectRuntime` at layer L2, the tier `09-runtime-layers.md` reserved and left empty. Stage 1 is identity, table, and base class: an `ObjectId {index, generation}` value handle with the same observation-only semantics `EntityId` has; a `class Object` with a virtual destructor that is non-copyable, non-movable, and knows the identity the table assigned it; and an `ObjectTable` with two registration modes — Owned, which allocates and owns the instance and destroys it at a safe point, and Registered, which records identity and type for an instance owned elsewhere and releases it immediately on unregister. Destruction has two forms: `Destroy` records a request applied at the `DeferredRelease` flush, and `DestroyImmediate` destroys at once and is legal only inside a safe point. `EngineRuntime` owns the table and flushes it as step 1 of `DeferredRelease`, before the World release flush and the transform settle. Every reference between objects is an `ObjectId` validated on use: no strong pointer type, no weak pointer type, no reference collector, no garbage collector. Stage 2 is class-level type identity and construction by name: a `ClassInfo` carrying name, parent, size and an optional factory; a `JET_OBJECT_BODY`/`JET_OBJECT_IMPL` macro pair installing `Super`, `StaticClass()`, `GetClass()` and the factory; `Cast<T>` and `IsA<T>` walking the parent chain; and a `ClassRegistry` mapping a name to a class so configuration can name a type and get an instance. Class-level identity only — no property table, no field registration, no serialization, no reflection, no code generation. The module may depend on `Core` alone and must declare no edge to any module above it. The tier must not land bare: `Projects/Sandbox` must construct an object from a configured type name, destroy it, and observe the table's live count return to zero. Out of scope: ADR-0011 stage 3 — `World` becoming an `Object`, the widened `EntityId`, the `dirty` flag move, and the deletion of `WorldId` — which waits for its own consumer; and every form of garbage collection, property reflection, and code generation, which ADR-0011 rejects outright."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - A reference to a destroyed object never lies (Priority: P1)

As a game developer, I create an object, keep a reference to it, and later it is
destroyed — perhaps by code I did not write. When I use my reference, the engine
tells me the object is gone. It never hands me a different object that happens to
have moved into the same place, and it never crashes.

**Why this priority**: This is the property the whole tier exists to provide, and
it is the property that makes an object tier safe to build on without a garbage
collector. Every other story assumes it. ADR-0011's rationale rests on it
explicitly: safety comes from the handle, not from a collector.

**Independent Test**: From a headless test, create an object, keep its identity,
destroy it, let the release flush run, create a second object that reuses the
same storage, and confirm the first identity resolves to nothing while the second
resolves to the new object.

**Acceptance Scenarios**:

1. **Given** a live object and its identity, **When** the identity is resolved,
   **Then** it yields that object.
2. **Given** an object whose destruction has been requested but not yet applied,
   **When** the identity is resolved, **Then** it still yields that object —
   destruction is a request, not an immediate effect.
3. **Given** an object destroyed and released, **When** its identity is resolved,
   **Then** nothing is yielded and nothing is observed or mutated.
4. **Given** storage reused by a new object, **When** the previous occupant's
   identity is resolved, **Then** nothing is yielded — the new object is
   unreachable through the old identity.
5. **Given** an identity that was never issued, or the invalid identity,
   **When** it is resolved, **Then** nothing is yielded and no storage is read.

---

### User Story 2 - Destruction happens at one predictable moment (Priority: P1)

As an engine maintainer, I need to know exactly when an object's memory goes
away, so that nothing is mid-traversal when it happens and so that a frame's cost
does not vary with what the garbage happens to be.

**Why this priority**: The engine already releases World-owned storage at one
named point in the frame. A second release mechanism that fires at a different or
unpredictable moment would undo the frame-consistency guarantee ADR-0007
established. This story is what makes the new tier fit the existing lifecycle
instead of sitting beside it.

**Independent Test**: From the headless host, request destruction during the tick
part of a frame and confirm the object is still resolvable until the release
phase runs, then gone; and confirm the object flush is observed before the World
release flush and before the transform settle.

**Acceptance Scenarios**:

1. **Given** a destruction request made at any point in a frame, **When** the
   frame reaches its release phase, **Then** the object is destroyed there and
   not before.
2. **Given** the release phase runs, **When** its steps are observed, **Then**
   the object flush happens first, the World release flush second, and the
   transform settle last.
3. **Given** a destruction request for an object already awaiting destruction,
   **When** the request is repeated, **Then** it is a safe no-op that still
   reports success and does not queue the object twice.
4. **Given** an owner that must release what it owns before something those
   objects borrow disappears, **When** it destroys them immediately inside a safe
   point, **Then** they are gone at once and their identities are rejected from
   that moment.
5. **Given** an instance owned outside the table, **When** its owner unregisters
   it, **Then** its identity is rejected immediately rather than at the next
   release phase, because the owner is about to destroy it.

---

### User Story 3 - Configuration names a type and the engine builds it (Priority: P1)

As a game developer, my configuration says a type by name and the engine gives me
an instance of that type. If I misspell the name, I get a clear rejection rather
than a crash, a wrong object, or a silently empty base instance.

**Why this priority**: This is the capability the product direction requires.
JetEngine has no editor and no scripting language, so configuration is the only
way content reaches the engine other than code, and nothing in the engine can
turn a name into an object today. It is also what stops this feature landing a
tier with no consumer.

**Independent Test**: From the game project, read a configured type name, ask the
engine for an instance, use it, release it, and confirm the table reports nothing
left alive. Repeat with a name that is not registered and confirm the failure is
reported rather than thrown or crashed.

**Acceptance Scenarios**:

1. **Given** a registered type name, **When** an instance is requested by that
   name, **Then** an instance of that exact type is created and its identity is
   returned.
2. **Given** a name that is not registered, **When** an instance is requested,
   **Then** the invalid identity is returned, nothing is created, and the engine
   continues.
3. **Given** a registered type that is deliberately not constructible from
   configuration, **When** an instance is requested by name, **Then** the request
   is rejected in the same way as an unknown name.
4. **Given** the game project has created objects from configuration and released
   them, **When** the release flush has run, **Then** the table reports nothing
   alive.

---

### User Story 4 - Code can ask what a reference is (Priority: P2)

As a game developer, I hold a reference to something and need to know whether it
is the kind of thing I can act on, before I act on it.

**Why this priority**: Polymorphism without a type question is unusable, and an
entity identity cannot answer it — that is one of the two gaps ADR-0011 records
as the reason this tier exists. It is P2 rather than P1 because the tier is
already valuable with identity and construction alone, and this is separately
testable on top of them.

**Independent Test**: From a headless test, build a three-level type hierarchy
plus an unrelated branch, and confirm every type question answers correctly in
both directions.

**Acceptance Scenarios**:

1. **Given** an object of a derived type, **When** it is asked whether it is its
   own type, its parent, or its grandparent, **Then** all three answer yes.
2. **Given** an object of a base type, **When** it is asked whether it is a
   derived type, **Then** the answer is no.
3. **Given** an object in one branch of the hierarchy, **When** it is asked
   whether it is a type from a sibling branch, **Then** the answer is no and no
   conversion is produced.
4. **Given** any object, **When** its class is asked for its name, **Then** the
   registered name is reported.

---

### User Story 5 - Nothing that works today changes (Priority: P1)

As an engine maintainer, adding a whole new layer must not disturb the World, the
renderer, the frame phases, or any existing test — and the new module must not be
able to reach upward into any of them.

**Why this priority**: This feature adds a tier below almost everything. Its value
evaporates if it perturbs the World storage that features 005 and 006 built, or
if its dependency direction is only a promise in a document rather than something
the build can check.

**Independent Test**: Run every existing suite unchanged, and run the architecture
boundary scans against both authored build manifests.

**Acceptance Scenarios**:

1. **Given** the existing World, EngineRuntime, RenderCore, Renderer, and
   Sandbox suites, **When** they run after this feature, **Then** all pass with
   no change to their expectations.
2. **Given** the new module, **When** the build manifests are scanned, **Then**
   it declares a dependency on `Core` and on nothing above it.
3. **Given** the new module's sources, **When** the vocabulary scan runs, **Then**
   no gameplay vocabulary appears in it.
4. **Given** the new module's public headers, **When** the public-contract guard
   compiles, **Then** no foundation type and no shared-ownership smart pointer
   appears in them.
5. **Given** a host with no graphics device, **When** the full suite runs,
   **Then** every behaviour in this feature is exercised and passes.

---

### Edge Cases

- What happens when an identity issued by one table is used against a different
  table? It must be rejected, not resolved against whatever occupies that slot.
- What happens when the same externally-owned instance is registered twice? The
  second registration must be rejected rather than issuing a second identity for
  one instance.
- What happens when an externally-owned instance is destroyed by its owner
  without being unregistered first? The table must not be left holding a
  reference that resolves to freed memory; the contract must state the owner's
  obligation and the tests must cover the correct order.
- What happens when the table is torn down while objects are still alive? It must
  destroy them in a defined order and report the count that was outstanding, so a
  leak is visible rather than silent.
- What happens when destruction is requested for an object that is already gone,
  or for the invalid identity? It must be reported as a rejection without
  touching storage.
- What happens when an object's destructor requests destruction of another
  object during the release flush? The behaviour must be defined — either
  serviced in the same flush or deferred to the next — and must not corrupt the
  queue being walked.
- What happens if the slot generation counter reaches its maximum? The behaviour
  must be documented even if the threshold is unreachable in practice.
- What happens when immediate destruction is attempted outside a safe point? The
  contract makes this a defect; the code must make it detectable in a debug
  build rather than silently corrupting state.

## Requirements *(mandatory)*

### Functional Requirements

**Identity**

- **FR-001**: An object identity MUST be a value with no lifetime of its own:
  holding one MUST NOT keep an object alive, and copying one MUST NOT affect any
  object.
- **FR-002**: There MUST be a distinguished invalid identity, and it MUST be the
  value a default-constructed identity carries.
- **FR-003**: Resolving an identity that does not name a live object MUST yield
  nothing, MUST NOT read or write the storage the identity names, and MUST NOT
  be distinguishable by the caller from any other cause of rejection.
- **FR-004**: Reusing storage MUST make every identity issued for the previous
  occupancy permanently rejectable.
- **FR-005**: An identity issued by one table MUST NOT resolve against another
  table.

**Ownership and destruction**

- **FR-006**: The table MUST support owning the instances it creates, and MUST
  release them when they are destroyed.
- **FR-007**: The table MUST support recording identity and type for an instance
  whose lifetime is owned elsewhere, without taking ownership of it.
- **FR-008**: Requesting destruction MUST record the request and leave the object
  observable until the release point; repeating the request for the same object
  MUST be a safe no-op that reports success.
- **FR-009**: Requesting destruction for an invalid or already-released identity
  MUST report failure and mutate nothing.
- **FR-010**: Releasing an externally-owned registration MUST take effect
  immediately rather than at the release point, because its owner is about to
  destroy the instance.
- **FR-011**: The system MUST provide an immediate destruction operation, MUST
  document that it is valid only where nothing is traversing object or entity
  storage, and MUST make misuse detectable in a debug build.
- **FR-012**: Deferred destruction MUST be applied at the engine's release phase,
  and MUST be applied before World-owned storage is released and before world
  placements are settled in that same phase.
- **FR-013**: The table MUST report how many objects are currently alive, so a
  caller can assert a clean teardown.
- **FR-014**: Tearing down the table with objects still alive MUST destroy them
  in a defined order and MUST make the outstanding count observable.

**Type identity and construction**

- **FR-015**: Every object MUST be able to report its class, and every class MUST
  be able to report its name and its parent, up to a root with no parent.
- **FR-016**: Code MUST be able to ask whether an object is of a given class or
  of any of that class's ancestors, and MUST get a negative answer for an
  unrelated class.
- **FR-017**: A conversion to a class the object is not MUST yield nothing rather
  than an invalid object.
- **FR-018**: Declaring a class as part of this tier MUST require exactly one
  declaration-site marker and one definition-site marker, and MUST NOT require a
  build step, a generated file, or a hand-maintained registry entry per class
  beyond those markers.
- **FR-019**: A name MUST be resolvable to a class, and a class MUST optionally
  carry the ability to construct an instance of itself.
- **FR-020**: Requesting an instance by an unregistered name, or by the name of a
  class that carries no construction ability, MUST return the invalid identity
  and create nothing.
- **FR-021**: The tier MUST NOT record, expose, or require any per-field
  information about a class.

**Placement and boundaries**

- **FR-022**: The new module MUST depend on the foundational engine module only,
  and MUST declare no dependency on any module above it — including World, the
  engine runtime, any graphics module, any framework module, and any project.
- **FR-023**: Both authored build manifests MUST express that restriction in a
  form the existing architecture scans can check.
- **FR-024**: The new module MUST contain no gameplay vocabulary, and the
  existing vocabulary scan MUST cover it.
- **FR-025**: The new module's public headers MUST expose no foundation type and
  no shared-ownership smart pointer.
- **FR-026**: The engine runtime MUST own exactly one table instance for a
  session, and MUST pass it explicitly to whoever needs it; there MUST be no
  ambient or process-wide instance.
- **FR-027**: A test MUST be able to construct an independent table without any
  engine session, so two tests can hold unrelated object graphs at once.

**Consumer**

- **FR-028**: The game project MUST create at least one object from a configured
  type name, use it, release it, and observe the table report nothing alive after
  the release point.
- **FR-029**: The module MUST carry a written contract stating its ownership,
  dependencies, lifetime rules, and invariants.

**Verification reach**

- **FR-030**: Every behaviour above MUST be verifiable with no graphics device.
- **FR-031**: The module and its tests MUST compile for the Android 64-bit
  target before the feature is considered complete.

### Key Entities

- **Object identity**: A value naming at most one object in one table. Carries a
  storage position and an occupancy counter. Has no behaviour beyond validity and
  equality, and no lifetime.
- **Object**: The common base of everything in this tier. Has a destructor that
  runs when the object is released, cannot be copied or moved, and knows the
  identity it was given.
- **Object table**: The owner and resolver. Holds every live object, hands out
  identities, answers resolution, records destruction requests, and applies them
  at the release point. Owned by the engine session; a test may hold its own.
- **Class description**: What a class is — its name, its parent, its size, and
  optionally how to construct one. Shared by every instance of that class.
- **Class registry**: The name-to-class map that lets configuration name a type.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Across at least 100 create-and-release cycles that reuse the same
  storage, a retained identity from an earlier cycle never resolves to a later
  object — the count of incorrect resolutions is zero.
- **SC-002**: After the game project creates and releases every object it made
  from configuration, the number of objects reported alive is zero.
- **SC-003**: A type question answers correctly for every pair in a three-level
  hierarchy plus one unrelated branch — 100% of the pairs, in both directions.
- **SC-004**: A configured type name that is not registered produces a reported
  rejection in 100% of attempts, and produces zero crashes and zero partially
  constructed objects.
- **SC-005**: Every existing test suite passes unchanged after this feature —
  zero expectation changes in the World, engine runtime, render, and project
  suites.
- **SC-006**: The whole feature is exercised with no graphics device present.
- **SC-007**: The architecture boundary scans report zero upward dependencies and
  zero gameplay vocabulary for the new module.
- **SC-008**: The release phase performs its three steps in the specified order
  in 100% of observed frames.
- **SC-009**: The module and its tests compile for the Android 64-bit target.

## Out of Scope

Named so their absence is not mistaken for an oversight. Each is either deferred
by ADR-0011's follow-up work or rejected by ADR-0011 outright.

- **Stage 3 of ADR-0011**: `World` becoming an object, the widened `EntityId`,
  the `dirty` flag move, and the deletion of `WorldId`. ADR-0011's follow-up
  work gates stage 3 on having a real consumer, and this feature does not
  provide one.
- **Garbage collection** in any form — tracing, reference counting, or
  reachability declaration. Rejected by ADR-0011.
- **Property reflection, serialization, replication, and code generation.**
  Rejected by ADR-0011; a class that reads configuration parses it by hand.
- **The L6 gameplay object layer.** ADR-0011 records five constraints it must
  satisfy but does not authorize building it.
- **Per-object behaviour dispatch.** No tick, no update, no message routing.
- **Object names, outers, or packages.** A debug-only label may exist; it carries
  no lookup or ownership meaning.
- **Any change to entity storage**, the transform hierarchy, render extraction,
  or the render boundary.

## Assumptions

- The engine session is the right owner for the single table, because it already
  owns the world slot and the frame phases, and because the release point this
  feature uses is one it already sequences.
- Configuration in this feature means a type name reaching the game project by
  whatever means the project already uses; this feature does not introduce a
  configuration file format, a parser, or a schema.
- The game project's demonstration may be small — one configured type is enough
  to prove the path. Its purpose is to stop the tier landing with no consumer,
  not to build content.
- Immediate destruction has exactly one anticipated caller in the future, the
  world-closing path described by ADR-0011's L6 constraints. It ships in this
  feature because the contract is decided, even though that caller does not yet
  exist; a test stands in for it.
- The existing headless host is sufficient to exercise the release phase
  ordering, as it is for the World release flush today.
- Android verification follows the same rule as features 006 and 007: native
  compilation is required for completion, and any on-device leg without ARM64
  hardware is recorded as deferred rather than passed.
