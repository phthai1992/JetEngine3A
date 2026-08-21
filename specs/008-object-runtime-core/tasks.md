---

description: "Task list for feature 008 — Object Runtime Core"
---

# Tasks: Object Runtime Core

**Input**: Design documents from `/specs/008-object-runtime-core/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/object-runtime-contract.md), [quickstart.md](quickstart.md)

**Authority**: accepted [ADR-0011](../../Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md), stages 1 and 2 only.

**Tests**: **Included and mandatory.** Spec FR-030 requires every behaviour to be
verifiable headless, Constitution principle VI requires proportional verification,
and [quickstart.md](quickstart.md) names each test. This is not the optional case.

**SC-006 applies to every task below**: no task in this feature requires a
graphics device, and none may introduce one. Every test target here runs on the
existing headless host or on no host at all (FR-030, SC-006).

**Organization**: grouped by user story so each is independently implementable and
testable.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel — different files, no dependency on incomplete work
- **[Story]**: which user story the task serves (US1…US5)
- Every task names its exact file path

## Path Conventions

Native engine modules inside the authored, generated build graph:

- New module: `Engine/Source/Runtime/ObjectRuntime/{Public,Private,Tests}/`
- Engine session: `Engine/Source/Runtime/EngineRuntime/{Public,Private,Tests}/`
- Game project: `Projects/Sandbox/Source/Sandbox/{Public,Private,Tests}/`
- Authored manifests: `Scripts/Build/{Windows,Android}/`
- Architecture scans: `Tests/Architecture/`

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: create the module and make its boundary checkable **before** it has
any content to hide behind. Plan step 1.

- [x] T001 Create the module tree `Engine/Source/Runtime/ObjectRuntime/{Public,Private,Tests}/` with a minimal compiling `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp` containing only the `JetEngine::ObjectRuntime` namespace, so the target links before it does anything
- [x] T002 [P] Add the `ObjectRuntime` static library (`Sources` = the T001 stub `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`) and the `ObjectRuntimeTests` application (`Sources` = `Engine/Tests/TestMain.cpp`) to `Scripts/Build/Windows/JetEngineBuild.psd1`, with `Includes` limited to `Engine/Source/Runtime/Core/Public` and `Engine/Source/Runtime/ObjectRuntime/Public`, `References=@('JetEngineCore')` on the application only, and **no** `UsesFoundationMath` on either (research R8). Neither target may be authored with an empty `Sources` list
- [x] T003 [P] Add the same two targets, with the same non-empty `Sources`, to `Scripts/Build/Android/JetEngineAndroidBuild.psd1` using that manifest's semicolon-separated array style, again without the foundation math capability
- [x] T004 [P] Add `Engine\Source\Runtime\ObjectRuntime` to the `$moduleRoots` list in `Tests/Architecture/verify-world-vocabulary.ps1`
- [x] T005 [P] Extend the fixture layout under `Tests/Architecture/fixtures/world-vocabulary/` so the `-RunFixtureTests` self-test proves the new root is genuinely visited rather than passing vacuously (research R7)
- [x] T006 [P] Add an `ObjectRuntime` forbidden-edge check to `Tests/Architecture/verify-foundation-boundary.ps1`, modelled on the existing `$forbiddenRenderReferences` block, rejecting any `Includes` or `References` entry naming `World`, `JetEngineRuntime`, `GraphicsRHI`, `ForgeBackend`, `RenderCore`, `Renderer`, `Sandbox`, or any Framework path
- [x] T007 [P] Write `Engine/Source/Runtime/ObjectRuntime/README.md` stating ownership, allowed and forbidden dependencies, lifetime rules, invariants, and **thread-safety**: the table and registry are not thread-safe, have no thread affinity of their own, and are driven from the frame thread (Constitution principle V, contract C9, FR-029)
- [x] T007a [P] Extend the fixture layout under `Tests/Architecture/fixtures/foundation-boundary/` so that scanner's own `-RunFixtureTests` self-test proves the new `ObjectRuntime` edge check fires, rather than passing vacuously the way T005 prevents for the vocabulary scan
- [x] T007b Add the `ObjectRuntime` consumer edges to **both** authored manifests, without which T034 cannot link: `Includes` += `Engine/Source/Runtime/ObjectRuntime/Public` on the static libraries `JetEngineRuntime` and `Sandbox`; `Includes` + `References` += `ObjectRuntime` on the applications `JetEngineSandbox`, `JetEngineTests`, `JetEngineRuntimeTests`, `HeadlessHostTests`, and `SandboxPublicContractCompile`. Reference lists in these manifests are explicit and flat — there is no transitive linking, so every consumer must name it. `World` gets **no** edge: that is stage 3 and is out of scope
- [x] T008 Regenerate the Windows solution with `Scripts/Build/Windows/GenerateJetEngineSolution.ps1`, confirm both new targets appear and build in Debug, Release, and Automation, and confirm both architecture scans pass against the still-empty module

**Checkpoint**: the module exists, builds, and its boundary is mechanically
enforced. Every later task lands inside a fence that is already checked.

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: the identity value and the object base, which every user story needs.
`Object::GetClass()` is declared by the class-identity macro, so `ClassInfo` and
`Object` land together.

**⚠️ CRITICAL**: no user story work can begin until this phase is complete.

- [x] T009 Define `ObjectId {std::uint32_t index; std::uint32_t generation;}` with `IsValid()`, equality, and inequality in `Engine/Source/Runtime/ObjectRuntime/Public/ObjectId.h`, documenting that generation `0` is invalid and that it carries no world tag because there is one table per session (data-model, contract C3)
- [x] T010 Define `struct ClassInfo {const char* name; const ClassInfo* parent; std::size_t size; Object* (*create)();}` in `Engine/Source/Runtime/ObjectRuntime/Public/ClassInfo.h`, documenting that class identity is **by address** and that a null `create` is a normal state
- [x] T011 Add the `JET_OBJECT_BODY(ThisClass, ParentClass)` and `JET_OBJECT_IMPL(ThisClass, ParentClass)` macro pair to `Engine/Source/Runtime/ObjectRuntime/Public/ClassInfo.h`, installing `Super`, a `StaticClass()` returning a function-local static, the `GetClass()` override, and the factory (FR-018)
- [x] T012 Define `class Object` — virtual destructor, deleted copy and move, protected default constructor, `Id()`, virtual `GetClass()` — in `Engine/Source/Runtime/ObjectRuntime/Public/Object.h`, with `ObjectTable` as the only friend permitted to stamp the identity
- [x] T013 Implement `Object` and its root `StaticClass()` in `Engine/Source/Runtime/ObjectRuntime/Private/Object.cpp`, whose `ClassInfo` has a null parent and a null factory
- [x] T014 [P] Write `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectIdTests.cpp` covering the invalid default, distinct identities from distinct slots, distinct identities from different occupancies of one slot, and equality/inequality (FR-001, FR-002)
- [x] T015 Add `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectIdTests.cpp` to the `ObjectRuntimeTests` sources in both authored manifests — `Engine/Tests/TestMain.cpp` is already there from T002/T003 — and confirm the target runs green from `Build\TestRun\ObjectRuntimeTests.exe`

**Checkpoint**: identity and the object base exist and are tested. User stories can
begin.

---

## Phase 3: User Story 1 — A reference to a destroyed object never lies (Priority: P1) 🎯 MVP

**Goal**: create an object, hold its identity, destroy it, and have the identity
report the truth forever after — never a crash, never a different object.

**Independent Test**: create, keep the identity, destroy, flush, create again into
the reused storage, and confirm the first identity resolves to nothing while the
second resolves to the new object.

### Tests for User Story 1 ⚠️

> Write these first and confirm they fail before implementing.

- [x] T016 [P] [US1] Write the resolution and rejection tests in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: resolve a live object; reject an out-of-range index; reject a released slot; confirm a rejected resolution observes and mutates nothing (FR-003)
- [x] T017 [P] [US1] Add the cross-table test to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: an identity issued by one table resolves to null against a second, independently constructed table (FR-005, FR-027)
- [x] T018 [P] [US1] Add the slot-reuse test to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: destroy, flush, create again into the same index, and confirm the old identity is rejected — the decisive test that fails if creation ever advances the generation or release ever does not. Run **at least 100 cycles** over the same slot, retaining every identity issued, and assert that not one of them resolves to a later object: SC-001 states that threshold and a single cycle does not meet it (FR-004, SC-001)

### Implementation for User Story 1

- [x] T018a [P] [US1] Add the destruction-rejection test to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: `Destroy` of the invalid identity, of a released identity, and of an identity issued by a second table each reports failure and leaves `AliveCount()` and `PendingDestroyCount()` unchanged (FR-009, quickstart step 3)
- [x] T019 [US1] Declare `ObjectTable` with its private slot layout — `Core::Owned<Object> owned`, `Object* borrowed`, `generation`, `alive`, `pendingDestroy` — plus the slot vector, free list, and pending queue, in `Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h`, and document in that header that the type is **not thread-safe**, has no thread affinity of its own, and is driven from the frame thread (Constitution principle V, contract C9)
- [x] T020 [US1] (FR-006) Implement `Create<T>(args...)` in `Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h` and `Private/ObjectTable.cpp`: take a free slot or append one, construct the instance, stamp its identity **after** construction, and never advance the generation on creation (research R10, contract C8)
- [x] T021 [US1] Implement `Resolve(ObjectId)` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`, checking index range, then aliveness, then generation, in that order, returning null and reading nothing further at the first failure
- [x] T022 [US1] Implement `Destroy(ObjectId)` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp` as a recorded request that leaves the object alive and resolvable, with a repeat request as a safe no-op that reports success and does not queue the slot twice (FR-008)
- [x] T023 [US1] Implement `FlushPendingDestroy()` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp` with an **index walk that re-reads the queue length each iteration**, so a request appended by a destructor is serviced in the same flush; advance the generation on release and return the index to the free list, retiring the slot instead when the generation has saturated (research R4, R5). Saturation cannot be reached by running 2³² releases, so expose the retirement threshold as a private, test-visible constant and have T018b drive a slot to it directly — the behaviour is verified, not merely documented
- [x] T018b [P] [US1] Add the saturation test to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: drive one slot to the retirement threshold through the test-visible constant, confirm it is **not** returned to the free list, and confirm a later creation takes a different index (spec edge case, research R5)
- [x] T024 [US1] Implement `AliveCount()` and `PendingDestroyCount()` in `Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h`, counting an object pending destruction as still alive, matching `World`'s rule (FR-013)

**Checkpoint**: US1 is complete and independently testable. The table owns objects,
identities never lie, and the leak guard exists. This is the MVP.

---

## Phase 4: User Story 2 — Destruction happens at one predictable moment (Priority: P1)

**Goal**: object memory goes away at exactly one known point in the frame, nothing
is mid-traversal when it does, and the one operation that cannot wait is fenced.

**Independent Test**: request destruction mid-frame and confirm the object survives
until the release phase; observe the release phase performing object flush, then
World release flush, then transform settle, in that order.

### Tests for User Story 2 ⚠️

- [x] T025 [P] [US2] Write the deferred-timing tests in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: after `Destroy`, the object is still resolvable and still counted alive; only after the flush is it gone; a destructor counter proves it is destroyed exactly once (FR-008, FR-012)
- [x] T026 [P] [US2] Write the reentrancy test in `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp`: an object whose destructor destroys a second object leaves both gone after a **single** flush (research R4)
- [x] T027 [P] [US2] Write `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp` covering registered mode: a stack-allocated object registers and resolves; `Unregister` takes effect immediately with no flush; a second registration of the same instance returns the invalid identity; and the **correct order** — unregister, then destroy — leaves the table with nothing resolvable, which is the obligation contract C6 places on the owner and which the table cannot detect if it is violated (FR-007, FR-010)
- [x] T028 [P] [US2] Add the safe-point tests to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp`: `DestroyImmediate` inside an open scope destroys at once; **`DestroyImmediate` with no scope open is rejected in a debug build** — the test that keeps contract C5 from being decorative (FR-011)
- [x] T029 [P] [US2] Add the teardown test to `Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp`: a table torn down with live owned objects destroys them in reverse creation order and makes the outstanding count observable (FR-014)

### Implementation for User Story 2

- [x] T030 [US2] Implement `ObjectTable::SafePointScope` as an RAII depth counter in `Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h`, documenting that the table knows only *that* a safe point is open and never *which* phase, because `FramePhase` lives at L4 (research R3, contract C5)
- [x] T031 [US2] Implement `DestroyImmediate(ObjectId)` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`, asserting an open scope in a debug build and destroying without touching the pending queue
- [x] T032 [US2] Implement `Register(Object&)` and `Unregister(ObjectId)` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`, with the borrowed pointer, immediate release, generation advance on unregister, and rejection of a duplicate registration (FR-007, FR-010)
- [x] T033 [US2] Implement the destructor of `ObjectTable` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`: destroy remaining owned objects in reverse creation order, leave registered entries alone, and expose the outstanding count
- [x] T034 [US2] Add the `ObjectTable` and `ClassRegistry` members to `EngineRuntime::Impl` in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, **declared before `worldContext_`** so teardown destroys the World first and the objects second (research R1, data-model teardown order)
- [x] T035 [US2] Insert `ObjectTable::FlushPendingDestroy()` as step 1 of the `DeferredRelease` phase in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, inside a `SafePointScope`, ahead of `worldContext_.FlushCurrentWorldRelease()`, with its own `Record` marker so the order is observable by the diagnostic harness; open a `SafePointScope` for `WorldTransition` as well
- [x] T036 [US2] Extend `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp` to assert the pinned three-step release order, and to assert that an object destroyed in the flush whose destructor requests entity destruction has that entity released in the **same** frame (contract C7, SC-008)

**Checkpoint**: US1 and US2 both work. Destruction timing is pinned, both modes
exist, and the engine session drives the flush.

---

## Phase 5: User Story 3 — Configuration names a type and the engine builds it (Priority: P1)

**Goal**: a type name reaches the engine and comes back as an instance; a wrong
name is rejected cleanly. This is the story that stops the tier landing bare.

**Independent Test**: from the game project, construct an object from a supplied
type name, release it, and confirm the table reports nothing alive; then repeat
with an unregistered name and confirm a reported rejection rather than a crash.

### Tests for User Story 3 ⚠️

- [x] T037 [P] [US3] Write `Engine/Source/Runtime/ObjectRuntime/Tests/ClassRegistryTests.cpp` covering a registered name constructing an instance whose `GetClass()` is that exact class, and a duplicate name being rejected rather than silently replacing (FR-019)
- [x] T038 [P] [US3] Add the rejection tests to `Engine/Source/Runtime/ObjectRuntime/Tests/ClassRegistryTests.cpp`: an unregistered name returns the invalid identity and constructs nothing; a class whose factory is null fails the same way, with zero crashes and zero partially constructed objects (FR-020, SC-004)
- [x] T039 [P] [US3] Add the independence test to `Engine/Source/Runtime/ObjectRuntime/Tests/ClassRegistryTests.cpp`: two registries hold different class sets at the same time, and two tables hold different object sets at the same time, with **no shared or ambient state** between either pair — the property self-registration and a global object array would each have destroyed (research R6, FR-026, FR-027)

### Implementation for User Story 3

- [x] T040 [US3] Implement `ClassRegistry` with explicit `Register(const ClassInfo&)`, `Find(name)`, and `Count()` in `Engine/Source/Runtime/ObjectRuntime/Public/ClassRegistry.h` and `Private/ClassRegistry.cpp`, with **no static self-registration anywhere** (research R6)
- [x] T041 [US3] Implement `ObjectTable::CreateByName(const ClassRegistry&, std::string_view)` in `Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp`, taking the registry explicitly and returning the invalid identity for an unknown name or a null factory
- [x] T042 [US3] Add the public accessor returning `ObjectRuntime::ObjectTable&` (and the registry) to `Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h`, documenting the borrow terms, so a game reaches it through the `EngineRuntime&` already carried by `GameInstanceContext` (research R2)
- [x] T043 [US3] Declare one demonstrated object type with `JET_OBJECT_BODY` in `Projects/Sandbox/Source/Sandbox/Public/SandboxGameInstance.h` and define it with `JET_OBJECT_IMPL` in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`
- [x] T044 [US3] In `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`, register the class during `OnInit`, construct one instance **by name** during `OnWorldOpening` from a project-supplied string as configuration would supply it, hold its identity, and release it during `OnWorldClosing` (research R9, FR-028)
- [x] T045 [US3] Write `Projects/Sandbox/Source/Sandbox/Tests/SandboxObjectConsumerTests.cpp` asserting the demonstrated object is constructed by name, is resolvable while the world is open, and that `AliveCount()` is zero after the world closes and the flush runs; add it to both manifests' Sandbox test sources (FR-028, SC-002)

**Checkpoint**: the tier has a real consumer. US1, US2, and US3 all work.

---

## Phase 6: User Story 4 — Code can ask what a reference is (Priority: P2)

**Goal**: hold a reference and find out whether it is the kind of thing you can act
on, before acting on it.

**Independent Test**: build a three-level hierarchy plus an unrelated branch and
confirm every type question answers correctly in both directions.

### Tests for User Story 4 ⚠️

- [x] T046 [P] [US4] Write `Engine/Source/Runtime/ObjectRuntime/Tests/ClassIdentityTests.cpp` with a three-level hierarchy plus one unrelated branch, asserting each object answers `IsA` yes for its own class, its parent, and its grandparent (FR-016)
- [x] T047 [P] [US4] Add the negative cases to `Engine/Source/Runtime/ObjectRuntime/Tests/ClassIdentityTests.cpp`: a base instance is not a derived class; an object is not a sibling-branch class; `Cast` to an unrelated class yields null rather than a wrongly-typed pointer (FR-017)
- [x] T048 [P] [US4] Add the class-metadata test to `Engine/Source/Runtime/ObjectRuntime/Tests/ClassIdentityTests.cpp`: every class reports its registered name and its parent chain terminates at the root (FR-015)

### Implementation for User Story 4

- [x] T049 [US4] Implement `IsA<T>(const Object&)` in `Engine/Source/Runtime/ObjectRuntime/Public/ClassInfo.h`, walking the parent chain and comparing `ClassInfo` addresses
- [x] T050 [US4] Implement `Cast<T>(Object*)` and its const overload in `Engine/Source/Runtime/ObjectRuntime/Public/ClassInfo.h`, returning null on a failed conversion, and add a static assertion that `T` derives from `Object` so a misuse is a compile error rather than a runtime null (SC-003)

**Checkpoint**: all four capability stories are complete and independently
testable.

---

## Phase 7: User Story 5 — Nothing that works today changes (Priority: P1)

**Goal**: prove the new tier disturbed nothing, and that its boundary is enforced
rather than promised.

**Independent Test**: run every pre-existing suite unchanged, then run both
architecture scans.

- [x] T051 [US5] (SC-005) Run every pre-existing suite from `Build\TestRun\` — `WorldTests`, `RenderCoreTests`, `RendererTests`, `JetEngineRuntimeTests`, `HeadlessHostTests`, `JetEngineTests`, `ForgeBackendTests` — and confirm all pass with **zero** changes to their expectations
- [x] T052 [US5] (FR-022, FR-023, SC-007) Run `Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests` and confirm `ObjectRuntime` declares an edge to `Core` and to nothing above it, in **both** authored manifests
- [x] T053 [US5] (FR-024, SC-007) Run `Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests` and confirm both the production scan and the fixture self-test pass, so the new root is proven visited rather than passing vacuously
- [x] T054 [US5] Extend `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` to include every `ObjectRuntime` public header, confirming each is includable on its own and exposes no foundation type and no `std::shared_ptr`; add a `static_assert` on `sizeof(ClassInfo)` pinning it to exactly the four declared members, so adding per-field reflection data becomes a deliberate, failing change rather than a silent one (FR-021, FR-025)
- [x] T055 [US5] Confirm `git status` shows **no file changed** under `Engine/Source/Runtime/World/` — the mechanical check that stage 3 did not leak into this feature
- [x] T056 [US5] (SC-009) Build the module and its tests for Android arm64 with `Scripts/Build/Android/BuildJetEngineAndroid.ps1` and record the result; no device leg exists for this feature, so nothing is deferred (FR-031)

**Checkpoint**: the feature is complete and provably non-disruptive.

---

## Phase 8: Documentation and Governance Sync

**Purpose**: Constitution principle VI requires documentation to change in the same
contribution as the behaviour it describes. These are ADR-0011's follow-up items
that this feature is responsible for.

- [x] T057 [P] Add the L2 `ObjectRuntime` row to the Engine module table in `Docs/Architecture/02-module-map.md`, and add `ObjectRuntime` to the `EngineRuntime` row's allowed dependencies
- [x] T058 [P] Replace the "L2 — intentionally empty" row in `Docs/Architecture/09-runtime-layers.md` and rewrite its *Deliberate gaps* entry, which must keep stating that there is no garbage collector
- [x] T059 [P] Add the hard rule to `Docs/Architecture/03-dependency-rules.md` that `ObjectRuntime` depends on `Core` alone and that **no entity may become an `Object`**, without weakening the `shared_ptr` ban or the "no hidden globals, no GC" sentence
- [x] T060 [P] Record the **two** safe points — `WorldTransition` and `DeferredRelease` — in `Docs/Architecture/08-core-lifecycle-design.md`, which today names only the deferred-release one, and update its *Deferred, but seated* table
- [x] T061 [P] Tick the completed follow-up items in `Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md` and note this feature as their implementer, leaving the stage 3 item open
- [x] T062 Write `specs/008-object-runtime-core/closure.md` recording what shipped, what was deferred, and any decision corrected during implementation, following the shape of `specs/007-depth-reverse-z/closure.md`
- [x] T063 Walk every step of [quickstart.md](quickstart.md) end to end and confirm each stated expectation holds

---

## Dependencies & Execution Order

### Phase Dependencies

- **Phase 1 Setup**: no dependencies. Deliberately lands the manifest and scanner
  edits **before** the module has content, so the fence is proven first. T007b runs
  after T002/T003 because it edits the same two manifest files.
- **Phase 2 Foundational**: depends on Phase 1. **Blocks every user story.**
- **Phase 3 (US1)**: depends on Phase 2.
- **Phase 4 (US2)**: depends on Phase 3 — both phases implement `ObjectTable`, so
  they are sequential, not parallel.
- **Phase 5 (US3)**: depends on Phase 2 for `ClassInfo`, and on Phase 3 for
  `Create`. Independent of Phase 4 and Phase 6.
- **Phase 6 (US4)**: depends on Phase 2 only. Genuinely independent of US3.
- **Phase 7 (US5)**: depends on every preceding phase — it is the verification
  sweep.
- **Phase 8**: depends on Phase 7.

### Where stories are genuinely independent

- **US3 and US4 can be built in parallel** by different people once Phase 2 and
  Phase 3 are done. US3 touches `ClassRegistry.*`, `ObjectTable.cpp`,
  `EngineRuntime.h`, and Sandbox; US4 touches only `ClassInfo.h`.
- **US1 and US2 cannot.** Both implement `ObjectTable`, in the same two files.
  Marking them parallel would be wrong, so they are not marked.

### Within each story

- Tests are written first and must fail before the implementation lands.
- Header declarations precede the private implementations that satisfy them.
- Module behaviour precedes the engine wiring that drives it.
- The consumer lands last within its story, because it exercises the finished
  contract.

---

## Parallel Execution Examples

**Phase 1 — six independent files:**

```text
T002 Windows manifest        (T007b follows: same files)
T003 Android manifest        (T007b follows: same files)
T004 vocabulary scanner module list
T005 vocabulary scanner fixtures
T006 foundation boundary scanner
T007 module README
T007a boundary scanner fixtures
```

**Phase 3 — the three US1 test tasks target one new file each and share no state:**

```text
T016 resolution and rejection tests
T017 cross-table test
T018 slot-reuse test (>= 100 cycles)
T018a destruction-rejection test
T018b slot-saturation test
```

**After Phase 3 — two stories in parallel:**

```text
Developer A: T037–T045  (US3 — registry, construction by name, Sandbox consumer)
Developer B: T046–T050  (US4 — Cast, IsA, hierarchy tests)
```

**Phase 8 — five documentation files, no shared content:**

```text
T057 02-module-map.md
T058 09-runtime-layers.md
T059 03-dependency-rules.md
T060 08-core-lifecycle-design.md
T061 ADR-0011 follow-up ticks
```

---

## Implementation Strategy

### MVP scope

**Phases 1–3 (T001–T024, including T007a, T007b, T018a, T018b).** That delivers a module with a fenced boundary, typed
objects, safe identities, deferred destruction, and the leak guard — US1 complete
and independently testable. It is a genuine increment: an engine that can own
objects safely, even before it can name their types.

### Incremental delivery

1. Phases 1–2 → the module exists, builds, and its boundary is enforced.
2. Phase 3 → **US1 works. MVP. Stop and validate.**
3. Phase 4 → US2 works; the engine session drives the flush at a pinned position.
4. Phase 5 → US3 works; **the tier now has a real consumer**, which is the
   condition ADR-0011 sets for this feature not landing bare.
5. Phase 6 → US4 works.
6. Phases 7–8 → verified and documented.

Phases 1–5 are the smallest set that satisfies ADR-0011's requirement that this
feature ship a consumer. Stopping before Phase 5 leaves the tier unconsumed, which
the ADR names as the thing not to do.

---

## Notes

- **Out of scope, and no task may drift into it**: stage 3 of ADR-0011 —
  `World : Object`, the widened `EntityId`, the `dirty` flag move, the deletion of
  `WorldId`; every form of garbage collection; strong and weak pointer types;
  `CollectReferences`; property reflection; serialization; code generation; any
  configuration file format or parser; the L6 gameplay object layer. T055 is the
  mechanical guard for the first of these.
- `[P]` means different files with no dependency on incomplete work.
- Every task leaves Windows buildable, per `07-implementation-sequencing.md`.
- Commit after each task or logical group; stop at any checkpoint to validate.
- T005 is easy to skip and would make T053 pass vacuously. Research R7 exists
  because that failure is silent.
