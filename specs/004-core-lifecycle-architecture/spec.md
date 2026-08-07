# Feature Specification: Core Lifecycle Architecture

**Feature Branch**: `004-core-lifecycle-architecture`

**Created**: 2026-08-06

**Status**: Draft

**Input**: User description: "Refactor the core engine lifecycle architecture into three nested lifetimes with an ordered frame phase model, using Unreal Engine as a reference for lifetime shapes and ordering guarantees rather than as a system to copy."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Replace the current world without ending the play session (Priority: P1)

As a game developer, I can end the current world and open a different one while the play session and everything I stored on it stay alive, so that level transitions do not restart the game.

**Why this priority**: This is the capability the whole refactor exists to provide. Today the engine session, the play session, and the world are created and destroyed as one unit, so no level transition is expressible at all. Every other story in this feature is either a prerequisite for this one or a guarantee that protects it.

**Independent Test**: Run a game that opens a startup world, requests a different world after a number of updates, and inspects its own retained state afterwards. The retained state and the play-session identity must be unchanged while the world identity must differ.

**Acceptance Scenarios**:

1. **Given** a play session with a world in progress, **When** the game requests a different world, **Then** the previous world ends play and is released, a new world begins play, and the play session is neither recreated nor notified of a restart.
2. **Given** a play session that has opened three worlds in sequence, **When** its identity is inspected after each transition, **Then** the play-session identity is identical across all three and each world reports a distinct world identity.
3. **Given** a world transition is requested from inside a gameplay update, **When** the update completes, **Then** the transition is applied at the designated safe point and no object is released while gameplay is still executing.
4. **Given** a requested world cannot be opened, **When** the failure is reported, **Then** the engine holds no world, reports the named failing stage, keeps the play session alive, and does not silently reinstate the previous world.

---

### User Story 2 - Keep gameplay running when the presentation surface is gone (Priority: P1)

As an engine developer, I can let gameplay continue while no drawable surface exists, so that losing a window on a mobile device is a presentation event rather than a gameplay event.

**Why this priority**: The current design encodes "a surface exists" and "the session is running" in a single state value, which forces gameplay to stop whenever presentation stops. Mobile hosts routinely take the surface away and give it back. Separating the two is a prerequisite for correct behavior and for the world lifetime in User Story 1.

**Independent Test**: Drive a session through surface load, surface loss, several updates with no surface, and surface restore. Gameplay time and the update counter must advance across the gap while the presented-frame counter must not.

**Acceptance Scenarios**:

1. **Given** a running world and no drawable surface, **When** an update is requested, **Then** the update is accepted and gameplay time advances.
2. **Given** a running world and no drawable surface, **When** a frame is requested, **Then** the frame is skipped without an error and the presented-frame counter does not advance.
3. **Given** a surface is restored after being lost, **When** rendering resumes, **Then** the world identity, the play-session identity, and accumulated gameplay time are unchanged.
4. **Given** any lifecycle operation is attempted, **When** its preconditions are evaluated, **Then** session readiness and surface readiness are evaluated as independent conditions.

---

### User Story 3 - Exercise the whole lifecycle without a GPU or a window (Priority: P1)

As an engine developer, I can drive a complete session — startup, world transitions, updates, surface events, and shutdown — with no graphics hardware and no foundation application host, so that lifecycle behavior is verifiable in ordinary automated tests.

**Why this priority**: The lifecycle rules introduced by this feature are only trustworthy if they are continuously verified. It is also the objective proof that the engine session does not depend on the foundation application host, which is an existing architectural claim that nothing currently tests.

**Independent Test**: Run the complete session sequence from a test-only host against a non-rendering graphics stand-in, on a machine with no graphics device available, and confirm every observable lifecycle outcome matches the equivalent sequence from the production host.

**Acceptance Scenarios**:

1. **Given** a test-only host and a non-rendering graphics stand-in, **When** a full session runs from startup through two world transitions to shutdown, **Then** every lifecycle stage is reached and reported without a real graphics device.
2. **Given** the test-only host, **When** it drives the session, **Then** it uses only public engine contracts and no foundation application type.
3. **Given** a lifecycle rule defined by this feature, **When** the automated suite runs, **Then** at least one test asserts that rule.

---

### User Story 4 - Rely on a named, ordered frame sequence (Priority: P2)

As an engine developer, I can rely on a documented sequence of frame phases with stated safe points, so that where a change belongs is a decision the architecture answers rather than a judgement call at each call site.

**Why this priority**: Ordering currently exists only as prose plus the body of two methods. Naming the phases and pinning their invariants is what allows later systems — render extraction, object destruction, and eventually subsystems — to be added without renegotiating the frame.

**Independent Test**: Record the phase sequence of a running session through a diagnostic observer and compare it against the documented order, including the phases that are reserved and currently empty.

**Acceptance Scenarios**:

1. **Given** a normal frame, **When** its phases are recorded, **Then** they occur in the documented order and no phase is skipped except presentation on an unusable surface.
2. **Given** a world transition and an object-release request issued during gameplay, **When** the frame completes, **Then** the transition was applied in the designated transition phase and the release was applied in the designated release phase, never during gameplay.
3. **Given** the reserved extraction and rendering phases, **When** a session runs, **Then** no engine or game state is modified during those phases.

---

### User Story 5 - Let the host own the decision to shut down (Priority: P2)

As an engine developer, I can distinguish a failure that ends the session from a failure that does not, and the host decides what to do about it, so that recoverable problems do not silently terminate a running game.

**Why this priority**: Today every reported failure leads to teardown, and the engine tears itself down from inside startup while the host also tears it down. Ownership of that decision is split, which makes the failure paths hard to reason about and hard to test.

**Independent Test**: Inject a recoverable failure and a session-ending failure at defined stages and confirm the session survives the first, ends after the second, and that teardown is performed exactly once by the host in both cases.

**Acceptance Scenarios**:

1. **Given** startup fails at a named stage, **When** the failure is returned, **Then** only the stages that reported success are released, the session remains available for the host to finalize, and the engine has not finalized itself.
2. **Given** a gameplay update reports a failure, **When** the host receives it, **Then** the engine has not begun shutdown on its own and the host determines whether to continue or terminate.
3. **Given** a failure classified as recoverable, **When** it is reported, **Then** the play session remains alive and further operations are accepted.
4. **Given** teardown is requested more than once, **When** it runs, **Then** it completes exactly once and reports success.

---

### User Story 6 - Implement a game without receiving graphics ownership (Priority: P3)

As a game developer, I can implement the game entry contract without being handed a graphics device or being asked to record rendering commands, so that a project cannot accumulate a dependency the architecture intends to remove.

**Why this priority**: Lower urgency than the lifetime work, but the contract change is cheapest to make while exactly one project exists, and doing it in the same feature avoids breaking the game contract twice.

**Independent Test**: Compile the public game contract and confirm it exposes no graphics device, no frame, and no command-recording concept, then run the existing project and confirm its visual output is unchanged.

**Acceptance Scenarios**:

1. **Given** the public game entry contract, **When** it is compiled by the public-contract validation target, **Then** it contains no graphics device, frame, command list, or render-surface type.
2. **Given** the existing sample project, **When** it runs after the contract change, **Then** its rendered output is unchanged on every supported platform.
3. **Given** a game implementation, **When** it participates in the full lifecycle, **Then** it can complete startup, world population, updates, world teardown, and shutdown using only non-graphics contracts.

### Edge Cases

- A world transition is requested twice within one update; only one transition may be applied per frame and the later request must be either rejected with a named failure or applied on the following frame, never both applied at once.
- A world transition is requested during shutdown; shutdown must win and no new world may be created.
- The surface is lost during the frame in which a world transition is applied; the transition must complete and presentation must skip.
- Startup fails after the play session was created but before the startup world opened; the play session must be released without a world-teardown callback for a world that never began play.
- The host requests an update before any world has been opened; the engine must accept or reject it deterministically and must never treat "no world" as an error state that ends the session.
- A game requests release of an object that was already released in the same frame; the second request must be a safe no-op.
- Shutdown is requested while no world exists and no surface is loaded; teardown must still complete exactly once and report success.
- A world fails to open at startup; the engine must not enter a running state and must report the failing stage rather than running with no world.

## Requirements *(mandatory)*

### Functional Requirements

#### Lifetime tiers

- **FR-001**: The system MUST provide three distinct nested lifetimes: an engine session, a play session, and a world.
- **FR-002**: The play session MUST survive the destruction and creation of any number of worlds within one engine session.
- **FR-003**: The engine MUST own world creation, world destruction, and the ordering of both. A game implementation MUST NOT be able to create, destroy, or sequence a world itself.
- **FR-004**: The engine MUST expose an operation that requests a replacement world, and that request MUST be applied at a defined point in the frame rather than at the moment it is called.
- **FR-005**: The system MUST expose three independent monotonic identities: one that changes per engine session, one that changes per opened world, and one that changes per loaded presentation surface.
- **FR-006**: A world MUST expose a stable identity and a lifecycle phase that distinguishes "created but not yet playing", "playing", "ending play", and "released".
- **FR-007**: The engine MUST dispatch the world's begin-play notification only after every object that the game populates at world open already exists.
- **FR-008**: The engine MUST dispatch the world's end-play notification before any world-owned object is released.

#### Session and surface state

- **FR-009**: The system MUST represent session readiness and presentation-surface readiness as two independent conditions, and no operation may infer one from the other.
- **FR-010**: The system MUST accept gameplay updates while no drawable presentation surface exists.
- **FR-011**: The system MUST skip frame presentation without reporting an error when no drawable presentation surface exists.
- **FR-012**: The system MUST validate every lifecycle operation against a single declared set of preconditions, so that adding a state does not require revisiting each operation individually.
- **FR-013**: An operation rejected by its preconditions MUST report a named invalid-transition failure and MUST leave all observable state unchanged.
- **FR-014**: Existing presentation-surface behavior — resize preservation, zero-extent skip, mobile surface replacement, and full device reset — MUST remain unchanged by this feature.

#### Time

- **FR-015**: The system MUST provide a single engine-owned frame-time value carrying at minimum the gameplay delta, the unscaled delta, accumulated world time, an update counter, a presented-frame counter, and a paused indicator.
- **FR-016**: The update counter and the presented-frame counter MUST advance independently, so that a skipped presentation does not stall the update counter.
- **FR-017**: Accumulated world time MUST reset when a world begins play and MUST NOT reset for a surface change or a pause.
- **FR-018**: The system MUST provide pause and time-scaling controls that affect the gameplay delta while leaving the unscaled delta unaffected.

#### Frame phases

- **FR-019**: The system MUST define a named, ordered sequence of frame phases covering frame start, input commit, world transition, gameplay update, deferred release, render extraction, rendering, presentation, and frame end.
- **FR-020**: A world MUST be created or destroyed only during the world-transition phase.
- **FR-021**: A world-owned object MUST be released only during the deferred-release phase, and a release request issued during gameplay MUST be honored in that phase of the same frame.
- **FR-022**: The render-extraction and rendering phases MUST NOT modify engine, world, or game state.
- **FR-023**: The extraction and rendering phases MUST exist as reserved, empty stages in this feature so that later work attaches to them without changing the frame contract.

#### Failure ownership

- **FR-024**: Reported failures MUST distinguish failures that end the engine session from failures that do not.
- **FR-025**: A failed startup MUST release only the stages that reported success, in reverse order, and MUST NOT finalize the engine session on its own.
- **FR-026**: A failed gameplay update MUST NOT cause the engine to begin shutdown on its own; the decision MUST belong to the host.
- **FR-027**: Final teardown MUST be idempotent and MUST complete exactly once regardless of how many times it is requested or which stages previously succeeded.

#### Game entry contract

- **FR-028**: The game entry contract MUST expose the play session lifecycle, the startup world selection, world population, world teardown, and an optional game-level update.
- **FR-029**: The game entry contract MUST NOT expose a graphics device, a frame, a command-recording concept, or a presentation-surface type.
- **FR-030**: Rendering of the existing sample content MUST move behind engine-owned code without changing its visual output on any supported platform.

#### Observability

- **FR-031**: Lifecycle diagnostics MUST record the frame phase and the world identity in addition to the information they record today.
- **FR-032**: The automation lifecycle artifact MUST report world-open and world-close events so that world transitions are externally verifiable in the same way surface transitions are today.
- **FR-033**: Diagnostic recording MUST remain absent from release builds, as it is today.

#### Verification

- **FR-034**: The system MUST provide a test-only host that drives the complete lifecycle using only public engine contracts, with no foundation application type and no graphics hardware.
- **FR-035**: Every rule stated in this specification MUST be covered by at least one automated test.
- **FR-036**: Existing mobile surface-recreation validation MUST be extended to assert that the world identity and the play-session identity survive a surface replacement.

### Key Entities

- **Engine session**: One run of the engine. Owns the play session, the world slot, frame sequencing, time, and the presentation-surface state. Created and released by the host.
- **Play session**: The game-owned object that represents one continuous period of play. Created once per engine session and outlives every world within it. The only place where state that must survive a level change may be stored.
- **World**: One level or scene instance. Owns its objects and its accumulated time. Created and released repeatedly within a single play session. Has an explicit lifecycle phase.
- **World slot**: The engine-owned holder of the current world and of any pending transition request. Applies transitions at the defined safe point.
- **Frame time**: The engine-owned time value handed to gameplay each update. Carries scaled and unscaled deltas, accumulated world time, the two independent counters, and the paused indicator.
- **Session readiness / surface readiness**: The two independent conditions that gate lifecycle operations, replacing the single combined state used today.
- **Frame phase**: A named stage of one frame with a stated invariant, forming the ordered sequence that all frame work attaches to.
- **Failure report**: The existing named-stage failure value, extended to distinguish session-ending from recoverable failures.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: In 100% of world transitions, the play-session identity is unchanged and the world identity differs from the previous world.
- **SC-002**: A complete session — startup, at least two world transitions, updates, surface load and loss, and shutdown — can be executed and verified with no graphics hardware and no windowing system.
- **SC-003**: Across a full surface-loss and surface-restore cycle, the update counter advances every update while the presented-frame counter advances zero times during the gap; the world identity is unchanged.
- **SC-004**: Every lifecycle operation attempted from every state it is not permitted in returns a named failure and produces zero observable state changes, with no silent success.
- **SC-005**: Zero world objects and zero worlds are released outside their designated frame phase, verified by phase-ordering tests.
- **SC-006**: The public game contract contains zero graphics, frame, command, and presentation-surface types, verified by the existing public-contract validation gate.
- **SC-007**: The sample project's rendered output is unchanged on every supported platform, verified by the existing image and lifecycle validation.
- **SC-008**: Mobile surface recreation preserves world identity and play-session identity in 100% of validated runs.
- **SC-009**: Final teardown completes exactly once and reports success in 100% of runs, including after a failed startup and after a failure at each injectable stage.
- **SC-010**: 100% of the rules stated in this specification are covered by at least one automated test.

## Assumptions

- **Governance ordering**: Moving the world container out of the gameplay framework and into engine ownership requires an accepted architecture decision record before implementation begins, because the engine cannot currently sequence world transitions while the container lives in a module Engine is forbidden from depending on. This strengthens the existing `Project -> Framework -> Engine` direction rather than narrowing it, so unlike the foundation math gateway, no constitution amendment is required — only the same ADR-before-implementation ordering. Planning may proceed; implementation may not merge before that record is accepted.
- **Object model is out of scope**: This feature defines when world objects are created and released and where the release happens. It does not define what a world object is. That choice — an actor and component composition model versus generation-checked entity storage — is a separate architecture decision that supersedes the corresponding roadmap items. Until it is made, the deferred-release mechanism is specified and implemented with an empty queue.
- **Subsystem framework is out of scope**: No service registry, discovery, or dependency ordering is introduced. The three lifetime tiers and the frame phase sequence are the seats a later subsystem framework will occupy.
- **Renderer is out of scope**: The extraction and rendering phases are reserved and empty. Moving sample rendering behind engine-owned code is a contract change, not the introduction of a renderer module.
- **Threading is unchanged**: All engine, world, and game callbacks continue to execute serially on the application main thread, with the existing thread validation retained in development builds and compiled out of release builds.
- **Host set is unchanged**: The foundation application host remains the only production host. The test-only host introduced by this feature is not shipped in a game.
- **Project count is unchanged**: The existing sample project remains the only game project, which is why the game contract change is made now rather than later.
- **Device reset behavior is unchanged**: On desktop, a graphics device reset continues to end the engine session and start a new one. Preserving a play session across a device reset becomes meaningful under this design but is deliberately not attempted here.
- **World transition scope**: A transition is a full replacement of the current world. Keeping more than one world alive at a time, streaming, and partial level loading are not addressed.
- **Failure recovery scope**: When a requested world fails to open, the engine holds no world and reports the failure. It does not retry and does not restore the previous world, which has already ended play by that point. Choosing what happens next is the host's decision.
