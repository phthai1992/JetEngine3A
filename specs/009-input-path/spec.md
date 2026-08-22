# Feature Specification: Input Path

**Feature Branch**: `009-input-path`

**Created**: 2026-08-22

**Status**: Draft

**Input**: User description: "Input path — make the `Input` frame phase real. The engine already declares the whole contract: `Application::InputSnapshot` names fourteen digital buttons, a pointer position, a pointer delta, a scroll delta, and a sample sequence; `04-runtime-lifecycle.md` pins the `Input` phase's invariant as 'commit the host-supplied `InputSnapshot`; input is immutable for the whole frame'; `EngineRuntime::Tick` already carries the value into `IGameInstance::OnTick` through `GameUpdateContext`; and `LifecycleObserverTests` already proves a game observes what the host sends. What is missing is a producer and a consumer: the private foundation host constructs an empty snapshot every frame and never samples a device, so nothing in the engine can react to anything a player does, and the `Input` phase does nothing but record a diagnostic marker. This feature fills that gap in three places. The private host samples the foundation's device state once per frame and translates it into the engine-owned snapshot, deriving the press and release edges itself so no reader ever has to diff frames by hand. The engine session commits exactly one sample per frame at the `Input` phase and hands that same value to every reader for the rest of the frame, making the documented immutability a property of the code rather than a promise in a document. The game project uses it: the Sandbox steers its viewpoint entity from input, which is a game rule and stays at L7, and which puts the transform hierarchy and the extraction pass under motion for the first time. The snapshot's existing shape is filled, never widened: no gamepad, no multi-touch, no text input, no key repeat, no action or binding layer. Windows takes keyboard and mouse; Android maps the primary touch to the pointer and the primary button so one game path serves both without a platform branch. Losing focus, losing the surface, or being backgrounded releases everything, so nothing is ever stuck down and a resume never fabricates a press. With no input at all the engine must behave byte-identically to today, so every gate features 005, 006, and 007 established keeps passing unchanged. Out of scope: widening the public snapshot, an action/binding mapping layer, input-driven lifecycle control such as quitting on Escape, input recording or playback, sampling on any thread other than the frame thread, and any change to World, the render boundary, or the object runtime."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - What the player does reaches the game (Priority: P1) 🎯 MVP

As a game developer, I hold a key on the keyboard and the code I wrote in my game
sees that key as held, on the same frame, without asking the platform anything
and without knowing which platform it is running on.

**Why this priority**: This is the whole point of the feature and every other
story assumes it. It is also the last empty seat in the nine-phase frame: the
engine can create worlds, own objects, settle transforms, and draw — and cannot
observe a single thing a player does. Nothing above the engine can be interactive
until this exists.

**Independent Test**: Run the sample game, hold a movement key, and confirm the
drawn scene changes; then, with no device at all, drive a session with a
synthetic snapshot from a headless test and confirm the game observed exactly the
values that were supplied.

**Acceptance Scenarios**:

1. **Given** a device button is held when a frame is sampled, **When** the game
   is updated for that frame, **Then** the game observes that button as held.
2. **Given** the same button stays held for many consecutive frames, **When**
   each frame is updated, **Then** the game observes it as held in every one of
   them — no frame reports it as released.
3. **Given** no device input at all, **When** a frame is updated, **Then** the
   game observes nothing held, no edges, and zero deltas.
4. **Given** a pointer moves between two samples, **When** the game is updated,
   **Then** it observes a pointer delta whose sign and magnitude match the
   movement.
5. **Given** a game that reads input, **When** it runs on either supported
   platform, **Then** it reads the same values through the same path and
   contains no platform branch.

---

### User Story 2 - A press is seen exactly once (Priority: P1)

As a game developer, I want "the player pressed this" to be a different question
from "the player is holding this", so that an action fires once per press rather
than once per frame, and so I never have to remember last frame's state myself.

**Why this priority**: A held-only contract makes every consumer reimplement edge
detection, and every consumer that gets it wrong gets it wrong differently. The
snapshot already declares press and release edges, so a producer that does not
derive them leaves a declared contract permanently unfulfilled. It is separately
testable from delivery itself, which is why it is its own story.

**Independent Test**: From a headless test, feed a sequence of device states —
up, down, down, down, up, up — and confirm exactly one press edge, exactly one
release edge, and a held report on the three frames in between.

**Acceptance Scenarios**:

1. **Given** a button that was up and is now down, **When** the frame is
   sampled, **Then** it reports a press edge exactly once and reports held.
2. **Given** a button held across several frames, **When** each frame is
   sampled, **Then** only the first reports a press edge and none reports a
   release edge.
3. **Given** a button that was down and is now up, **When** the frame is
   sampled, **Then** it reports a release edge exactly once and does not report
   held.
4. **Given** a button pressed and released between two samples, **When** the
   frame is sampled, **Then** the behaviour is defined and documented, and both
   the press and the release are reported rather than silently lost.
5. **Given** a game that acts on a press edge, **When** the player holds the
   button for a hundred frames, **Then** the action happens once.

---

### User Story 3 - Input never changes underneath a frame (Priority: P1)

As an engine maintainer, I need every reader in one frame to see exactly the same
input, so that two systems reading input in different phases can never disagree
about what the player did.

**Why this priority**: `04-runtime-lifecycle.md` already states this invariant —
"input is immutable for the whole frame" — and nothing enforces it today, because
nothing produces input at all. Producing input without pinning immutability at
the same time would make the invariant false at exactly the moment it starts to
matter. It is also the property that keeps a future second reader, and a future
render thread, from needing a contract change.

**Independent Test**: From a headless test, commit a sample, change the source
value the producer holds, and confirm every reader in that frame still observes
the committed values; then confirm two readers in two different phases observe
identical values.

**Acceptance Scenarios**:

1. **Given** a frame has committed its input, **When** the producer's own copy is
   changed later in that frame, **Then** every reader still observes the
   committed values.
2. **Given** one frame, **When** input is read from two different points in that
   frame, **Then** both reads are identical in every field.
3. **Given** a frame the host does not update at all, **When** the next updated
   frame runs, **Then** it observes a fresh sample rather than a stale one
   presented as new.
4. **Given** consecutive committed samples, **When** their sequence numbers are
   compared, **Then** each is greater than the last, so a reader can tell a new
   sample from a repeated one.

---

### User Story 4 - Nothing is ever stuck down (Priority: P2)

As a player, when I switch away with a key held, or the application is
backgrounded on a phone, or the drawable surface is lost and recreated, I do not
come back to a game that thinks I am still holding that key.

**Why this priority**: The engine already loses and regains its surface as
ordinary behaviour on both platforms — features 005, 006, and 007 each carry a
surface-loss gate — so this is a normal path, not an exotic one. A stuck button
is the classic input defect and it is invisible until a player hits it. It is P2
only because the delivery path must exist before it can be interrupted.

**Independent Test**: From a headless test, commit a sample with buttons held,
signal the same interruption the host signals for surface loss, and confirm the
next committed sample reports nothing held, reports a release edge for what was
held, and reports zero deltas — and that the resume produces no press edge.

**Acceptance Scenarios**:

1. **Given** buttons are held, **When** the application loses its drawable
   surface or is backgrounded, **Then** the next committed sample reports
   nothing held.
2. **Given** a button was held when the interruption happened, **When** input
   resumes, **Then** a release edge is reported and no press edge is fabricated.
3. **Given** an interruption, **When** the next sample is committed, **Then**
   pointer and scroll deltas are zero rather than the accumulated distance
   travelled while the application was not watching.
4. **Given** frames the host skips because there is nothing to draw, **When**
   updates resume, **Then** no backlog of edges is delivered — the game receives
   the current state, not a replay.

---

### User Story 5 - The same game controls work on a touch screen (Priority: P2)

As a game developer, I write one control path and it works on the phone as well
as on the desktop, because the engine reports a touch as the same pointer and the
same primary button that a mouse reports.

**Why this priority**: Android is a first-class target here — every feature since
002 carries an Android leg — and an input path that only works on Windows would
make the phone build permanently non-interactive. It is P2 because a keyboard and
mouse path is a viable, demonstrable MVP on its own, and because closing this
story fully needs hardware that has been unavailable for three features running.

**Independent Test**: On the phone, drag a finger across the screen and confirm
the viewpoint turns in the same direction and by a comparable amount as the same
drag with a mouse on the desktop, with no change to the game's code between them.

**Acceptance Scenarios**:

1. **Given** a finger touches the screen, **When** the frame is sampled, **Then**
   the primary button reports a press edge and the pointer reports the touch
   position.
2. **Given** a finger drags, **When** frames are sampled, **Then** the pointer
   delta follows the drag in both axes with the same sign convention the desktop
   pointer uses.
3. **Given** a finger lifts, **When** the frame is sampled, **Then** the primary
   button reports a release edge.
4. **Given** the first frame of a new touch, **When** the delta is read, **Then**
   it is zero rather than the distance from wherever the previous touch ended.
5. **Given** no touch is present, **When** the frame is sampled, **Then** the
   pointer position is a defined value and the delta is zero.

---

### User Story 6 - Nothing that works today changes (Priority: P1)

As the repository owner, I need proof that adding input disturbed none of the
lifecycle, world, render, depth, and object behaviour already established, and
that the sample scene still produces the exact images and payloads its gates
compare against.

**Why this priority**: Four features' worth of gates — the marker payload
compared byte-for-byte across a surface reload, the Windows visual reference, the
depth-occlusion assertions, the release-phase ordering — all rest on a sample
scene that never moves. Making that scene able to move is precisely the change
that could invalidate them. This story is what keeps the feature from buying
interactivity with a regression.

**Independent Test**: Run every pre-existing suite and every existing integration
gate with no input supplied, and confirm each passes with no expectation changed.

**Acceptance Scenarios**:

1. **Given** no input is supplied, **When** the sample scene runs, **Then** its
   diagnostic payloads are identical to the pre-feature run, field for field.
2. **Given** no input is supplied, **When** the visual reference comparison runs,
   **Then** the captured frame matches the existing reference.
3. **Given** the existing test suites, **When** they run after this feature,
   **Then** every one passes with zero changes to its expectations.
4. **Given** an automation run, **When** it captures a frame, **Then** the
   capture is deterministic and repeatable, unaffected by whatever the device
   was doing.

---

### Edge Cases

- What happens when a button is pressed and released between two samples? The
  behaviour must be defined and documented — both edges reported in one frame,
  with the button not reported held — rather than the press being lost because
  the device is up again by the time it is read.
- What happens on frames the host does not update, because there is nothing
  drawable? No edge backlog may accumulate; resuming must deliver current state,
  not a replay of everything missed.
- What happens to the pointer delta on the first frame of a new touch, or when
  the pointer re-enters the window? It must be zero. A delta measured against a
  position from before the gap is a large false movement, and it is exactly the
  defect that makes a look-control jump.
- What happens when no pointer exists at all — a phone with nothing touching the
  screen? The reported position must be a defined value rather than garbage, and
  the delta must be zero.
- What happens when the application is backgrounded with buttons held? Everything
  must be released, and the release must be observable as an edge so a game that
  latched on the press can unlatch.
- What happens when a frame takes far longer than usual? A held button must still
  report held; nothing may depend on frames arriving at a particular rate.
- What happens when the host samples faster than the device updates, so two
  consecutive samples are identical? The sequence number must still advance, and
  no edges may be reported for the repeat.
- What happens when input arrives while no World is playing? The game update runs
  whether or not a World exists, so the input must still be delivered and must
  not require a World to interpret.
- What happens in a build with diagnostics or automation compiled out? Input must
  behave identically; nothing about the contract may depend on a build
  configuration.
- What happens if the pointer leaves the drawable surface on the desktop? The
  reported position may fall outside the surface bounds; that must be a stated,
  defined outcome rather than a clamp that silently invents a position.

## Requirements *(mandatory)*

### Functional Requirements

**Production**

- **FR-001**: The private foundation host MUST sample device state once per
  frame it updates and MUST publish the result as the engine-owned snapshot the
  existing contract already declares.
- **FR-002**: The host MUST derive press and release edges itself, so that no
  engine, framework, or game reader has to retain the previous frame's state to
  answer "was this pressed".
- **FR-003**: A held button MUST be reported as held on every frame it is held,
  MUST report a press edge only on the first of them, and MUST report a release
  edge only on the frame after it is let go.
- **FR-004**: A button pressed and released within one sampling interval MUST
  report both edges in that frame and MUST NOT report held.
- **FR-005**: The host MUST report the pointer position, the pointer delta, and
  the scroll delta for the frame, with the delta measured against the previous
  sample and defined as zero whenever no previous sample is comparable.
- **FR-006**: The sample sequence MUST advance by exactly one for every sample
  the host publishes, in every build configuration, so a reader can distinguish a
  new sample from a repeated one.
- **FR-007**: Sampling MUST happen on the frame thread only, and the contract
  MUST continue to state that affinity.

**Commitment and immutability**

- **FR-008**: The engine session MUST commit exactly one sample per frame, at the
  input phase, before any game update for that frame.
- **FR-009**: Every reader in one frame MUST observe identical input values, and
  a later change to the producer's own copy MUST NOT be observable by any reader
  in that frame.
- **FR-010**: A frame in which the host publishes no new sample MUST NOT present
  a stale sample as new; the defined outcome MUST be stated in the contract.
- **FR-011**: The input contract MUST remain readable without a World, because
  the game update runs whether or not a World is playing.

**Interruption**

- **FR-012**: Losing the drawable surface, being backgrounded, or losing focus
  MUST release every held button, and the release MUST be observable as a release
  edge.
- **FR-013**: An interruption MUST zero the pointer and scroll deltas rather than
  reporting the distance accumulated while the application was not observing.
- **FR-014**: Resuming MUST NOT fabricate a press edge for a button that was held
  before the interruption and is still held after it; a game may only learn that
  it is held again through an ordinary press edge on a later frame.
- **FR-015**: Frames the host skips MUST NOT accumulate an edge backlog to be
  delivered later.

**Platform reach**

- **FR-016**: The desktop platform MUST supply the declared keyboard buttons, the
  declared mouse buttons, the pointer position and delta, and the scroll delta.
- **FR-017**: The phone platform MUST map the primary touch to the pointer
  position and delta and to the primary pointer button, so a game reads one path
  on both platforms and contains no platform branch.
- **FR-018**: Pointer coordinates MUST be expressed in one stated space, MUST use
  one stated origin and sign convention, and MUST use the same convention on both
  platforms.
- **FR-019**: The feature MUST compile for the Android 64-bit target before it is
  considered complete, and any on-device leg without ARM64 hardware MUST be
  recorded as deferred rather than passed.

**Boundaries**

- **FR-020**: No foundation type, device identifier, or platform enumeration may
  appear in any public contract; translation MUST stay inside the private host
  that the accepted decisions already seat it in.
- **FR-021**: The publicly declared shape of the input snapshot MUST NOT be
  widened by this feature; the feature fills what is already declared.
- **FR-022**: If the implementation cannot be completed without a new foundation
  include boundary or a widened public contract, that MUST be raised as an
  architecture change and recorded before implementation proceeds, not absorbed
  as an implementation detail.
- **FR-023**: The existing architecture scans MUST continue to pass unchanged,
  including the gameplay-vocabulary scan over the engine module roots.

**Consumer**

- **FR-024**: The game project MUST use input to change something observable —
  steering the viewpoint the world is seen through — so the path lands with a
  real consumer rather than as unused plumbing.
- **FR-025**: Deciding what an input means MUST stay with the game; the engine
  MUST deliver the sample and interpret none of it.
- **FR-026**: With no input supplied, the game's observable behaviour MUST be
  identical to its pre-feature behaviour, so every existing gate keeps its
  meaning.

**Verification reach**

- **FR-027**: Every behaviour above except the two device legs MUST be verifiable
  headless, with no device and no graphics device, by supplying synthetic samples.
- **FR-028**: The documented frame-phase table and the input contract MUST be
  updated in the same change as the behaviour, stating production, commitment,
  immutability, interruption, coordinate space, and thread affinity.

### Key Entities

- **Input sample**: One frame's complete picture of what the player is doing —
  which buttons are held, which were just pressed, which were just released,
  where the pointer is, how far it moved, how far the wheel turned, and which
  sample this is. A value: copying it yields an independent picture, and it
  carries no pointer into anything.
- **Button**: One named digital control in the engine's own vocabulary, with
  three questions askable of it in a frame — held, just pressed, just released.
- **Pointer**: A position and a movement for this frame, produced by a mouse on
  the desktop and by the primary touch on the phone.
- **Sample sequence**: A monotonically advancing count identifying a sample, so a
  reader can tell a new sample from a repeat.
- **Committed frame input**: The one sample a frame runs on, fixed at the input
  phase and unchanged for the rest of that frame.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A button held across at least 100 consecutive frames is observed as
  held in 100% of them — zero dropped frames.
- **SC-002**: Across at least 100 press-and-release cycles, the number of missing
  edges and the number of duplicate edges are both zero.
- **SC-003**: Within one frame, two readers in two different phases observe
  identical values in 100% of sampled frames — zero divergent fields.
- **SC-004**: After an interruption and resume, the number of buttons reported
  held is zero and the number of fabricated press edges is zero.
- **SC-005**: With no input supplied, every existing diagnostic payload the
  integration gates compare is identical to the pre-feature run, field for field,
  and the visual reference comparison passes against the existing reference
  image.
- **SC-006**: Every pre-existing test suite passes with zero changes to its
  expectations.
- **SC-007**: A player-visible change follows the input within one frame: the
  frame presented immediately after the sample already shows the result.
- **SC-008**: Every requirement except the two device legs is exercised with no
  device present and no graphics device present.
- **SC-009**: The same game source drives both platforms with zero platform
  branches in game code.
- **SC-010**: The feature compiles for the Android 64-bit target, and every
  on-device leg is either executed and recorded or explicitly recorded as
  deferred — zero legs claimed as passed without being run.
- **SC-011**: The architecture boundary scans report zero foundation types and
  zero device identifiers in public contracts.

## Out of Scope

Named so their absence is not mistaken for an oversight.

- **Widening the public snapshot**: gamepads and their analog axes, multi-touch
  and gestures, text or IME input, key repeat, and any button beyond the fourteen
  already declared. Each is a public contract change and each deserves its own
  decision when a consumer exists.
- **An action or binding layer** — named actions, axes, remappable bindings,
  per-player configuration, dead zones, sensitivity curves. That interprets what
  an input *means*, which belongs above the engine, and it needs a configuration
  path this repository does not have yet.
- **Input-driven lifecycle control**, including quitting on Escape or handling
  the phone's back gesture. Those change accepted shutdown paths that the entry
  lifecycle gates cover.
- **Input recording, playback, or replay determinism**, and any use of input as a
  test-automation driver beyond supplying synthetic samples in a headless test.
- **Sampling on any thread other than the frame thread**, and any concurrency
  change to the frame phases.
- **Anything a controller or pawn would own.** The gameplay framework layer has
  no source, and this feature does not start it: the sample game reads input
  directly, exactly as it reads entities directly today.
- **Any change to entity storage, the transform hierarchy, render extraction, the
  render boundary, the depth convention, or the object runtime.**

## Assumptions

- The delivery path already exists and is already proven: the snapshot type, the
  input phase, the game update contract, and a test asserting a game observes
  what the host supplies are all in place. This feature adds a producer, a
  commitment point, and a consumer — not a new contract.
- Translating device values into engine-owned values inside the private
  foundation host is already the accepted seat for this work, and the public
  snapshot type is already the accepted engine-owned vocabulary. The plan must
  confirm this against the constitution's containment principle before
  implementation; if naming the foundation's input headers requires widening a
  documented boundary, that documentation change lands first, per FR-022.
- The fourteen declared buttons are enough to demonstrate the path and to steer a
  viewpoint. Whether they are enough for a real game is a later question with a
  later consumer.
- Pointer coordinates are reported in drawable-surface pixels with a top-left
  origin, and deltas are in the same units. This is the convention both platforms
  can produce natively and the one a look-control expects; it is stated in the
  contract so a future normalized-coordinate consumer knows what it is converting
  from.
- The phone's primary touch standing in for the mouse is sufficient for one
  shared game path. Multi-touch, and any control scheme that needs two fingers,
  waits for a consumer that needs it.
- The sample game's use of input is deliberately small — steering the viewpoint
  is enough to prove the path end to end and to put the transform hierarchy and
  the extraction pass under motion for the first time. It is not the start of a
  character controller.
- The existing gates keep their meaning because they run with no input, which is
  exactly the state the device is in during an automation run on a build machine.
- Android verification follows the rule features 006 and 007 established: native
  compilation is required for completion, and an on-device leg without ARM64
  hardware is recorded as deferred rather than passed.
