# Feature Specification: Engine Entry Lifecycle

**Feature Branch**: `001-engine-entry-lifecycle`

**Created**: 2026-08-02

**Status**: Draft

**Input**: User description: "Plan the JetEngine base entry point and lifecycle, using the selected foundation lifecycle while keeping projects isolated from it."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Launch a project through one engine entry (Priority: P1)

As an engine developer, I can launch the Sandbox project through one engine-owned entry so that a window opens and the initial 3D proof can render without the project owning process startup or graphics-platform lifecycle.

**Why this priority**: A repeatable launch path is the prerequisite for all runtime and rendering work.

**Independent Test**: Build and launch the Sandbox executable, then verify that it opens one window, presents the triangle proof, and exits normally when the window is closed.

**Acceptance Scenarios**:

1. **Given** a valid Sandbox project configuration, **When** its executable is launched, **Then** the engine creates one runtime session and presents the initial triangle proof in a window.
2. **Given** an application window is running, **When** the user requests close, **Then** the runtime shuts down once and the process exits without an unhandled error.
3. **Given** startup cannot create a required runtime service, **When** the executable is launched, **Then** it reports the failed startup stage and exits without entering the update or render loop.

---

### User Story 2 - Run predictable engine and game stages (Priority: P1)

As an engine developer, I can rely on a documented lifecycle so that long-lived runtime state, surface-dependent render state, game updates, rendering, and shutdown occur in a safe and repeatable order.

**Why this priority**: Correct ordering prevents invalid resources, abandoned work, and game code observing a half-initialized engine.

**Independent Test**: Run a lifecycle-observer game module and verify its recorded stages match the documented normal launch, frame, resize, and shutdown sequences.

**Acceptance Scenarios**:

1. **Given** a successful launch, **When** the runtime starts, **Then** one-time engine initialization completes before game initialization and before the first update or render request.
2. **Given** a running runtime, **When** a frame is processed, **Then** input and game updates complete before that frame's render request.
3. **Given** normal shutdown, **When** the window closes, **Then** game shutdown completes before graphics and foundational services are released.

---

### User Story 3 - Recover from a render-surface change (Priority: P2)

As a developer, I can resize or restore the game window without restarting the game session so that the rendered output resumes using the new surface dimensions.

**Why this priority**: Resizing is a normal desktop interaction and proves the difference between session lifetime and render-surface lifetime.

**Independent Test**: Resize a running Sandbox window repeatedly, including minimize and restore, and verify that the triangle resumes rendering without recreating the game session.

**Acceptance Scenarios**:

1. **Given** a running, visible window, **When** it is resized, **Then** rendering resumes at the new dimensions and the game session remains active.
2. **Given** a minimized or zero-sized window, **When** a frame would otherwise render, **Then** presentation is safely deferred until a usable surface is restored.

---

### User Story 4 - Keep game projects independent of the foundation (Priority: P2)

As a game developer, I can implement a project game module against JetEngine contracts without inheriting the foundation application type or accessing native graphics objects.

**Why this priority**: This preserves the project's stated backend boundary and keeps future foundation upgrades contained.

**Independent Test**: Compile a project module that implements only the documented JetEngine game lifecycle and verify that its public headers contain no foundation types or includes.

**Acceptance Scenarios**:

1. **Given** a project game module, **When** it participates in startup, update, rendering, resize notification, and shutdown, **Then** it uses only public JetEngine contracts.
2. **Given** a foundation-specific lifecycle or graphics type, **When** project and framework public headers are validated, **Then** that type is absent.

### Edge Cases

- A required subsystem fails after earlier subsystems have started; already-started state must be released in reverse order and the process must not enter a frame.
- A close request arrives while a resize is pending; the engine must favor shutdown and not recreate render-surface state.
- A window is minimized, restored, or resized repeatedly; no update may issue presentation against an unusable surface.
- The graphics device cannot be restored; the current game session must end and the
  selected foundation host must perform its full reset/reinitialization lifecycle
  before a new session can render. This is distinct from normal resize preservation.
- A game module rejects initialization; its failure must prevent update and rendering while preserving clean engine teardown.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The system MUST provide exactly one engine-owned production entry path for a selected game project.
- **FR-002**: The entry path MUST create and own an engine runtime session, including startup, frame processing, render-surface lifecycle, and shutdown.
- **FR-003**: The system MUST keep one-time runtime initialization distinct from render-surface-dependent loading so that the latter can be repeated after a surface change without recreating the game session.
- **FR-004**: The system MUST process each normal frame in this order: collect platform events and input, update the game runtime, construct the frame's render work, submit it for presentation, and finalize the frame.
- **FR-005**: The system MUST not invoke game update or render callbacks until required engine initialization has succeeded.
- **FR-006**: The system MUST initialize the selected game module only after the engine exposes its required public runtime contracts.
- **FR-007**: The system MUST release game state before releasing the render surface, graphics services, and foundational services during normal shutdown or startup failure.
- **FR-008**: The system MUST handle close, resize, minimize, restore, and
  unrecoverable render-surface failure without issuing work against an unusable
  presentation surface; device reset MUST follow the selected foundation's full
  reset/reinitialization lifecycle rather than normal resize preservation.
- **FR-009**: The system MUST resume presentation after a successful resize or restore without reconstructing the game module or world.
- **FR-010**: The system MUST make lifecycle-stage failures visible through a human-readable diagnostic that identifies the failed stage.
- **FR-011**: Project and framework code MUST use engine-owned lifecycle and graphics contracts and MUST NOT require foundation application or native graphics types.
- **FR-012**: The system MUST provide a repeatable Triangle proof that exercises startup, a rendered frame, resize handling, and clean shutdown through the production entry path. Its automated capture MUST verify a foreground-triangle pixel predicate rather than merely the existence of a non-empty image.
- **FR-013**: The public lifecycle contract MUST document stage ordering, ownership, callback lifetime, failure behavior, shutdown behavior, and thread affinity.

### Key Entities

- **Engine runtime session**: The bounded lifetime of one launched game, from accepted startup through completed shutdown.
- **Engine entry**: The single production route that selects a project and establishes its runtime session.
- **Render surface**: The presentable window surface whose resources may be recreated independently of the game session.
- **Game module**: Project-owned provider of game initialization, update, render participation, surface-change notification, and shutdown behavior through public engine contracts.
- **World**: The smallest game-framework state object for this milestone. It has a
  stable identity and `BeginPlay`/`EndPlay` state only; actors, ECS, transforms,
  and scene management remain out of scope.
- **Lifecycle stage**: A named observable phase used to establish ordering, failure diagnostics, and teardown responsibilities.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Each of three clean `Automation|x64` Sandbox launches MUST submit its first triangle frame for presentation within 5 seconds. The timer starts when the foundation-generated `main` constructs the static `JetEngineApp` and ends at the existing host presentation call for the first frame containing the triangle; the same run must pass FR-012's foreground-pixel capture assertion. The supported development profile is Windows 10 22H2+ or Windows 11 x64, MSVC v142, at least four physical CPU cores and 16 GiB RAM, plus a current-driver Direct3D 12 discrete GPU with at least 4 GiB dedicated VRAM. Runs use staged, precompiled project shaders, no debugger or profiler, and no prior Sandbox process; clearing the operating-system file cache is not required.
- **SC-002**: A normal launch records each required startup and shutdown lifecycle stage exactly once and in documented order.
- **SC-003**: Twenty consecutive window resize or minimize/restore cycles resume visible rendering without recreating the active game session or terminating the process.
- **SC-004**: 100% of intentionally injected startup-stage failures produce a diagnostic naming the failed stage and complete without entering the update or render loop.
- **SC-005**: Public-contract validation reports zero foundation application or native graphics types in Framework and Project public headers.

## Assumptions

- The first deliverable targets the Windows desktop development environment used by this repository; other supported platforms will adopt the same public lifecycle contract later.
- The selected pinned graphics foundation will provide the private host lifecycle and graphics implementation for the first deliverable.
- The Sandbox project is the initial project selected by the production entry path and its visible triangle is sufficient proof of rendering for this feature.
- Physics, audio, networking, asset cooking, editor tooling, advanced scene rendering, and dynamic project selection are outside this feature's scope.
- Render-surface changes are handled on the application's main thread; background rendering and multi-window support are deferred.
- The feature will preserve the requirement that foundation types remain private to a designated integration boundary; the accepted architecture decision will define the exact private host and backend paths permitted to use them.
- The Sandbox game module owns one `World`; resizing the presentation surface must
  not replace that object or change its identity.
- Repeatable visual validation uses the test-only `Automation|x64` configuration.
  It compiles the relevant The Forge units and Launcher with `AUTOMATED_TESTING`,
  uses a 1280x720 client surface, and captures a deterministic frame. The capture
  passes only when the rectangle from 12.5% to 87.5% of both image dimensions contains at least 1,024 pixels matching the
  documented saturated-red triangle predicate (`R >= 180`, `G <= 130`, `B <= 130`).
