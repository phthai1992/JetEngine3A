# Quickstart: Object Runtime Core

**Feature**: 008-object-runtime-core

How to validate this feature end to end. Type details live in
[data-model.md](data-model.md) and
[contracts/](contracts/object-runtime-contract.md); this is the run guide.

**Every step needs no GPU.** This feature has no device leg at all — the only
platform-specific requirement is that it compiles for Android arm64.

## Prerequisites

- Windows 10+ with the pinned MSVC toolset, for steps 1–6.
- For step 7: the opt-in prerequisites under `Scripts/Build/Android/`. Native
  compilation only — no device is needed, because nothing in this feature
  touches a device.

## 1. Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Build\Windows\GenerateJetEngineSolution.ps1
```

Two new targets must appear: the `ObjectRuntime` static library and the
`ObjectRuntimeTests` application. Build Debug, Release, and Automation.

If `ObjectRuntimeTests` is missing, the manifest edit was incomplete — the
generated solution is regenerated from the authored manifest and is never edited
directly.

## 2. Identity — `ObjectIdTests`

```powershell
Build\TestRun\ObjectRuntimeTests.exe
```

Expect, for US1 / FR-001 through FR-005:

- A default-constructed identity is invalid, and resolving it yields null.
- Two identities from different slots differ; two identities for different
  occupancies of the *same* slot differ.
- An identity issued by one table resolves to null against a second, independent
  table — the check that proves identities do not cross tables.
- A rejected resolution reads nothing: the test drives an out-of-range index and
  a released slot and asserts nothing is observed or mutated.

## 3. Owned lifetime — `ObjectLifetimeTests`

Expect, for US1 / US2 and FR-006, FR-008, FR-009, FR-012, FR-013:

- Create, resolve, and get back the same object.
- **Destruction is a request**: after `Destroy`, the object is still resolvable
  and still counted alive; only after the flush is it gone.
- A second `Destroy` for the same object reports success, does not queue it
  twice, and does not double-destroy — asserted by a destructor counter.
- `Destroy` of an invalid, stale, or foreign identity reports failure and changes
  no count.
- **Slot reuse**: destroy, flush, create again, and confirm the new object took
  the same index while the old identity is rejected. This is the decisive test —
  it fails if creation ever advances the generation, or if release ever does not.
- **Reentrancy**: an object whose destructor destroys a second object leaves both
  gone after a single flush (research R4).
- **The leak guard**: after everything created is destroyed and flushed,
  `AliveCount()` is zero.

## 4. Registered mode and immediate destruction — `ObjectRegistrationTests`

Expect, for US2 and FR-007, FR-010, FR-011, FR-014:

- A stack-allocated object registers, resolves, and reports its class.
- `Unregister` takes effect **at once** — the identity is rejected on the very
  next resolution, with no flush in between, unlike an owned `Destroy`.
- Registering the same instance twice returns the invalid identity.
- `DestroyImmediate` with a `SafePointScope` open destroys at once.
- **`DestroyImmediate` with no scope open is rejected** in a debug build. This is
  the test that keeps C5 from becoming decorative.
- Tearing down a table with live owned objects destroys them in reverse creation
  order and leaves the outstanding count observable.

## 5. Class identity and construction by name — `ClassIdentityTests`, `ClassRegistryTests`

Expect, for US3 / US4 and FR-015 through FR-021:

- A three-level hierarchy plus one unrelated branch. Each object answers `IsA`
  correctly for its own class, its parent, and its grandparent, and answers no
  for a derived class and for the sibling branch.
- `Cast` to an unrelated class yields null — never a non-null pointer to a
  wrongly-typed object.
- Every class reports its registered name.
- A registered name constructs an instance whose `GetClass()` is that exact
  class.
- **An unregistered name returns the invalid identity** and creates nothing.
- **A class whose factory is null cannot be constructed by name**, and fails the
  same way an unknown name does.
- Two independently constructed registries hold different class sets at the same
  time — the property that self-registration would have destroyed (research R6).

## 6. Session wiring and the consumer — headless

```powershell
Build\TestRun\JetEngineRuntimeTests.exe
Build\TestRun\HeadlessHostTests.exe
Build\TestRun\JetEngineTests.exe
```

Expect, for US2 / US3 / US5 and FR-012, FR-026, FR-028:

- **The pinned release order**: `FramePhaseOrderTests` observes the object flush,
  then the World release flush, then the transform settle — in that order, every
  frame.
- An object destroyed in the flush, whose destructor requests entity destruction,
  has that entity released in the **same** frame.
- The Sandbox consumer constructs its object from a type name on world open,
  releases it on world close, and the project test asserts `AliveCount()` is zero
  after the flush.
- Every pre-existing suite passes with no change to its expectations (US5).

## 7. Boundaries — the architecture scans

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-foundation-boundary.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-world-vocabulary.ps1 -RunFixtureTests
```

Expect, for US5 and FR-022 through FR-025:

- `ObjectRuntime` declares an edge to `Core` and to nothing above it, in **both**
  authored manifests.
- No gameplay vocabulary appears anywhere in the module. The fixture self-test
  must prove the new root is genuinely visited — if the fixture layout was not
  extended alongside `$moduleRoots`, this passes vacuously, which is the failure
  mode research R7 exists to prevent.
- The public-contract compile guard confirms no foundation type and no
  `std::shared_ptr` in the module's public headers.

## 8. Android arm64 — native compilation only

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Build\Android\BuildJetEngineAndroid.ps1
```

Expect `ObjectRuntime` and `ObjectRuntimeTests` to compile for arm64-v8a. No
device run is required and none is deferred: unlike features 006 and 007, this
feature has no hardware-dependent behaviour, so there is no leg that ARM64
silicon would unblock.

## Done when

Every step above passes, `AliveCount()` returns to zero in both the unit tests
and the project test, `DestroyImmediate` is rejected outside a safe point, and no
file under `Engine/Source/Runtime/World` has changed.
