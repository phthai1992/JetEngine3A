# Feature Specification: Depth Buffer and Reverse-Z

**Feature Branch**: `007-depth-reverse-z`

**Created**: 2026-08-15

**Status**: Draft

**Input**: User description: "Depth buffer and reverse-Z — authorized by ADR-0010 (accepted 2026-08-15). Give the render surface a device-owned depth buffer so overlapping opaque items resolve by depth instead of submission order, identically on Windows D3D12 and Android Vulkan. The depth target is created by LoadRenderSurface beside the swapchain images, destroyed by UnloadRenderSurface with its surface generation, and lent to renderers through a new borrowed FrameContext::depthTarget handle — never created or destroyed by a renderer. ICommandList::ClearRenderTarget gains a defaulted depth-target parameter that clears depth to the convention's far value, which is deliberately not a caller parameter; SetRenderTarget binds depth beside colour when the frame carries one; an invalid depth handle preserves today's colour-only behaviour so the headless double and existing tests stay valid. GraphicsPipelineDesc gains two booleans, depthTest and depthWrite, both defaulting to false; the compare function is not public because it belongs to the convention, not the pipeline. RenderCore::MakePerspective switches from perspectiveLH to perspectiveLH_ReverseZ — same signature, same R1 FOV/aspect conversion, same rejection rules, near now maps to 1 and far to 0 — and every 006 hand-computed projection expectation is recomputed for reverse-Z. ForgeBackend privately sets compare GreaterEqual, depth clear 0, and a 32-bit float depth format; no public type carries the convention, on the same grounds that removed ClipSpaceConvention. SceneRenderer enables both depth flags and clears colour and depth together. Out of scope: stencil, transparency, sorting, MSAA, depth readback, shader changes, and any game-facing change — IGameInstance, ViewpointDesc, the drawable record, and the snapshot are untouched. Done when: two items at different view depths submitted in both orders produce identical images on both platforms (the decisive test that fails if the projection and compare mode ever disagree); the reverse-Z matrix matches hand-computed expectations on SSE and NEON; existing surface-lifecycle and reload suites pass with depth present across 20 recreation cycles; the Windows visual reference is re-captured with an overlapping arrangement so a depth regression is visible; Android device legs inherit the 006 hardware-deferral rule — recorded deferred, never passed, without ARM64 silicon."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Near things hide far things (Priority: P1)

As a game developer, when two of my entities overlap on screen, the one nearer
the viewpoint is the one I see — no matter which order I created them in, and
no matter which order the engine happened to describe them for drawing.

**Why this priority**: This is the whole point of the feature. Today
overlapping items resolve in description order: a far object drawn after a
near one covers it, which is wrong the moment any real scene exists. Feature
006's cross-platform criterion had to exclude depth ordering because there was
nothing to measure; this story is what makes it measurable.

**Independent Test**: From a headless test host, build a frame containing two
overlapping items at different distances from the viewpoint, once in each
description order, and confirm the recorded drawing work is identical for
both orders. Then draw one real frame and confirm the nearer item is visible
where they overlap.

**Acceptance Scenarios**:

1. **Given** two overlapping drawable entities at different distances from the
   viewpoint, **When** a frame is drawn, **Then** the nearer entity is visible
   where they overlap.
2. **Given** the same two entities described in the opposite order, **When** a
   frame is drawn, **Then** the visible result is identical to scenario 1.
3. **Given** two entities that do not overlap on screen, **When** a frame is
   drawn, **Then** both are fully visible, exactly as before this feature.
4. **Given** two overlapping entities at exactly the same distance, **When** a
   frame is drawn, **Then** the outcome is deterministic and resolves by
   description order — a documented limitation of any single depth rule, not
   claimed fixed by this feature.

---

### User Story 2 - Everything that worked keeps working (Priority: P1)

As a game developer and as an engine maintainer, nothing I already rely on
changes: my game code is untouched, a host with no graphics device still runs,
and every drawing surface that never asks for depth behaves exactly as it does
today.

**Why this priority**: This feature changes the drawing contract and the
projection's output. Its value evaporates if the change ripples into game
code or breaks the headless paths that every other test depends on. It is
separable because it is verified entirely by existing suites continuing to
pass unchanged.

**Independent Test**: Run the existing game project, headless host, and
surface-lifecycle suites unmodified against the new engine and confirm they
pass; scan the game-facing contracts and confirm they are byte-identical in
meaning — no new call, type, or obligation.

**Acceptance Scenarios**:

1. **Given** the sample project's sources, **When** the feature completes,
   **Then** they compile and run with no change beyond entity placements
   chosen to demonstrate overlap.
2. **Given** a host with no graphics device at all, **When** frames run and
   the session shuts down, **Then** behaviour is unchanged from today.
3. **Given** a drawing pipeline that does not ask for depth, **When** it
   draws, **Then** its behaviour and its description's validity are unchanged.
4. **Given** the existing presentation-surface lifecycle expectations,
   **When** they run with depth present, **Then** they pass without being
   rewritten.

---

### User Story 3 - Depth behaves identically on both platforms (Priority: P2)

As a game developer, the same overlapping scene shows the same occlusion on
Windows and on Android — the near entity wins on both, from identical world
state.

**Why this priority**: The depth mapping and its comparison are exactly the
kind of convention that can silently diverge between graphics backends. The
006 groundwork established that one projection serves both targets; this
story extends that guarantee to depth. It is separated because the
single-platform slice is independently useful and the device leg depends on
hardware.

**Independent Test**: Run the recomputed projection expectations on both
instruction sets headlessly; then draw the overlapping reference arrangement
on each platform and compare which entity is visible where they overlap.

**Acceptance Scenarios**:

1. **Given** the recomputed projection expectations, **When** they run on each
   supported instruction set, **Then** they agree with hand-computed values
   within the pinned numeric tolerance.
2. **Given** the same overlapping world state, **When** a frame is drawn on
   each supported platform, **Then** the same entity is visible where they
   overlap, with matching orientation, framing, and placement.
3. **Given** the mapping between distance and stored depth and the comparison
   used against it, **When** either is changed alone, **Then** an automated
   test fails — the two halves of the convention cannot drift apart silently.

---

### User Story 4 - Depth survives losing and regaining the screen (Priority: P3)

As a game developer, resizing the window, backgrounding the app, or rotating
the device never leaks drawing resources or changes which entity wins an
overlap afterwards.

**Why this priority**: The engine already preserves worlds and placements
across surface replacement; this story confirms the new per-surface resource
follows the same lifecycle rather than leaking or resetting. It validates the
combination and is last because it adds no new capability.

**Independent Test**: Drive repeated surface teardown and recreation from the
automation host and confirm the overlap result is unchanged after each cycle
and that drawing resources do not accumulate.

**Acceptance Scenarios**:

1. **Given** a running session drawing overlapping entities, **When** the
   window is resized, **Then** the same entity wins the overlap at the new
   extent and drawing continues.
2. **Given** repeated surface loss and recreation cycles, **When** each cycle
   completes, **Then** the overlap result is unchanged and the count of live
   drawing resources does not grow.
3. **Given** a session shutting down, **When** teardown runs, **Then** every
   drawing resource — including the surface's depth resource — is released
   before the graphics device, in the existing order.

---

### Edge Cases

- **Two items at exactly equal depth**: resolved deterministically by
  description order. Inherent to a single depth rule; documented, not fixed.
- **A frame that carries no depth resource** (headless double, test hosts):
  colour-only behaviour, exactly as today. Never an error.
- **Zero-sized or unavailable presentation surface**: the frame is skipped, as
  it already is today; no depth work happens.
- **Surface replaced between building a frame's snapshot and drawing it**: the
  frame is abandoned safely, as today; the next frame draws with the new
  surface's depth resource.
- **A degenerate projection request**: rejected deterministically exactly as
  before — the rejection rules do not change with the mapping.
- **Distant geometry precision**: the chosen depth mapping concentrates
  floating-point precision at the far end, so far-apart surfaces at distance do
  not flicker into each other — the reason the mapping was chosen while the
  engine has no content to revalidate.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: Every drawable presentation surface MUST provide a depth
  resource sized to its extent, created and destroyed with the surface by the
  engine. Drawing code borrows it; nothing outside the engine creates,
  destroys, or resizes it.
- **FR-002**: Where two opaque items overlap on screen, the item nearer the
  viewpoint MUST be the visible one, regardless of the order the items were
  described.
- **FR-003**: The drawn result MUST be identical for every description order
  of the same items, except items at exactly equal depth, which resolve by
  description order and are documented as such.
- **FR-004**: The mapping between distance and stored depth, and the
  comparison applied against it, MUST agree with each other, MUST appear in
  no public contract, and MUST be pinned by an automated test that fails if
  either half changes alone.
- **FR-005**: Clearing the drawing surface MUST clear depth together with
  colour, and the cleared depth value MUST NOT be selectable by the caller.
- **FR-006**: Each drawing pipeline MUST opt into depth testing and depth
  writing independently; a description that does not opt in remains valid and
  behaves exactly as before this feature.
- **FR-007**: A frame that carries no depth resource MUST behave exactly as
  today — colour-only, no failure — so hosts without a graphics device and
  existing test doubles remain valid without modification.
- **FR-008**: Projection construction MUST keep its existing inputs,
  conversion, and rejection rules; only the produced depth mapping changes.
- **FR-009**: Every existing hand-computed projection expectation MUST be
  recomputed for the new mapping and MUST pass on both supported instruction
  sets within the pinned numeric tolerance.
- **FR-010**: Surface resize, loss, recreation, and shutdown MUST manage the
  depth resource through the existing surface lifecycle with no new caller
  obligation, releasing it with its surface generation and before the
  graphics device at shutdown.
- **FR-011**: The game-facing contract MUST NOT change: no new type, call,
  parameter, or behaviour is visible to a game, and the sample project
  changes only its entity placements.
- **FR-012**: The same overlapping world state MUST produce the same visible
  occlusion on every supported platform.

### Key Entities

- **Depth resource**: a per-surface record of the nearest distance drawn at
  each pixel so far. Owned by the engine with the surface, borrowed by the
  drawing step, invisible to games.
- **Depth convention**: the agreed pair — how distance maps to stored depth,
  and how new fragments are compared against it. Lives only inside the
  engine, in as few places as possible, pinned by tests; no consumer can
  select or observe it.
- **Pipeline depth participation**: two independent opt-ins per drawing
  pipeline — test against depth, and record depth — both off by default.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Two overlapping items at different depths, described in both
  orders, produce identical drawn results in 100% of automated trials, with
  the nearer item visible — verified headlessly on the recorded drawing work
  and visually on each supported platform.
- **SC-002**: The recomputed projection expectations match hand-computed
  values within the pinned numeric tolerance on both supported instruction
  sets.
- **SC-003**: The existing surface-lifecycle, reload, headless, and project
  suites pass with no assertion weakened or rewritten in intent — the only
  edits to a pre-existing test are the mechanical signature updates the
  widened clearing contract forces on every implementation of it, which change
  no behaviour because the new parameter defaults to absent; 20 consecutive
  surface replacement cycles complete with no failed frame and no growth in
  live drawing resources.
- **SC-004**: The game-facing contracts are unchanged, verified by the sample
  project compiling and passing with placement-only changes.
- **SC-005**: The Windows visual reference is re-captured with an overlapping
  arrangement, and the occlusion in it matches the hand-computed expectation
  of which item is nearer.
- **SC-006**: The full architecture gate set passes unchanged.
- **SC-007**: An automated test fails when the depth mapping or the depth
  comparison is changed without the other — demonstrated by mutation during
  review, not merely asserted.

## Assumptions

- [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md),
  accepted 2026-08-15, authorizes the surface-owned depth resource, the
  reverse-Z convention, and the public-contract shape (two pipeline booleans,
  a defaulted clear parameter, a borrowed frame handle). This specification
  implements that decision and does not reopen it.
- The sample content remains the 006 triangles and the sample project changes
  only entity placements, to an overlapping arrangement at distinct depths so
  occlusion is visible and a regression cannot pass. The shape itself gains
  one colour per corner in place of one flat colour: two overlapping opaque
  items in a single colour cover the same pixels whichever one wins, which
  would leave the visual criterion unable to observe occlusion at all. That is
  sample geometry data in the engine's temporary drawing path, not project
  content and not a contract; the shaders that consume it are unchanged.
- No stencil, transparency, blending, sorting, MSAA, depth readback, or
  shader change is in scope. Opaque overlap is the whole scope.
- Coplanar (exactly equal depth) items remain resolved by description order.
  Fixing that requires sorting or bias policy, which is future work.
- The engine remains single-threaded; nothing here changes the snapshot rule
  or the render-thread seam established by 006.
- The two 006 Android verification obligations remain hardware-blocked and are
  inherited: any leg that cannot run on ARM64 silicon is recorded as deferred
  in this feature's closure, never as passed. SC-001's and SC-002's Android
  halves face that constraint.
- The depth pixel format is an engine-internal choice; if a future backend
  cannot support it, the choice widens privately (ADR-0010 revisit
  condition).
