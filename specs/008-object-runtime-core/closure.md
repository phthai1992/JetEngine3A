# Closure: Object Runtime Core

**Feature**: 008-object-runtime-core
**Closed**: 2026-08-21
**Authority**: [ADR-0011](../../Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md) (accepted 2026-08-20), stages 1 and 2 only

## What shipped

The engine has typed objects with safe references, explicit ownership, and
construction from a type name. L2 is no longer empty, and it filled without a
garbage collector, without reflection, and without a line of generated code.

- **`Engine/Source/Runtime/ObjectRuntime`** (L2, new): five public headers and
  three private sources.
  - `ObjectId` — `{index, generation}`, 8 bytes, generation `0` invalid.
    Observation only, with the same semantics `EntityId` has: creation never
    advances the generation, release always does, so every identity issued for
    a previous occupancy is permanently rejectable.
  - `Object` — virtual destructor, non-copyable, non-movable, knows the identity
    the table stamped after its constructor returned. `ObjectTable` is its only
    friend, because the table is the only party that knows which slot holds it.
  - `ClassInfo` plus `JET_OBJECT_BODY` / `JET_OBJECT_IMPL` — name, parent, size,
    optional factory, and nothing else. Identity is by address. `IsA<T>` and
    `Cast<T>` walk the parent chain comparing `ClassInfo` addresses.
  - `ClassRegistry` — an explicitly populated name-to-class map. Nothing
    self-registers.
  - `ObjectTable` — owned mode (`Create<T>`, `CreateByName`), registered mode
    (`Register`/`Unregister`), deferred `Destroy`, safe-point-fenced
    `DestroyImmediate`, `FlushPendingDestroy`, `AliveCount`,
    `PendingDestroyCount`, and the `SafePointScope` marker.
- **`EngineRuntime`** (L4): one `ObjectTable` and one `ClassRegistry` as direct
  members of `Impl`, declared **before** both `gameInstance_` and
  `worldContext_` so teardown runs World → play session → objects. The
  `DeferredRelease` phase now performs three steps in a pinned order —
  `ObjectTable::FlushPendingDestroy()`, then `WorldContext::FlushCurrentWorldRelease()`,
  then `WorldContext::SettleCurrentWorldTransforms()` — inside a single
  `SafePointScope` that spans the phase, with a new `ObjectRelease` diagnostic
  marker so the order is observable in the trace rather than only in the source.
  A second `SafePointScope` brackets `WorldTransition`, in `Tick` and in
  `Initialize`'s startup open. Those are the only two, exactly as contract C5
  states.
- **`Projects/Sandbox`** (L7): `SandboxConfiguredObject`, built by name from a
  project-supplied string on world open, used on every tick through its
  identity, released on world close. This is the consumer ADR-0011 requires so
  the tier does not land bare.
- **Both authored manifests**: two new targets (`ObjectRuntime`,
  `ObjectRuntimeTests`), both **without** `UsesFoundationMath`, and the
  `ObjectRuntime` edge added to all seven Windows consumers and all three
  Android ones. Reference lists in these manifests are explicit and flat, so
  every consumer names it.
- **Both architecture scanners**, and both fixture sets.

**Nothing under `Engine/Source/Runtime/World/` changed.** `git status` reports
zero files there. Stage 3 — `World : Object`, the widened `EntityId`, the
`dirty` flag move, the deletion of `WorldId` — is untouched and still waiting
for its own consumer.

## The boundary is enforced, not promised

- `verify-world-vocabulary.ps1` gained `ObjectRuntime` as a fourth
  `$moduleRoots` entry, and the fixture layout gained a fourth root in every
  repo-shaped fixture plus a new `roots-invalid-objectruntime` case. Without
  that fixture work the new root would have been scanned but never *proven*
  scanned, which is the vacuous pass research R7 exists to prevent. The
  production scan now visits 4 roots and 44 files.
- `verify-foundation-boundary.ps1` gained two `ObjectRuntime` checks:
  a manifest edge check (no include or reference naming `World`,
  `JetEngineRuntime`, `GraphicsRHI`, `ForgeBackend`, `RenderCore`, `Renderer`,
  `Sandbox`, a Framework path, or the foundation, and no `UsesFoundationMath`),
  and a public-header check rejecting `shared_ptr`, `weak_ptr`, and
  `enable_shared_from_this`.
- **The manifest check was restructured so a fixture can exercise it.** The
  existing manifest checks live inside `if (-not $FixtureRoot)` and are
  therefore invisible to the self-test; the new block reads manifests from
  `$scanRoot` instead of `$repoRoot`, so `valid-object-runtime-edges` and the
  four `invalid-object-runtime-*` fixtures prove the check fires. Each of the
  four fails for its own distinct reason, verified individually.

## Verification record

- **All ten Windows executables pass in Debug, Release, and Automation**:
  `ObjectRuntimeTests` (38), `WorldTests` (39), `RenderCoreTests` (9),
  `RendererTests` (5), `JetEngineRuntimeTests` (45 / 35 in Release, where the
  diagnostics-gated tests are compiled out), `HeadlessHostTests` (5),
  `JetEngineTests` (56 / 46 in Release), `ForgeBackendTests` (9),
  `FoundationHostTests` (2), and `SandboxPublicContractCompile`.
- **Re-observed after the 2026-08-22 corrections below**, on a tree rebuilt in
  all three configurations with `0 Error(s)`: `ObjectRuntimeTests` 39,
  `JetEngineRuntimeTests` 49 / 39 in Release, `JetEngineTests` 57 / 47 in
  Release, and every other suite at the counts above. Both
  `Tests/Architecture/verify-*.ps1 -RunFixtureTests` pass, and both Android
  `arm64-v8a` configurations build (`Debug` 9,788,569 bytes, `Release`
  7,593,089). The count changes are the four new cases in
  `ObjectShutdownTests`, one new teardown case in `ObjectRegistrationTests`,
  one new shortest-run case in `SandboxObjectConsumerTests`, and one assertion
  in that file corrected from asserting the defect.
- **Zero expectation changes in any pre-existing suite.** The only edits to
  existing test files are additions: two tests appended to
  `FramePhaseOrderTests.cpp` and a block of static assertions appended to
  `SandboxPublicContractCompile.cpp`.
- Slot reuse is exercised over **128 create-and-release cycles on one slot**,
  retaining every identity issued, with zero incorrect resolutions (SC-001
  asks for at least 100).
- Slot retirement at counter saturation is **executed, not merely documented**:
  a test-visible threshold lets a test place a slot at the maximum and drive the
  ordinary release path over it, then confirms the slot is not returned to the
  free list and a later creation takes a different index.
- The re-entrancy rule is proven two ways: one destructor destroying one other
  object, and a five-deep chain where each destructor destroys the next. Both
  are fully resolved by a **single** flush.
- `DestroyImmediate` with no scope open is rejected, and the rejection is
  observable in every configuration.
- Both architecture scans pass, production and fixture self-test.
- **Android arm64-v8a: Debug and Release both build and link**, producing
  `ObjectRuntimeTests` binaries of 1,316,824 and 1,238,456 bytes. No device leg
  exists for this feature and none is deferred — nothing here depends on
  hardware.

## Two defects the verification caught

Recorded because both were real, and one was invisible on Windows.

1. **`IsA`/`Cast` did not compile under clang.** Both were defined in
   `ClassInfo.h` against a forward-declared `Object`, and `object.GetClass()` is
   a non-dependent expression, so a two-phase-lookup compiler requires `Object`
   complete at the point of definition. MSVC defers the lookup and accepted it;
   the NDK clang build rejected it correctly. Fixed by inverting the header
   edge: `Object.h` now forward-declares `struct ClassInfo` (a reference return
   needs no complete type) and `ClassInfo.h` includes `Object.h`. This is the
   concrete payoff of the sequencing rule that makes Android compilation part of
   completion rather than a follow-up.

2. **Research R2's decision does not compile for a graphics-free project.**
   R2 said a game reaches the table through the `EngineRuntime&` that
   `GameInstanceContext` already carries. But `EngineRuntime.h` takes a
   `GraphicsRHI::RenderSurfaceDesc` **by value**, so it needs
   `IGraphicsDevice.h`, and the `Sandbox` static library deliberately has no
   GraphicsRHI include path — ADR-0009 SC-004 keeps it that way, and
   `verify-foundation-boundary.ps1` enforces it. See *Deviations* item 1 for
   what was done instead.

## Three defects a later review caught (2026-08-22)

Found while reviewing feature `009-input-path`, all three in code this feature
shipped and none a regression from 009. Fixed on branch
`010-object-runtime-shutdown-safe-point`, with a test that failed first for each
of the two that changed behaviour.

1. **The shutdown path closed a World with no safe point open and never flushed
   after it.** `EngineRuntime::BeginShutdown` called
   `WorldContext::CloseCurrentWorld` directly, and so did
   `RollbackFailedInitialize`. The in-frame path does neither of those things
   bare: `WorldTransition` wraps the transition in an `ObjectTable::SafePointScope`
   and `DeferredRelease` flushes. Two consequences:

   - `DestroyImmediate` called from `IGameInstance::OnWorldClosing` — the one use
     ADR-0011 documents for it — succeeded during a world switch and returned
     `false` at shutdown, leaving those objects alive past the World they were
     meant to be released ahead of. The game cannot tell the two calls apart from
     the inside.
   - The **deferred** request the game records in `OnWorldClosing` was never
     applied, because `FlushPendingDestroy` ran only inside `Tick` and no `Tick`
     follows shutdown. Every ordinary shutdown therefore reached `~ObjectTable`
     with `AliveCount() != 0`. Nothing leaked in memory terms — teardown destroys
     what it still holds — but the non-zero count is the condition `ObjectTable.h`
     calls a leak and ADR-0011 treats as the guard that replaces the collector,
     and a guard that trips on every clean run reports nothing.

   **The fix is both a scope and a flush, because neither substitutes for the
   other**: the scope does not apply a deferred request, and the flush does not
   make an immediate destruction legal. Both now live in one private helper,
   `Impl::CloseWorldOutsideTheFrame`, used by `BeginShutdown` and by
   `RollbackFailedInitialize`. `FinalizeShutdown` and `CleanupFailure` reach it
   through `BeginShutdown`, so all four teardown paths are covered.

   **Whether it needed an ADR first, checked against constitution principle
   IV: no.** The safe-point table in ADR-0011 lists *appliers*, and
   `WorldTransition`'s entry is "World creation and destruction". Closing the
   last World applies that same listed thing from a callback rather than a
   phase, so no new kind of safe point is introduced — and the property the
   scope asserts holds more plainly there than in either frame phase, because no
   phase is executing at all. No module is added, no dependency direction
   reversed, no public type or threading rule changed;
   `EngineRuntime::BeginShutdown` keeps its signature and its documented
   meaning. What changes is that ADR-0011's own promise starts to hold. Recorded
   as a correction in ADR-0011's follow-up list, with the same reasoning and an
   explicit invitation to say so if the owner reads it as a decision instead.

   **This feature's own test asserted the defect.** The third case in
   `SandboxObjectConsumerTests` checked that after `BeginShutdown` the count read
   one alive and one pending, and its comment explained why that was the design.
   It was not; it was the bug, written down. That case now asserts zero and zero,
   and a shortest-possible-run case was added beside it — initialize, then
   finalize, with no tick in between. Four cases in a new
   `EngineRuntime/Tests/ObjectShutdownTests.cpp` drive a real session through a
   world switch (the baseline that already worked), a shutdown, a shutdown with
   no tick, and a startup that fails after the game has created objects.

2. **`~ObjectTable` did not notice objects created during teardown.** It
   snapshotted the owned slots before the release loop, so an object whose
   destructor called `Create<T>` took a slot the snapshot did not contain. The
   class documents creation from a destructor as supported — `ReleaseSlot`
   clears the slot *before* running the destructor precisely so the dying
   object's own slot may be reused — so this is reachable, not hypothetical.

   **It was not a lost allocation, and saying so precisely matters.** The slot
   vector is a member, and its own destruction destroys any `Core::Owned` still
   sitting in a slot. What was wrong is *when*: after the teardown body returned
   and after every other member of the table was already gone, which makes any
   table call inside that destructor undefined. The single-level case therefore
   looks harmless and is not observably broken from outside; the chained case is
   what shows it, and is what the new test drives. Teardown now re-scans until
   no owned slot remains. Contract clause C12 records it.

3. **The declaration-order comment in `EngineRuntime.cpp` inverted its own
   rationale.** It described the order correctly — the World and its entities
   first, the table last — and then justified it with a sentence saying the
   reverse order would let an object's destructor call into a World that no
   longer exists. That is what the *chosen* order does. Research R1 confirms the
   order is intended, so the code was right and only the justification was
   backwards, which is the kind of comment that gets a future reader to swap the
   two members. Rewritten to state the actual reason — the table is the service
   and the World and play session are its users, so it must outlive them — and
   the cost that order carries, which is that an object may hold identities but
   never a `World&`.

## Deviations from the planning artifacts

Recorded so a reader knows these were deliberate.

1. **Two free functions, `SessionObjects(EngineRuntime&)` and
   `SessionClasses(EngineRuntime&)`, were added to `IGameInstance.h`
   alongside the member accessors T042 asked for.** They forward to
   `EngineRuntime::Objects()` and `::Classes()` and exist for one reason: a
   game module cannot include `EngineRuntime.h` without acquiring a graphics
   include path. `IGameInstance.h` already forward-declares `EngineRuntime`,
   so a free function taking a reference to it needs nothing more.
   `GameInstanceContext` was deliberately **not** widened — R2 rejected that,
   and it would have changed the shape of a struct every game and several
   existing tests construct.

2. **A second definition-site macro, `JET_OBJECT_IMPL_NO_FACTORY`, exists
   beside `JET_OBJECT_IMPL`.** ADR-0011 names one pair but also requires
   classes whose factory is null — it names `World` as one, and FR-020 requires
   a test for exactly that case. FR-018 asks for one declaration-site marker and
   one definition-site marker per class, which a choice between two
   definition-site macros still satisfies.

3. **`Destroy` and `DestroyImmediate` reject an identity naming a registered
   slot.** The data model's slot state machine shows only an `Unregister` edge
   out of the registered state, and the table destroying an instance it does not
   own would be a use-after-free waiting to happen. Stated in the header, the
   README, and pinned by a test.

4. **`DestroyImmediate` outside a safe point returns `false` rather than
   asserting.** FR-011 asks for misuse to be "detectable in a debug build", and
   `BuildConfig.h` says to keep correctness checks in normal code. An aborting
   assertion would have made the rule untestable — the test that keeps C5 from
   being decorative has to observe the refusal, not die on it. Returning `false`
   makes the rule hold and stay observable in Debug, Release, and Automation
   alike.

5. **The `SafePointScope` in `DeferredRelease` spans the whole phase, not only
   the object flush.** T035 said "inside a `SafePointScope`"; contract C5 names
   the *phase* as the safe point. Spanning the phase satisfies both and matches
   what C5 promises a future world-closing path.

6. **`~ObjectTable` and `ClassRegistry` landed one phase earlier than their
   tasks.** A table cannot be constructed without a destructor definition
   (Phase 3 needed it, T033 is Phase 4), and the `Impl` member T034 requires
   cannot be declared without `ClassRegistry` (T040 is Phase 5). Both are
   covered by the tests their own tasks specify.

7. **`Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` gained
   `ObjectRuntime` in its hard-coded static-library list.** No task named this
   file, but that list — not the manifest — decides which static libraries reach
   the CMake graph, so without the edit the Android link could not resolve the
   target. This is generator wiring for a new module, not a policy change.

## Known limit: cross-table identities

**FR-005 is satisfied to the extent the mandated handle layout allows, and no
further.** ADR-0011 fixes `ObjectId` at `{index, generation}` and the data model
states the reason: a session holds exactly one table, so its slot indices are
already unambiguous. The consequence is that a table rejects a foreign identity
whenever it has no live occupancy under that same `{index, generation}` — which
is every case reachable in a session — but two tables that happen to hold the
same slot at the same occupancy would each answer for their own object.

Two tables exist together only inside a test. Closing the gap absolutely would
mean widening the handle with a table tag, which is an ADR-0011 decision rather
than an implementation choice, so it was not taken. The limit is stated in
`ObjectId.h`, and the cross-table tests assert the guarantee that actually
holds instead of one that does not. If a second table ever appears in a session,
this reopens.

## Notes for the next reader

- **The flush's index walk is load-bearing and looks like a mistake.**
  `for (std::size_t position = 0; position < pendingDestroy_.size(); ++position)`
  re-reads the length every iteration on purpose: a destructor appending to the
  queue must be serviced by the walk that is already running. A range-for reads
  as tidier and would leave a destructor-issued request for the next frame,
  which is precisely the hazard the step-1-before-step-2 ordering exists to
  remove. Two tests fail if it is "cleaned up".
- **`ReleaseSlot` releases the slot completely *before* running the
  destructor.** The dying instance is moved out, the slot is marked dead, the
  generation is advanced, and the index is returned to the free list — and only
  then does `dying.reset()` run the destructor. That order is what makes a
  destructor that resolves its own identity get null, and one that creates an
  object safely reuse its own slot under a new generation.
- **Creation order is tracked by a per-slot sequence, not by slot index.** Once
  the free list starts recycling, index order and creation order diverge, and
  teardown promises reverse *creation* order.
- **Quickstart path drift**: `quickstart.md` names `Build\TestRun\*.exe`. The
  generated solution writes to `Binaries\Win64\<Configuration>\`, and three test
  targets are renamed there by the generator's Device Guard mapping
  (`JetEngineTests` → `JetEngineSandboxTests`, `JetEngineRuntimeTests` →
  `JetEngineSandboxRuntimeTests`, `ForgeBackendTests` →
  `JetEngineSandboxForgeBackendTests`). `Build\TestRun\` holds two stale
  binaries and predates this feature. Every quickstart expectation was
  confirmed against the real output location.
- **ADR-0011's follow-up list now ticks one item this feature deliberately did
  not do in full.** The build-manifest item also asked for `ObjectRuntime` on
  the `World` target's includes and references, and the module-map item asked
  for it on the `World` row's allowed dependencies. Both are stage 3: `World`
  does not depend on `ObjectRuntime` yet, and 008 changed no file under
  `Engine/Source/Runtime/World/`. `EngineRuntime` got the dependency instead,
  which is the edge that actually exists, and both follow-up entries say so.

## Documentation, done with the repository owner's approval

T057–T061 edit accepted-ADR and `Docs/Architecture/` files, which this
implementation was instructed not to touch unattended. The repository owner
approved all five on 2026-08-21 and they are complete:

| Item | Task | File |
|---|---|---|
| L2 `ObjectRuntime` row added; `ObjectRuntime` added to the `EngineRuntime` row's allowed dependencies | T057 | `Docs/Architecture/02-module-map.md` |
| The "L2 — intentionally empty" row replaced in the diagram, the product-area table, and the placement table; the *Deliberate gaps* entry rewritten and still stating there is no garbage collector, plus two new gaps: no entity is an `Object`, and `World` is not one yet | T058 | `Docs/Architecture/09-runtime-layers.md` |
| Hard rules 18–20: the L2 edge and what enforces it, no entity may become an `Object`, and no new ownership mechanism. The `shared_ptr` ban and the "no hidden globals, no GC" sentence stand unweakened | T059 | `Docs/Architecture/03-dependency-rules.md` |
| New *The two safe points* section: both phases, the pinned three-step `DeferredRelease` order, and why the L2 table learns of a safe point only through a scope L4 opens. The *Deferred, but seated* object-model row updated | T060 | `Docs/Architecture/08-core-lifecycle-design.md` |
| Five follow-up items ticked with what implemented them; the stage 3 item left explicitly open | T061 | `Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md` |

## Open

**ADR-0011 stage 3**, and nothing else from this feature. The three defects above
are closed, not open. `World` becoming an
`Object`, the widened 16-byte `EntityId`, the `dirty` flag move that keeps
`EntitySlot` at 144 bytes, the deletion of `WorldId.h`, and the migration of
`GameWorldId()` and the launcher diagnostics all wait for a consumer that
references a World *through* the object system. ADR-0011's follow-up list keeps
that item open, and its reasoning — that even L6 does not need the World's
`ObjectId`, because an Actor's lifetime is bound to its World — is unchanged by
anything shipped here.
