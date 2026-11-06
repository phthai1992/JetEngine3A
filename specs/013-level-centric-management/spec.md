# Feature Specification: Level-centric Management

**Feature Branch**: `codex/010-architecture-remediation-p1` (existing checkout; no branch switch)

**Feature Key**: `013-level-centric-management`

**Created**: 2026-11-05

**Status**: Implemented and verified under accepted ADR-0026, 2026-11-06.
All nine task phases (T001-T110) pass, including final same-source Windows/MuMu
native, package, real production/lifecycle and executed quickstart gates.
See [closure](closure.md) and [complete traceability](evidence/traceability.md).

**Input**: The requester wants engine-managed Worlds and Level-only authoring.
Opening a Level replaces the complete old World and its additive Levels; streaming
a Level adds it to the current World. All Level-management operations must be
discoverable in one place. The requester accepted this unified-manager direction
and requested specification/planning as engine engineer and lead architect.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Start from a Level, not a World document (Priority: P1)

As a game author, I select a starting Level without creating a separate World
composition or an extra Common Level just to satisfy the engine.

**Why this priority**: Removes the extra authoring concept at the center of the request.

**Independent Test**: Start both projects from their own Level with no required
World document; observe that Level as the persistent population.

**Acceptance Scenarios**:

1. **US1-S1**: **Given** a valid included starting Level, **When** the game starts,
   **Then** the engine creates a World and opens that Level as persistent, without
   a separately authored World or Common Level.
2. **US1-S2**: **Given** an empty valid Level, **When** it opens, **Then** it becomes
   an empty playable World without fabricated camera/content.
3. **US1-S3**: **Given** a missing, invalid or excluded starting Level, **When**
   startup is attempted, **Then** it reports the actual failure without fallback;
   the game can inspect status and explicitly choose a valid Level.
4. **US1-S4**: **Given** two included Levels, **When** only the startup selection
   changes and content is rebuilt, **Then** the launched screen changes without
   editing game code or maintaining a World composition.

---

### User Story 2 - Find Level management in one place (Priority: P1)

As a gameplay author, I use the same management entry point from game-level and
object-level logic instead of remembering different owning classes.

**Why this priority**: Discoverability is the explicit reason for the interface change.

**Independent Test**: Exercise open, additive load, preload, unload, lookup and
request observation through the same interface from both gameplay contexts.

**Acceptance Scenarios**:

1. **US2-S1**: **Given** game-level and object-level gameplay, **When** either obtains
   Level management, **Then** both see the same operations and result semantics.
2. **US2-S2**: **Given** an accepted request, **When** its result is inspected,
   **Then** queued acceptance is distinguishable from activation, cancellation
   and failure; no synchronous-load assumption is required.
3. **US2-S3**: **Given** expired object/context access or a cleanup callback,
   **When** it requests management, **Then** it is rejected rather than gaining
   session-wide authority or changing an unrelated replacement World.
4. **US2-S4**: **Given** no World after a safe startup/open failure, **When**
   game-level logic uses the same entry point, **Then** it can inspect failure and
   open another included Level, but cannot stream into a nonexistent World.

---

### User Story 3 - Open another Level as a new screen (Priority: P1)

As a game author, I open the next Level and expect the previous screen and all
additive Levels to be replaced without issuing individual unload commands.

**Why this priority**: Defines ordinary screen switching, distinct from streaming.

**Independent Test**: Open A, add B/C, then open D; only D's new World population
remains and old references cannot resolve into it.

**Acceptance Scenarios**:

1. **US3-S1**: **Given** persistent A and additive B/C, **When** D opens, **Then**
   A/B/C all close and D becomes persistent in a fresh World; explicitly
   session-owned game state survives, not old Level objects.
2. **US3-S2**: **Given** A is already open, **When** A is explicitly opened again,
   **Then** it restarts in a fresh World rather than becoming a no-op.
3. **US3-S3**: **Given** a working World, **When** destination validation fails
   before old-World close, **Then** old content remains usable and the failed
   request is not retried automatically.
4. **US3-S4**: **Given** old-World close has begun, **When** destination activation
   fails, **Then** no partial replacement is exposed and restoration is not claimed;
   recovery is available after safe cleanup, while uncertified cleanup blocks progress.

---

### User Story 4 - Stream and remove a Level without changing screens (Priority: P1)

As a game author, I add an included Level and remove it later without replacing
the World or its persistent content.

**Why this priority**: Preserves existing streaming without mandatory World declarations.

**Independent Test**: Stream a packaged Level not predeclared in a World document,
then unload it while persistent and peer identities remain unchanged.

**Acceptance Scenarios**:

1. **US4-S1**: **Given** included B and active A, **When** B streams in, **Then**
   A's World/objects survive and B becomes additive without a World composition entry.
2. **US4-S2**: **Given** additive B with authored/dynamic members, **When** B unloads,
   **Then** all its members end once, its old references expire and peers survive.
3. **US4-S3**: **Given** persistent A or active B, **When** A is selectively unloaded
   or B repeatedly streamed, **Then** persistent unload rejects and B is not duplicated.
4. **US4-S4**: **Given** B has main-screen settings, **When** B streams into A,
   **Then** it does not replace A's World settings, select a new viewpoint or
   recursively activate B's startup Levels.

---

### User Story 5 - Prepare and present streamed content (Priority: P2)

As a gameplay author, I prepare additive data before activation and control its
presentation independently of updates.

**Why this priority**: Retains existing preparation and presentation capabilities.

**Independent Test**: Prepare B with zero object creation/lifecycle; activate and
hide/show it while verifying unchanged update and lifecycle behavior.

**Acceptance Scenarios**:

1. **US5-S1**: **Given** unloaded B, **When** it preloads, **Then** only validated
   preparation/resources are retained; later activation creates objects and
   discard releases preparation obligations safely.
2. **US5-S2**: **Given** active B or pending activation, **When** preload repeats,
   **Then** it does not downgrade that state; pending unload is not silently reversed.
3. **US5-S3**: **Given** active B, **When** it is hidden/shown, **Then** presentation
   changes without extra lifecycle calls, stopping updates or overwriting member flags.

---

### User Story 6 - Migrate and ship both projects safely (Priority: P1)

As a maintainer, I migrate content deliberately and ship every selectable Level
while preserving established lifetime/resource guarantees.

**Why this priority**: Simpler authoring must not weaken safety or packaging.

**Independent Test**: Migrate both projects, inspect complete packages and repeat
mixed replacement/streaming cycles against unchanged resource limits.

**Acceptance Scenarios**:

1. **US6-S1**: **Given** the existing project compositions, **When** each migrates
   explicitly, **Then** representable identities/configuration/startup behavior are
   preserved; ambiguous inputs are reported without destructive guessing.
2. **US6-S2**: **Given** runtime-selectable Levels including unloaded content,
   **When** packaging runs, **Then** all selected Levels/dependencies are included;
   unknown/excluded runtime requests fail without source importing.
3. **US6-S3**: **Given** repeated travel/streaming with shared resources and held
   rendering work, **When** content unloads or surfaces/sessions reset, **Then**
   release safety, bounds and stale-reference rejection remain correct on Windows
   and the selected Android/MuMu emulator.
4. **US6-S4**: **Given** legacy profiles and old authored content, **When** unchanged
   selections build or old content enters migration, **Then** supported legacy
   behavior survives and any required recook/incompatibility is explicit.

### Edge Cases

- The primary Level is requested as additive: no second instance is created.
- An additive Level is opened as main: a new World is created, not in-place promotion.
- New open requests supersede preparation; cancellation and receipt history stay bounded.
- Candidate requests wait for publication or cancel on rollback.
- A copied object-origin manager must not gain access to a replacement World.
- Session recovery works without a World and without a shared global current World.
- Unload/reload overlaps pending IO, held rendering packets or incomplete fences.
- Capacity/generation exhaustion rejects without deleting survivors or raising limits.
- Duplicate/cyclic startup sets, invalid viewpoints or excess initial populations
  reject before construction.
- Conflicting old/new startup settings or missing identity/path report errors.
- Surface reload preserves gameplay; session reset invalidates old-session access.
- Empty content is not repaired with engine-generated gameplay/camera objects.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: Authors MUST be able to select a standalone Level as a screen without
  authoring a separate World composition or an extra persistent Level.
- **FR-002**: The engine MUST create/manage the World; the selected main Level is
  persistent for that World, including when its population is empty.
- **FR-003**: Project startup MUST select a Level; invalid/missing/excluded or
  conflicting selections MUST fail explicitly without fallback.
- **FR-004**: All Level-management operations MUST share one consistent entry point
  from both game-level and object-level gameplay.
- **FR-005**: That entry point MUST offer opening, additive loading, preloading,
  unloading, Level lookup/status and request observation with consistent outcomes;
  actions MUST remain distinguishable by name and intent.
- **FR-006**: Opening a main Level MUST replace the complete old World, including
  its persistent Level and all active/preparing/retiring additive populations.
- **FR-007**: Reopening the current main Level MUST create a fresh World; opening
  an additive Level as main MUST NOT preserve its old instance.
- **FR-008**: Destination validation MUST precede old-World close; safe preflight
  failure MUST preserve the old World, while post-close failure MUST NOT claim rollback.
- **FR-009**: Accepted requests MUST be distinguishable from completion; callers
  MUST be able to observe bounded success, failure and cancellation results.
- **FR-010**: Streaming MUST accept included Levels without requiring an authored
  World declaration and MUST preserve current World/survivor identities.
- **FR-011**: One Level asset MUST have at most one live/prepared instance per World
  in this feature; repeated additive requests MUST coalesce or report the current target.
- **FR-012**: Unload MUST remove only the target additive population and its dynamic
  members; selective persistent unload MUST reject.
- **FR-013**: Main-screen settings MUST apply only when opened as main; streaming
  MUST NOT change global viewpoint/settings or recursively open startup Levels.
- **FR-014**: Preload MUST create no gameplay objects/lifecycle, MUST not downgrade
  active/pending-active content and MUST retain charges until discard is safe.
- **FR-015**: Hide/show MUST preserve individual visibility, updates and lifecycle.
- **FR-016**: Unified management MUST preserve caller lifetime/phase/permission
  restrictions; stale object-origin access MUST NOT target a replacement World.
- **FR-017**: Safe worldless gameplay MUST support observation and explicit opening
  recovery through that entry point; streaming without a World MUST reject.
- **FR-018**: Candidate commands, supersession, cancellation, cleanup errors and
  retry MUST preserve publication/ending rules and never replay author hooks.
- **FR-019**: Teardown MUST retain ownership until release safety is certified;
  shared resources/rendering obligations MUST outlive their actual users.
- **FR-020**: All selected Levels/dependencies MUST be packaged reproducibly;
  runtime MUST NOT import source files or guess missing content.
- **FR-021**: Migration MUST be explicit, identity-preserving where representable,
  non-destructive on rejection and report unsupported differences; legacy profiles
  MUST retain documented behavior.
- **FR-022**: Existing aggregate population, preparation, memory, request, catalog
  and rendering bounds MUST remain enforced without per-Level multiplication.
- **FR-023**: Both independent projects MUST demonstrate main-screen replacement
  and additive workflows without shared game-specific assumptions.
- **FR-024**: Diagnostics MUST correlate action/target/outcome/failure stage;
  surface recreation MUST preserve gameplay, while session reset MUST invalidate
  old-session access and safely drain retained operations.

### Key Entities *(include if feature involves data)*

- **Level asset**: Authored population/configuration with stable identity; can be
  opened as main or loaded additively according to its runtime role.
- **Main-screen settings**: Optional viewpoint/initial additive set used only when
  a Level becomes the persistent population of a new World.
- **Engine-managed World**: One simulation container with one persistent Level
  and removable additive populations; not a required authored asset.
- **Level manager access**: One discoverable management surface with the caller's
  actual session/lifetime/permissions, not ownership of the World.
- **Level instance**: World-qualified population that expires on unload/replacement;
  distinct from stable asset identity.
- **Content request**: Bounded asynchronous intent/outcome, separate from the
  eventual population and release obligations.
- **Package selection**: Inventory of selectable Levels/dependencies, including
  Levels that are not initially active.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Both projects start from one authored main Level with zero required
  user-authored World compositions or extra Common Levels; changing only the
  startup selection changes the screen after a normal rebuild.
- **SC-002**: All six management activities in FR-005 are usable through the same
  entry point from game-level/object-level gameplay; forbidden/expired callers
  reject in every tested access case.
- **SC-003**: Each project completes at least 100 mixed replacement/streaming cycles
  with at least two main and two additive Levels, exact expected survivors, zero
  stale-reference resolutions and no raised resource limits.
- **SC-004**: All 23 acceptance scenarios have reproducible passing observations
  on applicable Windows and Android/MuMu paths; unavailable/out-of-scope events
  remain explicitly identified, never substituted with paper passes.
- **SC-005**: Two unchanged package builds have identical membership/payloads;
  every selected Level is present, and invalid-input builds preserve the previous package.
- **SC-006**: Both migrations preserve representable identities/settings; ambiguous
  inputs cause zero partial source changes, and all existing legacy regression
  selections retain their documented behavior.

## Assumptions

- Scope is the agreed unified manager and Level-centric authoring/ordinary
  replacement workflow. Implementation names/formats/layering belong in the plan.
- World runtime ownership already belongs to the engine. This removes mandatory
  World authoring; it does not introduce multiple simulation Worlds.
- Main-screen startup may list a bounded initial additive set for saved-composition
  migration. Streaming that asset loads only its own population.
- Existing explicit type registration/constructor configuration is reused; no
  GameMode/GameState or new object model is introduced.
- Automatic spatial streaming, editor UI, seamless/network travel, cross-World
  object transfer, repeated transformed instances, nested streaming, save games
  and runtime source hot reload are out of scope.
- MuMu is the requested Android target; physical-device verification is not required.
- Feature 012 is the implemented baseline, not an unfinished phase to rewrite.
  ADR-0026 now partially supersedes ADR-0025's root/admission/facade rules; its
  unchanged lifetime/resource guarantees remain binding. Approval does not replace
  the baseline, two-consumer or native verification gates.

## Implementation-context review (2026-11-05)

T001 reviewed all six stories, 24 functional requirements, six outcomes and 23
scenarios against the plan, four contracts, data model and complete task graph.
The existing contracts resolve the ownership, identity/version compatibility,
invocation-bound manager and acceptance-coverage concerns; no requirement change
or checklist-marker change was needed. The requested implementation scope is task
Phases 1-2 (T001-T020), not the plan workflow's already completed design phases.

Review completion alone was not approval or behavior evidence. The requester has
since explicitly accepted ADR-0026 for all affected scopes; T002 records that
acceptance and T003 synchronizes the accepted target without claiming source delivery.
See the [execution record](tasks.md#phase-1-2-execution-record-2026-11-05) for findings
and verification. Source/content changes remain gated on fresh platform baselines.
