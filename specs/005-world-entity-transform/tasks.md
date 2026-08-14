# Tasks: World Entity and Transform Storage

**Input**: Design documents from `/specs/005-world-entity-transform/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/world-entity-contract.md, quickstart.md. ADR-0008 accepted (2026-08-08).

**Status**: closed 2026-08-12. All 36 tasks implemented and verified. Two device
obligations remain open and are *not* satisfied by any box below — a native
ARM64 run of `android-world-tests.ps1` (SC-002) and of
`android-surface-resume.ps1` (SC-003 device leg). The only hardware available
was an x86_64 emulator with an ARM translation layer. Handover, including the
exact commands and what a pass looks like, is in [closure.md](./closure.md);
per-step evidence is in [quickstart-run.md](./quickstart-run.md); the
trace-format decision T022 asked for is in
[trace-marker-path.md](./trace-marker-path.md).

**Tests**: Included. The constitution (Principle VI) makes proportional automated verification mandatory, and every FR in the spec names testable behavior.

**Organization**: Tasks are grouped by user story so each story is an independently testable increment. Within a story, test tasks come first and must fail before the implementation tasks make them pass.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: Which user story this task belongs to (US1-US4)

## Phase 1: Setup

**Purpose**: Confirm a green baseline so every later failure is attributable to this feature.

- [x] T001 Verify baseline: run `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, build `Build/Windows/JetEngine.sln` (Debug, x64, targets `WorldTests;JetEngineRuntimeTests;HeadlessHostTests;SandboxPublicContractCompile`), and run `Binaries/Win64/Debug/WorldTests.exe`, `Binaries/Win64/Debug/JetEngineRuntimeTests.exe`, `Binaries/Win64/Debug/HeadlessHostTests.exe` — all green before any change.

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: The two public value types and the private storage every story reads and writes.

**⚠️ CRITICAL**: No user story work can begin until this phase is complete.

- [x] T002 [P] Create `Engine/Source/Runtime/World/Public/EntityId.h`: `struct EntityId final` with `std::uint32_t world = 0; std::uint32_t index = 0; std::uint32_t generation = 0;`, `IsValid()` (`world != 0 && generation != 0`), `constexpr` equality/inequality over all three fields, no ordering/arithmetic/conversions; doc comment stating the observation-only lifetime doctrine and why the world tag exists (cross-world rejection, FR-003; contract §EntityId, research R1).
- [x] T003 [P] Create `Engine/Source/Runtime/World/Public/EntityTransform.h`: inline `Math::Mat4 ToWorldMatrix(const Math::Transform& local)` composing translation × rotation × scale via the eight `JetEngine::Math` aliases only (include `Math.h`, never `Common_3/**`); doc comment warning that ModifiedSonyMath values must be explicitly initialized (research R6).
- [x] T004 Extend `Engine/Source/Runtime/World/Public/World.h` private section with the storage from data-model.md: nested slot record (`generation`, `alive`, `pendingDestroy`, transform record `{local, world, parent, dirty}`) and members `worldTag_`, `slots_` (`std::vector`), `freeList_`, `pendingDestroy_`. `worldTag_` is the low 32 bits of `Id().Value()`, computed in the constructor, which asserts the derived tag is non-zero — a zero tag would silently make every issued identity invalid (data-model §EntityId precondition, research R1). A newly appended slot is initialized with `generation = 1`; `CreateEntity` never increments it. Members `pendingRelease_`/`released_` are deleted in T008, not here. Depends on T002, T003.

**Checkpoint**: Foundation compiles; user story implementation can begin.

---

## Phase 3: User Story 1 — Populate and clear a world with safe entity identities (Priority: P1) 🎯 MVP

**Goal**: `CreateEntity`/`IsAlive`/`DestroyEntity` with destruction applied only at the `DeferredRelease` safe point; stale and cross-world handles permanently rejected; synthetic `ReleaseToken` seam removed (FR-001..FR-009).

**Independent Test**: `WorldTests.exe` + `JetEngineRuntimeTests.exe` headless — populate, destroy during update, flush, verify liveness/rejection/reuse-generation semantics with no GPU.

### Tests for User Story 1 (write first, must fail)

- [x] T005 [P] [US1] Write `Engine/Source/Runtime/World/Tests/EntityIdTests.cpp` (default-constructed id invalid; `IsValid` requires both a non-zero world tag and a non-zero generation; equality/inequality across all three fields — including ids differing only by world tag; distinct created ids — spec US1 sc.1, FR-002) and add it to the `WorldTests` `Sources` list in `Scripts/Build/Windows/JetEngineBuild.psd1`.
- [x] T006 [P] [US1] Write `Engine/Source/Runtime/World/Tests/EntityLifetimeTests.cpp` (create/alive; **first-ever `CreateEntity` returns a valid identity** — guards the generation-initialization rule; destroy-is-deferred until `FlushPendingRelease` via the existing `WorldTestAccess` seam; alive-until-flush observability; duplicate destroy safe no-op returning `true`; slot reuse increments generation and the stale id is rejected by every operation without mutation; **an identity issued by a second `World` with the same slot index and generation reports not-alive and is rejected by every operation** (FR-003, cross-world edge case); create rejected in `EndingPlay`/`Destroyed`; teardown releases all remaining entities; **a local-transform write and a destruction request issued for the same entity in one update both take effect — the write applies while the entity is alive and the destruction still applies at the release safe point** (spec edge case) — spec US1 sc.2-6, FR-001/003/004/005/006/008/009) and add it to `WorldTests` `Sources` in `Scripts/Build/Windows/JetEngineBuild.psd1`.

### Implementation for User Story 1

- [x] T007 [US1] Implement in `Engine/Source/Runtime/World/Public/World.h` + `Private/World.cpp`: `CreateEntity` (free-list reuse, newly appended slots start at `generation = 1` and creation never increments it, identity transform record, stamps `worldTag_` into the returned id, phase-gated per research R7 with a diagnostic on rejection), `IsAlive` (world tag → range → alive → generation, in that order), `DestroyEntity` (validate, mark pending, record index; duplicate → no-op `true`; invalid/stale/foreign-world → `false`), and repurpose `FlushPendingRelease` to release pending slots (clear, `generation++`, push to free-list). World teardown releases all remaining entities implicitly with the storage (FR-009) — assert this in T006 rather than adding a separate path. Makes T005/T006 pass.
- [x] T008 [US1] Remove the synthetic seam from `Engine/Source/Runtime/World/Public/World.h` + `Private/World.cpp`: delete `ReleaseToken`, `RequestRelease`, `WasReleased`, `PendingReleaseCount`, `pendingRelease_`, `released_`; add `AliveEntityCount()`/`PendingDestroyCount()` observers; migrate `Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp` release assertions to entity-based equivalents (FR-007).
- [x] T009 [US1] Migrate `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp` (the `RequestRelease(7)`/`WasReleased(7)` block near lines 160-180) to create a real entity, destroy it during `Tick`, and assert it is alive through `Tick` and released only in the `DeferredRelease` phase (SC-006).
- [x] T010 [US1] Checkpoint: regenerate the solution, build Debug, run `Binaries/Win64/Debug/WorldTests.exe` and `Binaries/Win64/Debug/JetEngineRuntimeTests.exe` — all green, and `Engine/Source/Runtime/World/Public/World.h` no longer contains the token API.

**Checkpoint**: US1 fully functional and testable independently — this is the MVP.

---

## Phase 4: User Story 2 — Place entities in the world (Priority: P1)

**Goal**: One implicit transform record per entity; identity defaults; local TRS round-trip; copies only; pinned-convention helper (FR-010..FR-013).

**Independent Test**: `WorldTests.exe` headless — defaults, round-trip within epsilon, stale-id rejection, `ToWorldMatrix` against the 003.05 pinned expectations.

### Tests for User Story 2 (write first, must fail)

- [x] T011 [P] [US2] Write `Engine/Source/Runtime/World/Tests/EntityTransformTests.cpp` (new entity has identity local and world placements; explicit non-identity TRS round-trips within epsilon; get/set rejected for invalid/stale/foreign-world ids with `out` and storage untouched; `GetWorldMatrix` returns a copy; plus `ToWorldMatrix` convention cases mirroring `Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp` pinned expectations — identity, translation, quaternion rotation, TRS composition — spec US2 sc.1-4, FR-010/011/013) and add it to `WorldTests` `Sources` in `Scripts/Build/Windows/JetEngineBuild.psd1`.

### Implementation for User Story 2

- [x] T012 [US2] Implement in `Engine/Source/Runtime/World/Public/World.h` + `Private/World.cpp`: explicit identity initialization of the transform record in `CreateEntity`; `SetLocalTransform` (alive check, store copy, set dirty), `GetLocalTransform` (copy out), `GetWorldMatrix` (copy of cached matrix); all rejections — including foreign-world ids — mutate nothing and leave `out` untouched (contract semantics table). Makes T011 pass.
- [x] T013 [US2] Checkpoint: build and run `Binaries/Win64/Debug/WorldTests.exe` — green.

**Checkpoint**: US1 + US2 both work independently. FR-013's cross-platform half is delivered in Phase 7.

---

## Phase 5: User Story 3 — Compose entities into hierarchies (Priority: P2)

**Goal**: Guarded parenting, `parent.world * child.local` propagation, dirty-subtree recomputation, detach-on-parent-destroy (FR-014..FR-017).

**Independent Test**: `WorldTests.exe` headless — three-level chain matrices within epsilon, every rejection case, detach semantics at the flush.

### Tests for User Story 3 (write first, must fail)

- [x] T014 [P] [US3] Write `Engine/Source/Runtime/World/Tests/EntityHierarchyTests.cpp` (SetParent/ClearParent/GetParent happy paths; reject self-parent, invalid/stale/destroyed/foreign-world participants, direct and transitive cycles — relationships unchanged after each rejection; three-level chain world matrices equal the composition rule within epsilon; parent local change recomputes descendants while an untouched independent entity's matrix is bit-identical; reparent dirties the moved subtree; destroying a parent at flush detaches surviving children to roots keeping local placement, next update computes their world from local alone; **attaching a child to a parent whose destruction is already pending succeeds while that parent is still alive, and the child is detached to a root when the flush applies the destruction**; **`UpdateTransforms()` on an empty world, and on a world with no dirty placements, completes as a no-op without error** (both spec edge cases) — spec US3 sc.1-5, edge cases, FR-014/015/016/017) and add it to `WorldTests` `Sources` in `Scripts/Build/Windows/JetEngineBuild.psd1`.

### Implementation for User Story 3

- [x] T015 [US3] Implement `SetParent`/`ClearParent`/`GetParent` in `Engine/Source/Runtime/World/Public/World.h` + `Private/World.cpp` with ancestor-walk cycle rejection (research R3); successful assignment marks the child dirty.
- [x] T016 [US3] Implement `UpdateTransforms()` in `Engine/Source/Runtime/World/Private/World.cpp` as the memoized two-pass from research R4 (effective-dirty resolution, parents-first recomputation via `ToWorldMatrix`, clear all dirty flags). Depends on T015.
- [x] T017 [US3] Extend the release flush in `Engine/Source/Runtime/World/Private/World.cpp`: before releasing a pending slot, scan alive slots and detach its surviving children to roots (clear parent, keep local, set dirty) per FR-017/research R5. Depends on T015.
- [x] T018 [US3] Checkpoint: build and run `Binaries/Win64/Debug/WorldTests.exe` — green, including T014.

**Checkpoint**: All world-local behavior (US1-US3) is complete and headless-verified.

---

## Phase 6: User Story 4 — Entities survive losing and regaining the screen (Priority: P2)

**Goal**: `WorldId`, `EntityId`, liveness, and transforms unchanged across a presentation-surface replacement; final shutdown still destroys the World (FR-018, roadmap 003.14).

**Independent Test**: the surface-lifecycle suite in `JetEngineRuntimeTests` (primary, no GPU) + `render-surface-reload.ps1` on Windows + `android-surface-resume.ps1` on device.

### Tests for User Story 4 (write first, must fail)

- [x] T019 [P] [US4] Extend `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp` (built into `JetEngineRuntimeTests`, driven by the null graphics device — no GPU): create an entity, set a non-identity transform, drive surface unload/reload through the public runtime API, assert `WorldId`, `EntityId`, liveness, and the transform are unchanged, then assert final shutdown destroys the World with its entities (spec US4 sc.1-2, research R9 layer 1).

### Implementation for User Story 4

- [x] T020 [US4] Create the marker entity in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp` `OnWorldOpening`: one entity with a documented non-identity transform, retained `EntityId` on the instance (research R9 layer 2).
- [x] T021 [US4] Emit the marker from the game side, not the host: in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`, record the marker entity's id and transform through the existing `DiagnosticRecorder` channel during `OnTick` (the host cannot see Sandbox-owned identities, so the trace entry must originate in the game instance). Depends on T020.
- [x] T022 [US4] Determine whether records written to that diagnostic channel already reach the automation lifecycle trace file produced via `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`; if they do not, extend the trace serialization so they do. Record which of the two paths was taken in the feature directory so T023/T024 assert against the real format. Depends on T021.
- [x] T023 [US4] Extend `Tests/Integration/render-surface-reload.ps1` to assert the new trace markers are identical across the reload and that final shutdown still reports World destruction. Depends on T022.
- [x] T024 [US4] Extend `Tests/Integration/android-surface-resume.ps1` with the same marker assertions for a real device surface teardown/recreate (authored and reviewed now; the on-device run happens with the other deferred device work if no hardware is connected). Depends on T022.

**Checkpoint**: All four user stories delivered on Windows.

---

## Phase 7: Cross-Platform Parity (FR-013 / SC-002)

**Purpose**: Make the "equivalent results on both supported platforms" claim a measurement instead of an assumption. Android has exactly one native test executable today and the generator hard-codes it, so the entity and transform suites can currently only be compiled for arm64, never run (research R11).

**Independent Test**: after US1-US3 are complete, `JetEngineWorldTests` builds for arm64 and passes on a connected device, covering the same TRS composition and hierarchy propagation asserted on Windows. Unlike the user-story phases this one is *not* independently demonstrable — it re-runs their behavior on a second platform, so it can only be validated once they exist.

- [x] T025 Generalize `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` to emit every `NativeExecutable` manifest entry from a loop instead of the hand-written `JetEngineCoreMathTests` block (currently ~lines 282-324), replacing the global "must link only `JetEngineCore`" guard with a per-target allowed-reference check that preserves that constraint for `JetEngineCoreMathTests` (research R11). Genuinely independent: pure generator refactor, touches no feature source, and may run at any point after T001.
- [x] T026 Add a `JetEngineWorldTests` `NativeExecutable` entry to `Scripts/Build/Android/JetEngineAndroidBuild.psd1` — sources `Engine/Tests/TestMain.cpp`, `Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp`, `EntityIdTests.cpp`, `EntityLifetimeTests.cpp`, `EntityTransformTests.cpp`, `EntityHierarchyTests.cpp` (the same six sources as the Windows `WorldTests` target), references `JetEngineCore` and `World`, includes matching that target — and extend `Scripts/Build/Android/BuildJetEngineAndroid.ps1` to build it alongside `JetEngineCoreMathTests`. Depends on T025 and on T014, which creates the last of those six sources; the target cannot compile until the US1-US3 implementation exists.
- [x] T027 Create `Tests/Integration/android-world-tests.ps1` modelled on `Tests/Integration/android-core-math.ps1`: push `JetEngineWorldTests` to a connected device, run it, and fail on any non-zero exit or failed assertion — proving the transform and hierarchy conventions hold on NEON, not just SSE. The script may be authored after T026, but it can only pass once T018 closes US3. Depends on T026 and T018.

**Checkpoint**: SC-002's cross-platform claim is measurable and measured.

---

## Phase 8: Polish & Cross-Cutting Concerns

- [x] T028 [P] Create `Tests/Architecture/verify-world-vocabulary.ps1`: fail if `Engine/Source/Runtime/World` sources introduce the reserved gameplay vocabulary (actor, pawn, controller, game mode, camera), following the conventions of `Tests/Architecture/verify-foundation-boundary.ps1` (research R10, FR-020). Keep *camera* in the banned set deliberately — see T032.
- [x] T029 [P] Extend `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` with compile-time guards for the entity API: `static_assert` that `CreateEntity`/getters return values or `bool` with out-parameters — never pointers/references into storage — and that the public World surface exposes no graphics or gameplay type (FR-012, contract §Contract guards). Depends on T015: the asserted getters span US2 (`GetLocalTransform`, `GetWorldMatrix`) and US3 (`GetParent`).
- [x] T030 [P] Update `Engine/Source/Runtime/World/README.md`: entity/transform ownership, handle lifetime doctrine (including the world tag and why cross-world handles are rejected), phase gating, release-safe-point semantics, hierarchy and detach-on-destroy behavior, and removal of the `ReleaseToken` seam (Constitution principles V/VI). Depends on T018 so the documented hierarchy behavior matches what shipped.
- [x] T031 [P] Update `Docs/Architecture/02-module-map.md` (World row gains entity/transform storage), `Docs/Architecture/08-core-lifecycle-design.md` ("Deferred, but seated" object-model row → delivered by ADR-0008/this feature), and `Docs/Architecture/07-core-engine-roadmap.md` (mark 003.06-003.14 delivered; update the "Current baseline" table row for entity and transform storage).
- [x] T032 Record the unresolved camera-placement question in `Docs/Architecture/07-core-engine-roadmap.md` at item 003.17: ADR-0007 and ADR-0008 both forbid *camera* semantics inside the Engine `World` module, while 003.17 as written places an active-camera record and selection rule there — and from this feature onward `verify-world-vocabulary.ps1` enforces the ban mechanically. Note that 003.17 therefore requires a superseding or clarifying ADR (deciding whether the camera record belongs in `World`, `RenderCore`, or Framework) before implementation. Do **not** edit ADR-0008's accepted text: the constitution requires a new ADR for a semantic change, and the roadmap is the subordinate document where implementation sequencing is recorded.
- [x] T033 Tick the three remaining follow-up boxes in `Docs/Architecture/Decisions/0008-handle-based-entity-core.md` (implementing feature spec opened — already satisfied by this feature; docs synchronized; `ReleaseToken` removed) once T008 and T031 are done.
- [x] T034 Windows full-matrix gate: `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, `Tests/Architecture/verify-generated-output.ps1`, build Debug + Release + Automation, run every test executable in `Binaries/Win64/<Config>/`, plus `Tests/Architecture/verify-foundation-boundary.ps1` and the new `Tests/Architecture/verify-world-vocabulary.ps1` — all green.
- [x] T035 Android build gate: `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` then `Scripts/Build/Android/BuildJetEngineAndroid.ps1` — native arm64 compilation of the extended `World` module, its consumers, and `JetEngineWorldTests` succeeds for both configurations. Depends on T026 and on every implementation task (the Android target compiles the same sources Windows does).
- [x] T036 Execute `specs/005-world-entity-transform/quickstart.md` steps 1-4 end-to-end (step 5's device portions — `android-world-tests.ps1` and `android-surface-resume.ps1` — only if hardware is connected) and record the outcome per step in the feature directory.

---

## Dependencies & Execution Order

### Phase Dependencies

- **Setup (P1)** → **Foundational (P2)** → user stories.
- **US1 (Phase 3)**: depends only on Foundational. **This is the MVP.**
- **US2 (Phase 4)**: depends on Foundational + T007 (entities must exist to carry transforms). Test T011 can be written in parallel with US1 implementation.
- **US3 (Phase 5)**: depends on US2 (composes local transforms) and on US1's flush (T017 extends it).
- **US4 (Phase 6)**: depends on US1 + US2 (an entity with a non-identity transform); does not need US3.
- **Parity (Phase 7)**: split. T025 is fully independent of the feature source and may run any time after T001. T026 needs all six test files to exist (so, after T014) and needs the US1-US2 implementation to compile. T027 can only *pass* after T018 closes US3. This phase re-runs existing behavior on a second platform rather than adding behavior, so it is deliberately not an independently demonstrable increment.
- **Polish (Phase 8)**: the three `[P]` tasks are file-disjoint but have different prerequisites — T028 any time after T001 (it inspects sources, not the API), T029 after T015 (its `static_assert`s name getters introduced across US2 and US3), T030 after T018 (the README documents hierarchy behavior). T031/T032/T033 after all stories; T034-T036 last.

### Story completion order

```text
T001 → T002/T003 → T004
  → US1: T005/T006 → T007 → T008 → T009 → T010
      → US2: T011 → T012 → T013
          → US3: T014 → T015 → T016/T017 → T018
          → US4: T019/T020 → T021 → T022 → T023/T024
              → Polish: T028/T029/T030/T031 → T032 → T033 → T034 → T035 → T036

T025 runs any time after T001 (independent).
T026 needs T014 (its last source file) + the US1-US2 implementation.
T027 needs T026 and T018 (US3 complete) before it can pass.
```

### Parallel Opportunities

- T002 ∥ T003 (different new headers).
- T005 ∥ T006 (different new test files; both only need T004).
- US3 (T014-T018) ∥ US4 (T019-T024) once T013 passes — disjoint file sets.
- T025 ∥ everything (independent generator refactor). T026/T027 are *not* parallel with US3: they consume its test file and its implementation.
- T019 ∥ T020 (different files, both start US4).
- T023 ∥ T024 (different scripts, both after T022).
- T028 ∥ T029 ∥ T030 ∥ T031 (disjoint files).

## Parallel Example: User Story 1

```text
# After T004, launch together:
Task: "Write EntityIdTests.cpp (T005)"
Task: "Write EntityLifetimeTests.cpp (T006)"
# Then serially: T007 (implementation) → T008 (seam removal) → T009 (phase tests) → T010 (checkpoint)
```

## Implementation Strategy

**MVP first (US1 only)**: T001-T010 delivers a World that can be populated
and safely cleared — the deferred-release queue's first production producer
and the ADR-0008 seam removal. Stop, validate headless, then continue.

**Incremental delivery**: each story checkpoint (T010, T013, T018, T024)
leaves Windows green and headless suites passing; Phase 7 then makes the
Android claim measurable, and Phase 8 closes docs and gates.

## Notes

- Every new test file must be added to the `WorldTests` `Sources` array in
  `Scripts/Build/Windows/JetEngineBuild.psd1` in the same task that creates
  it, and the solution regenerated — generated output is never hand-edited
  (Constitution VII). Phase 7 mirrors the same six sources into the Android
  manifest.
- Math values are SIMD-aligned and intentionally uninitialized by default —
  every `Math::Transform`/`Math::Mat4` in tests and implementation must be
  explicitly initialized (roadmap 003.05 warning).
- Epsilon comparisons for all floating-point assertions; never assume
  `Math::Vec3` is 12 bytes.
- No task may add a Forge include, a gameplay word to `World`, or a public
  operation returning a pointer/reference into storage — T028/T029 enforce
  this mechanically at the end, but reviews enforce it per-task.
