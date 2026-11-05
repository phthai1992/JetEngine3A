# Feature Specification: Authored Worlds and Additive Levels

**Feature Branch**: `codex/010-architecture-remediation-p1` (existing checkout)  
**Feature Directory**: `specs/012-world-level-streaming`  
**Created / Reviewed**: 2026-11-03  
**Status**: T001–T113 complete, reconciled 2026-11-05; native/production/measurement acceptance closed in the owner-approved Windows/MuMu scope
**Input**: Update this feature using speckit-specify and speckit-plan, documentation
only. Users author multiple prepared levels inside a World, choose the initial
World through project configuration, and load/unload levels additively. Preserve
the existing PlayObject authoring experience and use Unreal as a design reference.

## User Scenarios & Testing

### User Story 1 - Author and start a prepared World (Priority: P1)

A project author saves a World made from several Level documents and selects it
as the game's starting World without writing object-placement code.

**Why this priority**: Saved content and explicit startup are the foundation for
every later additive operation.

**Independent Test**: Run a starter project containing a persistent Common level,
initially active RoomA and initially unloaded RoomB. Observe the configured World
and its starter content, then select another prepared World through configuration.

**Acceptance Scenarios**:

1. **US1-S1**: Given a new project, when the author runs it, the supplied default
   World, Common and RoomA start and visible starter content is available once its
   presentation resources are ready; RoomB remains unloaded.
2. **US1-S2**: Given two included Worlds, when the author changes the startup
   selection and rebuilds/packages normally, the selected World starts without
   editing gameplay source or build/factory metadata. An editor-startup preference
   does not change the packaged game's selection.
3. **US1-S3**: Given missing, invalid or excluded startup content, when startup is
   attempted, the failure identifies the setting/content and the game does not
   silently open or regenerate a different World.
4. **US1-S4**: Given saved content, when the author moves/renames it using its
   identity-preserving authoring operation, references remain valid; duplicating
   content creates a distinct asset identity and never overwrites the original.

### User Story 2 - Add and remove levels during play (Priority: P1)

A game adds RoomB while Common and RoomA are running, then removes RoomA while
the Common Player and RoomB remain in the same running World.

**Why this priority**: This is the user's primary additive-loading requirement.

**Independent Test**: Keep a reference and observed state for the Common Player,
add RoomB and remove RoomA, then inspect surviving and removed populations.

**Acceptance Scenarios**:

1. **US2-S1**: Given Common and RoomA playing, when RoomB is added, all three can
   coexist; World identity/time and existing objects' initialization remain intact.
2. **US2-S2**: Given authored and runtime-spawned objects belonging to RoomA, when
   RoomA is removed, all of its objects end exactly once while Common and RoomB
   retain their identities/state and continue updating.
3. **US2-S3**: Given an active World, removing its persistent level alone is
   rejected. Choosing another whole World closes every old level and starts the
   new composition through the documented cleanup/startup rules.
4. **US2-S4**: Given RoomB contains a viewpoint, adding it does not automatically
   select that viewpoint or relocate the Player. Removing the selected viewpoint's
   level clears that selection rather than choosing another arbitrarily.

### User Story 3 - Prepare content before activating it (Priority: P2)

A game prepares RoomB ahead of time and explicitly starts it later. Hiding a
running level is a separate choice from stopping or removing it.

**Why this priority**: Preparation enables predictable transitions while separate
presentation controls avoid surprising gameplay pauses or duplicate initialization.

**Independent Test**: Prepare RoomB, observe its status, activate it once, hide it
and remove it while checking object and presentation observations.

**Acceptance Scenarios**:

1. **US3-S1**: Given unloaded RoomB, when preparation completes, validated content
   is available but no gameplay object has been constructed, started or drawn.
2. **US3-S2**: Given prepared RoomB, when activation succeeds, its objects receive
   complete initial configuration before initialization; activation does not repeat
   initialization of other levels or claim that every visual resource is ready.
3. **US3-S3**: Given a running, update-enabled object, hiding its level removes its
   draws without disabling its updates; showing it restores the object's own
   visibility setting. No additional start/stop occurs.
4. **US3-S4**: Given pending or completed preparation, cancelling/discarding it
   releases its retained work/data without delivering gameplay lifecycle callbacks.

### User Story 4 - Handle failures, requests and stale references (Priority: P1)

A game can observe a failed or cancelled level request and recover without
mistaking old content for a newly loaded population.

**Why this priority**: Independent level lifetime is unsafe without precise failure,
completion and reference behavior.

**Independent Test**: Exercise invalid content, partial activation, delayed
preparation, conflicting requests and reload in a running two-level fixture.

**Acceptance Scenarios**:

1. **US4-S1**: Given Common and RoomA playing, invalid RoomB content/type/settings
   fail before gameplay construction; existing levels remain in play.
2. **US4-S2**: Given a new level fails during setup/start and cleanup is certified
   safe, only that candidate population is removed; the original error and actual
   lifecycle history remain observable. The engine does not promise to undo
   arbitrary game-written external state.
3. **US4-S3**: Given conflicting requests for one level and independent requests
   for another, each level follows its latest accepted target without losing the
   other level's request; late completion cannot activate a cancelled generation.
4. **US4-S4**: Given a removed and reloaded level, its old views/object references
   reject access rather than resolve replacement objects. Surviving World/Level
   views remain usable in their permitted contexts.
5. **US4-S5**: Given cleanup cannot establish release safety, backing ownership is
   retained and unsafe traversal/replacement/release is blocked. No completed
   removal or successful recovery is reported until the safety condition is met.

### User Story 5 - Share content and ship reproducible compositions (Priority: P1)

A project ships all levels it can load, shares their resources safely and can
travel repeatedly without accumulating removed populations indefinitely.

**Why this priority**: Additive loading must work in packaged games and remain
bounded over repeated transitions, not just in a single successful demonstration.

**Independent Test**: Package two projects with distinct content, run repeated
Common/RoomA/RoomB transitions and remove a level while another uses shared content.

**Acceptance Scenarios**:

1. **US5-S1**: Given two levels share content and submitted drawing still uses it,
   removing one level preserves the other level and outstanding drawing; release
   occurs only after every relevant use has ended.
2. **US5-S2**: Given at least 100 load/unload/reload cycles including distinct
   content, persistent identities remain stable and removed populations, prepared
   work and retired resources return to their declared bounded retained set.
3. **US5-S3**: Given a packaged project, initial and initially unloaded declared
   levels and their dependencies are present. Repeated cooking of unchanged
   inputs produces unchanged content outputs; invalid input publishes no successful
   partial package. Distinct authored meshes/materials from the same project can
   be packaged together without one replacing another.
4. **US5-S4**: Given presentation-surface recreation while preparation or play is
   active, live Level/object identities survive and no lifecycle is duplicated.
   Existing projects using the older composition retain their startup behavior.

### Edge Cases

- Duplicate level keys, asset IDs/local object IDs; unsupported versions/types;
  malformed settings/transforms or missing viewpoint/dependency targets.
- Empty valid levels; a World without a selected viewpoint; unavailable optional
  visuals; an initially required level failing after other startup levels start.
- Removing a level containing newly spawned, Pending, ending or failed objects;
  constructors/cleanup triggering additional supported requests.
- Load/load, load/unload, unload/reload and request-token exhaustion; cancelling
  while IO/validation/activation is in progress; no drawable surface to advance.
- World travel or shutdown during retained unsafe Level close; old completions
  arriving after a full session reset; callbacks used from an unsupported context.
- Aggregate population/plan/content/retirement limits reached with several levels;
  sharing content across levels with different visibility and update settings.

## Requirements

### Functional Requirements

- **FR-001**: A running World MUST support one persistent level and multiple
  independently addable/removable levels sharing its simulation context.
- **FR-002**: Authors MUST save World composition separately from each level's
  configured object population and load that content without placement code.
- **FR-003**: Authors MUST select startup through project configuration separate
  from build/factory metadata; editor selection MUST NOT override game selection.
- **FR-004**: New projects MUST have real starter content and explicit startup;
  missing/invalid defaults MUST fail clearly rather than regenerate silently.
- **FR-005**: Whole-World replacement, additive level loading, data preparation
  without activation, and level removal MUST be distinguishable operations.
- **FR-006**: Every gameplay object, including dynamically spawned content, MUST
  belong to exactly one Level instance with a documented creation target.
- **FR-007**: Persistent content MUST survive streamed-level changes, reject
  independent removal and close with its World.
- **FR-008**: Object initialization and termination MUST follow existing lifecycle
  pairing exactly once for initial, additive, failed and partial populations.
- **FR-009**: Removal/reload MUST expire only affected Level/object access, preserve
  surviving scopes and prevent old references from resolving replacement objects.
- **FR-010**: Type-specific initial settings MUST be validated and available before
  initialization; preparing data alone MUST NOT construct gameplay objects.
- **FR-011**: Requests MUST be asynchronous, bounded, cancellable and qualified by
  their session/World/Level lifetime; stale completions MUST NOT publish content.
- **FR-012**: Certified safe failures MUST stay within the affected candidate;
  uncertified cleanup MUST retain owners and prohibit unsafe progress.
- **FR-013**: Shared presentation/content data MUST survive all remaining users
  and outstanding drawing, while unused retired content MUST become reclaimable.
- **FR-014**: Session initialization, prepared data, active population and visual
  readiness MUST be reported separately; required initial levels gate World ready.
- **FR-015**: Packages MUST include declared travel Worlds and every referenced
  level/dependency, including initially unloaded levels, reproducibly. Distinct
  authored assets must remain distinct in the selected package.
- **FR-016**: Level visibility, object update permission, viewpoint selection and
  player placement MUST be independent and explicitly controlled.
- **FR-017**: Resource limits MUST cover the aggregate active/activating/retiring
  populations and pending/cancelling work, not multiply allowances per level.
- **FR-018**: Existing project compositions MUST preserve their documented startup
  and World-request behavior while the new composition is selected explicitly.
- **FR-019**: Authoring create/save/move/duplicate operations MUST preserve or
  replace identities deliberately, validate before publication and refuse overwrite
  unless the author explicitly selected replacement.
- **FR-020**: Bounded status/failure records MUST correlate an operation with its
  World/Level and distinguish rejection, cancellation, safe failure and unsafe close.
- **FR-021**: Partial activation MUST remain unpublished to ordinary lookups,
  updates and drawing; supported external effects MUST be rejected or held until
  commitment, with no claim to undo arbitrary game-written side effects.
- **FR-022**: Desired-state requests MUST be reconciled per declared level;
  independent slots MUST not overwrite each other's accepted work.

### Key Entities

- **World document**: Saved composition, persistent-level selection, initial targets
  and optional initial viewpoint selection.
- **Level document**: Ordered object records with stable local identity and initial
  type, placement, presentation and behavior settings.
- **Asset identity**: Stable saved-content identity retained across supported moves.
- **Level slot**: Unique declared location in a World's composition, including when
  it has no live population.
- **Level instance**: One admitted generation of a slot's population and lifetime.
- **Prepared level**: Validated retained data with no live gameplay objects.
- **Request/status**: Bounded operation identity, desired target and actual outcome.

## Success Criteria

### Measurable Outcomes

- **SC-001**: Both independent sample projects start saved content through project
  configuration and demonstrate persistent Common plus additive RoomA/RoomB.
- **SC-002**: Across at least 100 transition cycles, every persistent identity
  stays unchanged, every retained removed-generation reference rejects access,
  and retired populations/work/resources stay within declared retained bounds.
- **SC-003**: Every acceptance scenario has a repeatable verification recipe with
  observable outcomes; no unsafe close is counted as a completed removal.
- **SC-004**: Each packaged project's inspected contents cover 100% of its declared
  World/Level dependency closure on both target platforms; unchanged source inputs
  reproduce identical cooked content outputs.
- **SC-005**: Existing project startup behavior passes regression scenarios, and
  surface recreation duplicates none of the live objects' lifecycle attempts.
- **SC-006**: Each supported state/request/failure case reports a bounded correlated
  outcome; preparation/activation durations and peak retained memory are measured
  without substituting a claim of guaranteed hitch-free loading.

## Assumptions

- First-release planning choices are human-readable TOML World/Level documents,
  INI project startup and cooked binary runtime content. Exact technical formats
  and interfaces belong to the plan/contracts, not the user requirement model.
- One live instance per declared slot, identity level placement, explicit game
  control of loading, and no cross-level entity attachment are sufficient for v1.
- Automatic distance/volume streaming, World Partition, repeated transformed
  instances, nested levels/prefabs, a graphical editor, UI widgets/split-screen,
  networking, save-game snapshots and a generic component system are excluded.
- Existing native lifecycle, checked access and explicit ownership are retained;
  this feature does not require a new reflection or garbage-collection model.
- Constitution compliance: downward module ownership, existing Foundation/math
  boundaries, explicit lifetime and proportional verification remain mandatory.
  This documentation-only workflow changes no accepted architecture. A reviewed
  accepted ADR is required before dependent cross-module source implementation.

## Pre-implementation review — T001 (2026-11-03)

The current execution request is limited to **tasks.md Phase 1 (T001–T006)**.
The earlier documentation-only input above remains the specification's provenance;
the new request authorizes setup execution, but does not itself record ADR acceptance.
The design Phase 1 in plan.md is distinct from this implementation setup phase.

Reviewed all 22 functional requirements, six outcomes and 21 acceptance scenarios
against the 113-task graph, six contracts, data model, research, quickstart,
Constitution 4.0.0, ADR-0025 and the current module/build/validation boundaries.
The [previous analysis](analysis.md) remains the historical three-round report.

Two setup execution gaps were resolved in task wording: T005 now includes the
resolver and host-only parser boundary checks; T006 creates minimal buildable
project harness inputs before registering them. Saved-population behavior and
two-consumer proof remain T007–T009; harness setup cannot satisfy that proof.
These corrections change no functional requirement, budget, persistent format or
proposed ownership decision. No remaining requirements/ownership finding blocks
submission of ADR-0025 for affected-owner review.

Ownership remains L5 World for technical groups/extraction eligibility, L4
EngineRuntime for sequencing/scope control, L6 GameFramework for managed access/
dispatch and SceneFramework for schemas/codecs/plans, L3 Asset/render services
for bytes/residency/fences, and project-owned host tools/content at their declared
boundaries. No Engine-to-Framework edge, public parser exposure, new Foundation
role, identity-layout change or constitution exception is authorized.

**Authority update after T001**: the repository owner explicitly accepted
[ADR-0025](../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
for every affected scope on 2026-11-03 and requested T002–T006. T002 recorded
that evidence and T003 synchronized authoritative boundaries. Native baseline,
production/device, parser and harness results require their own execution
records; they are not supplied by the review above. The requirements checklist
remains read-only and unchanged.

## Phase 1 setup result (2026-11-04)

T002–T006 completed under the explicit all-owner ADR approval. [Phase 1 validation](phase1-validation.md) records accepted boundaries, pre-source baselines, pinned host-only parser, both project harnesses and actual test/compiler results. Native Android/production/device observations remain Open. Functional streaming delivery and two-consumer proof still belong to T007 onward.

## Phase 2 foundation result (2026-11-04)

[Foundation validation](foundation-validation.md) records concrete independent saved-population prototypes, common native/host/resource contracts and same-source Windows/MuMu results. This checkpoint provides foundations only; asynchronous managed streaming, shared authoring/schema/tool behavior and later physical/GPU/surface acceptance remain their original story tasks.

## Phase 4 additive result (2026-11-05)

[US2 evidence](evidence/us2-additive.md) records T051–T064 completion: the playing
World/Common Player survive RoomB load and selective RoomA unload/reload;
candidates publish together, cleanup is selective and generation-qualified views
expire. Both actual project factories/content exercise the behavior. Thirteen
same-source Windows/MuMu native selections pass 7,620/7,620 cases, with header,
compiler-include, APK and generated-output/source/cook checks. Exhaustive recovery,
preload and resource/GPU/surface/performance acceptance remain later task phases.

## Phase 5 implementation checkpoint (2026-11-05)

[US4 recovery evidence](evidence/us4-recovery.md) records constructor/hook failure
isolation, initial rollback, stale access/terminal reserves, candidate command
buffering, bounded revision/cancellation arbitration and explicit worldless World
recovery. Both real projects validate cooked travel and later additive work.
Same-source Windows/MuMu native and eager-profile selections pass 6,801/6,801 cases;
compiler/header/APK, platform fixtures and artifact identity are recorded separately.
This checkpoint does not complete resource, preload or final physical/GPU acceptance.

## Phase 6 implementation checkpoint (2026-11-05)

[US5 evidence](evidence/us5-resources-packaging.md) records typed shared resource
claims, exact packet/fence obligations, bounded reuse/trim, unchanged budget
reservations and complete atomic packages checked with actual project codecs.
Both Windows applications and both MuMu APKs run 120 cycles/81 combinations,
preserve Common and reach the declared final set. Native/fixture matrices and
artifact identity are recorded separately. Physical/OS native-window-loss and
full feature acceptance remain Open; P2 preload/visibility was implemented subsequently in Phase 7.

## Phase 7 implementation checkpoint (2026-11-05)

T096-T105 implement and verify US3-S1 through US3-S4: zero-population preload,
minimum target receipts, retained configuration activation/discard and queued
presentation independent of updates/member flags/lifecycle. [US3 evidence](evidence/us3-preload-visibility.md)
binds both real projects, both native compilers and MuMu to the final source and
unchanged resource profile. Phase 8 final acceptance remains separate.

## Phase 8 selected-platform acceptance (2026-11-05)

T106-T112 verify the complete 30-selection Windows/Android native/profile matrix
(19,626/19,626 case executions), compiler/public headers, both platform fixtures,
all selected APKs, four real 120-cycle/81-combination production cases and eight
preparation-time reset/surface/clean-shutdown captures. [Traceability](evidence/traceability.md)
maps every requirement/outcome/scenario/oracle to actual same-source receipts or
explicit Open legs. [Measurements](evidence/performance-memory.md) distinguish
service high-water counters from sampled maxima and make no process-heap/FPS
promise. Android is the user-selected MuMu, not physical hardware. The requester
explicitly confirmed MuMu is sufficient and physical-device testing is not needed.
[Closure](closure.md) records that approval and completes T113 using the actual
Windows/MuMu surface/reset/shutdown evidence. Physical hardware/OS TERM/INIT remain
unobserved, out-of-scope limitations rather than Passed tests or closure blockers.
Functional requirements and accepted architecture are unchanged.
