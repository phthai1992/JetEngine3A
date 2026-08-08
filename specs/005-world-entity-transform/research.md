# Research: World Entity and Transform Storage

**Feature**: 005-world-entity-transform | **Date**: 2026-08-08

No `NEEDS CLARIFICATION` markers existed in the Technical Context; the
research below records the concrete design decisions the spec and ADR-0008
leave to implementation, each with rationale and rejected alternatives.

## R1. `EntityId` representation

**Decision**: A struct of three `std::uint32_t` fields — `world`, `index`,
and `generation` (12 bytes). `world` is the low 32 bits of the issuing
World's `WorldId`. Default construction yields `{0, 0, 0}`, the single
invalid value; alive entities carry `world >= 1` and `generation >= 1`.
Equality compares all three. No arithmetic, no ordering, no implicit
conversion. A slot's generation is initialized to 1 when the slot is first
appended and incremented **only** at release — never by `CreateEntity`
(see R5).

**Rationale**: FR-003 and the spec's cross-world edge case require that an
identity from another World report not-alive. Slot index and generation
cannot deliver that: every World numbers slots from 0 and generations from
1, so `{index: 0, generation: 1}` would be alive in *both* Worlds — and the
scenario is not hypothetical, it is exactly what happens when a game retains
an identity across the level transition that feature 004 exists to provide.
The world tag closes it for 4 bytes. `WorldId` is process-wide monotonic and
never reused (`WorldContext::NextProcessWorldId`), so its low 32 bits
separate worlds until 2^32 opens in one process. Visible fields debug better
than a packed integer; 32-bit index/generation give 4 billion slots and
4 billion reuses per slot.

One sharp edge is closed by precondition rather than by runtime handling: a
World whose tag derives to zero would stamp `world = 0` into every identity,
making them all read as *invalid* instead of making operations reject —
silent and hard to diagnose. The constructor asserts a non-zero tag.
Production can never hit it (`WorldContext` issues ids from 1), so this
guards hand-constructed Worlds in tests.

**Alternatives considered**: two fields only (fails FR-003 — this was the
original design, corrected during analysis); full 64-bit `WorldId` in the
handle (16 bytes for headroom the truncation already covers); drawing
generations from a process-wide counter to make them globally unique (keeps
8 bytes but caps *total* entity occupancies per process at 4 billion instead
of per slot — reachable under heavy churn, and it hides the world identity
the contract wants to state explicitly); downgrading FR-003 to
"cross-world is undefined caller error" (surrenders precisely the
checked-failure property ADR-0008 chose handles for); pointer identity
(rejected by ADR-0008 — unsafe without a GC).

## R2. Entity storage layout (private to `World`)

**Decision**: One `std::vector` of slot records plus a free-list of
recyclable indices, and a `worldTag_` computed once at construction. A slot
holds: current `generation`, an alive flag, a pending-destroy flag, and the
transform record (local `Math::Transform`, cached world `Math::Mat4`, parent
`EntityId`, dirty flag). `IsAlive` is: world tag matches, index in range,
slot alive, generations equal.

**Rationale**: O(1) create/destroy/lookup, contiguous iteration for
`UpdateTransforms`, and the smallest implementation that satisfies every FR.
The layout is invisible behind the handle contract (FR-012), so migrating to
split arrays (SoA) or an ECS later is a private refactor, exactly as ADR-0008
intends.

**Alternatives considered**: `std::unordered_map<EntityId, ...>` (poor
locality, allocation per node, nothing simpler); separate SoA arrays now
(premature — no measured consumer, violates the roadmap's
no-generic-system-before-two-consumers rule in spirit); reusing the
`std::unordered_set<uint64_t>` token queue shape (does not carry per-entity
state).

## R3. Hierarchy representation and child discovery

**Decision**: Parent pointer only — each slot stores its parent `EntityId`;
no child lists. Cycle detection at `SetParent` walks the proposed parent's
ancestor chain (O(depth)). Child-dependent operations (detach-on-destroy,
dirty propagation to descendants) discover children by scanning alive slots.

**Rationale**: One field means no sibling-link bookkeeping to corrupt and
nothing extra to keep consistent at destruction time. At the feature's scale
(hundreds to low thousands of entities) an O(n) scan at the release safe
point and inside `UpdateTransforms` is well inside budget, and both scans are
contiguous-memory walks over the slot vector.

**Alternatives considered**: intrusive first-child/next-sibling links (faster
child enumeration but three more fields whose invariants must survive
deferred destruction and reparenting — complexity without a present
consumer); sorted-by-depth entity list (an optimization with no measured
need). **Revisit condition**: profiling shows hierarchy scans dominating a
frame, or entity counts grow orders of magnitude — then introduce child links
behind the unchanged public contract.

## R4. `UpdateTransforms` algorithm

**Decision**: Two logical passes over the slot vector. Pass 1 resolves each
alive entity's *effective* dirtiness (own dirty flag OR any ancestor
effectively dirty), memoized per entity within the call. Pass 2 recomputes
world matrices for effectively dirty entities in dependency order by
recursively ensuring the parent's world matrix is current before composing
`parent.world * ToWorldMatrix(child.local)`; roots use their local placement
alone. All dirty flags clear at the end of the call.

**Rationale**: Correct for arbitrary (acyclic — enforced at assignment)
parent graphs without maintaining a sorted traversal order, recomputes only
dirty subtrees (satisfying US3 scenario 4), and is straightforward to test
deterministically. Memoization bounds the work to O(alive entities) per call.

**Alternatives considered**: strict topological sort per call (extra sort for
no correctness gain); recompute-everything-every-call (simplest but fails the
"untouched entities are not recomputed" acceptance scenario and throws away
the dirty-flag contract ADR-0008 specifies); incremental update at
`SetLocalTransform` time (world matrices would be observable mid-frame in
inconsistent states; batch update at a named point is the engine's existing
safe-point idiom).

## R5. Deferred destruction pipeline and `ReleaseToken` removal

**Decision**: `DestroyEntity(id)` validates liveness, marks the slot
pending-destroy, and records the index in a pending list. The existing
`World::FlushPendingRelease()` (already called by
`WorldContext::FlushCurrentWorldRelease()` in the `DeferredRelease` phase)
applies them: for each pending slot — detach every surviving child to root
(keeping its local placement, marking it dirty), clear the slot, increment
its generation, push the index onto the free-list. The `ReleaseToken` /
`RequestRelease` / `WasReleased` / `PendingReleaseCount` API and its two
`unordered_set` members are deleted. A pending-destroy entity still reports
`IsAlive() == true` until the flush (per FR-004's observability requirement)
but a second `DestroyEntity` on it is a safe no-op (FR-005).

**Rationale**: Reuses the exact safe-point plumbing 004 built —
`WorldContext` and the frame-phase order need no changes — and satisfies
ADR-0008's follow-up ("remove the synthetic seam in the same feature").
Incrementing generation at flush time (not request time) keeps the identity
valid exactly as long as the entity is observable.

**Alternatives considered**: keeping `ReleaseToken` alongside entities
(two producers, one synthetic — ADR-0008 explicitly orders its removal);
immediate destruction with a deferred-free memory trick (violates FR-004 and
the phase contract); generation increment at request time (would make a
pending entity unreachable while its state still exists, contradicting
"alive until the safe point").

## R6. TRS composition helper — location and shape

**Decision**: A free function in the `World` public contract
(`EntityTransform.h`): `Math::Mat4 ToWorldMatrix(const Math::Transform&)`,
composing translation × rotation × scale exactly as the pinned convention
tests (`ForgeMathConventionTests`, roadmap 003.05) established, using only
the eight approved `JetEngine::Math` aliases. The local placement exchanged
through the public API is `Math::Transform` (the ADR-0006
`::AffineTransform` alias), always explicitly initialized.

**Rationale**: Constitution Principle II fixes `Core/Public/Math.h` to
aliases only, and Principle III forbids growing `Core` — so the helper cannot
live in the gateway. `World` is its only consumer this sequence (roadmap
003.11: "Do not introduce a general-purpose JetEngine math library"), and a
public placement lets `SceneFramework` reuse it next sequence without a new
home. Convention coverage (roadmap: "covered by the convention tests from
003.05") lands as mirrored cases in `WorldTests`, asserting the same pinned
expectations as `ForgeMathConventionTests`. Those cases must *run* on
Android too — see R11.

**Alternatives considered**: adding it to `Core/Public/Math.h` (constitution
violation); a new `MathUtil` module (a general math library the roadmap
explicitly forbids); private-only helper (would force the convention tests to
duplicate the composition instead of testing the shipped function).

## R7. Phase gating of entity operations

**Decision**: `CreateEntity` succeeds in `WorldPhase::Created` (population
during `OnWorldOpening`) and `Playing`; it fails with a named
`RuntimeResult`-style rejection in `EndingPlay`/`Destroyed` (giving the
existing "no new objects while ending play" rule its first enforcement
point). `DestroyEntity`, transform reads/writes, and parent assignment are
accepted for alive entities in `Created`, `Playing`, and `EndingPlay`;
requests still pending when the World is destroyed are subsumed by World
teardown, which releases every remaining entity unconditionally (FR-009).

**Rationale**: Population-before-BeginPlay is the documented lifecycle
(`OnWorldOpening` runs in phase `Created`), so creation must work there.
Accepting destruction requests during `EndingPlay` keeps `OnWorldClosing`
implementations trivially safe — anything they request is either applied at
the final flush or subsumed by teardown, both deterministic.

**Alternatives considered**: rejecting destruction during `EndingPlay`
(forces every game's closing callback to branch on phase for no safety
gain); allowing creation during `EndingPlay` (contradicts the accepted
lifecycle design's "no new objects" rule).

## R8. Failure reporting shape for entity operations

**Decision**: Follow the roadmap sketch (003.07/003.08): value-returning
narrow operations — `EntityId CreateEntity()` (invalid id on rejection),
`bool DestroyEntity/SetLocalTransform/SetParent/ClearParent(...)`,
`bool GetLocalTransform/GetWorldMatrix(EntityId, out&) const` — with
diagnostics recorded through the existing `DiagnosticRecorder` channel when a
rejection carries information worth surfacing (e.g., create-while-ending-play).
Rejections mutate nothing (FR-011, FR-014).

**Rationale**: These are per-frame hot-path operations, not lifecycle stage
transitions; the heavier `Core::RuntimeResult` (code + stage + message) is
the engine's idiom for stage failures, and the roadmap's accepted sketch
already pins the lightweight shape. Boolean + invalid-id results are
trivially assertable in `JET_TEST`.

**Alternatives considered**: `Core::RuntimeResult` everywhere (allocation
and verbosity on hot paths; contradicts the roadmap sketch the ADR adopted);
exceptions (not an engine idiom; nothing else throws).

## R9. Surface-recreation validation approach (US4 / 003.14)

**Decision**: Three layers, reusing existing harnesses. (1) Headless: extend
the existing surface-lifecycle/headless session tests to create an entity
with a non-identity transform, drive surface unload/reload through the
public runtime API, and assert identity/liveness/transform survival — this is
the primary, GPU-free proof. (2) Windows integration:
`render-surface-reload.ps1` — the Sandbox game instance creates one marker
entity with a known non-identity transform in `OnWorldOpening`; the existing
lifecycle trace gains entity-survival markers the script asserts across the
reload. (3) Android device: `android-surface-resume.ps1` asserts the same
markers across a real surface teardown/recreate. Final-shutdown assertions
extend the same runs.

**Rationale**: Mirrors exactly how 004 validated `WorldId` survival, so the
scripts extend rather than fork; the headless layer keeps the guarantee
continuously verified without hardware, per the constitution's
lowest-effective-coverage rule.

**Alternatives considered**: device-only validation (leaves the guarantee
untested in CI-like runs); a new dedicated integration script (duplicates
the existing reload driver for no coverage gain).

## R11. Running the entity and transform suite on Android

**Decision**: Add a second Android native executable,
`JetEngineWorldTests`, to `Scripts/Build/Android/JetEngineAndroidBuild.psd1`
(the same six sources as the Windows `WorldTests` target: `TestMain.cpp`,
`WorldLifetimeTests.cpp`, and the four new entity test files; references:
`JetEngineCore` and `World`), and generalize
`GenerateJetEngineAndroidProject.ps1` so `NativeExecutable` entries are
emitted from a loop instead of the hand-written `JetEngineCoreMathTests`
block. The existing "must link only `JetEngineCore`" guard becomes a
per-target allowed-reference check so `JetEngineCoreMathTests` keeps its
deliberately narrow boundary while `JetEngineWorldTests` may also link
`World`. A device run script mirrors `Tests/Integration/android-core-math.ps1`.

**Rationale**: FR-013 and SC-002 promise equivalent results on *both*
platforms, and roadmap 003.05 set the precedent explicitly ("Done when the
same conventions pass on Windows/SSE and Android/NEON"). `ToWorldMatrix` and
the hierarchy composition are new math on top of SIMD types whose layout and
operation order differ between SSE and NEON — the exact class of defect that
precedent exists to catch. Today Android has exactly one test executable and
the generator hard-codes it, so without this the promise is only compiled,
never measured.

**Alternatives considered**: adding the World tests to
`JetEngineCoreMathTests` (would force that target to link `World`, dissolving
a deliberate boundary check the generator asserts); declaring parity
"transitive" because the helper composes operations the math suite already
covers on NEON (an argument, not a measurement — and composition order is
precisely what could differ); downgrading SC-002 to Windows-only (loses a
guarantee the roadmap explicitly required, in the one sequence that
introduces new math).

## R10. Gameplay-vocabulary boundary scan

**Decision**: Add `Tests/Architecture/verify-world-vocabulary.ps1`: fails if
any identifier/type/comment-visible API in `Engine/Source/Runtime/World`
introduces the reserved gameplay vocabulary (actor, pawn, controller, game
mode, camera) per ADR-0007/0008, wired into the same architecture-validation
entry points as the existing `verify-foundation-boundary.ps1`.

**Rationale**: Both accepted ADRs describe this enforcement as existing
validation, but no script in `Tests/Architecture/` actually checks it today
(verified by search on 2026-08-08). This feature makes the World contract
grow for the first time, which is precisely when the ban needs teeth; adding
the scan closes the gap between the ADRs' validation claims and reality.

**Alternatives considered**: relying on review (the ADR text explicitly
demands mechanical enforcement); deferring to the Framework feature (the
vocabulary rule protects *this* module's growth, so it must exist before the
growth merges).
