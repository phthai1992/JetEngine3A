# Implementation Plan: Object Runtime Core

**Branch**: `008-object-runtime-core` | **Date**: 2026-08-20 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/008-object-runtime-core/spec.md`

## Summary

Implement stages 1 and 2 of accepted
[ADR-0011](../../Docs/Architecture/Decisions/0011-object-runtime-and-owned-object-model.md):
add `Engine/Source/Runtime/ObjectRuntime` at **L2**, the tier
[09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md) reserved and
left empty, giving the engine typed objects with safe references, explicit
ownership, and construction from a type name.

The module owns five public types and nothing else: `ObjectId`, a
generation-checked value handle with the same observation-only semantics
`EntityId` has; `Object`, a non-copyable base with a virtual destructor; `ClassInfo`
with the `JET_OBJECT_BODY`/`JET_OBJECT_IMPL` macro pair, `Cast<T>`, and `IsA<T>`;
`ClassRegistry`, an explicitly populated name-to-class map; and `ObjectTable`, the
owner and resolver. There is no strong pointer, no weak pointer, no reference
collector, and no garbage collector — every reference between objects is an
`ObjectId` validated on use, exactly as ADR-0011 decided.

`EngineRuntime` (L4) owns one table and one registry per session and flushes the
table as **step 1** of `DeferredRelease`, ahead of the World release flush and the
transform settle, so an object destroyed there releases its entity in the same
frame. `Projects/Sandbox` (L7) is the required consumer: it declares one object
type, constructs it by name as configuration would name it, releases it, and a
project test asserts the table reports nothing alive afterwards.

Three design questions the ADR left to implementation are resolved in
[research.md](research.md) and are the parts of this plan most worth reviewing:
the table cannot see the frame phase from L2, so the safe-point rule is enforced
by a scoped marker the caller opens (R3); the flush walks by index so a
destructor-issued request is serviced in the same flush, terminating because the
live set strictly shrinks (R4); and a saturated occupancy counter retires its slot
rather than wrapping, making identity revalidation impossible by construction
(R5).

**Stage 3 of ADR-0011 is not in this feature.** `World` does not become an
`Object`, `EntityId` does not widen, and `WorldId` is not deleted — ADR-0011's
follow-up work gates that on having a real consumer, and this feature does not
provide one. Nothing under `Engine/Source/Runtime/World` changes.

## Technical Context

**Language/Version**: C++17 (MSVC v142 on Windows; NDK clang, arm64-v8a on Android — both authored build generators)

**Primary Dependencies**: `Core` only, and only for `Core::Owned` and `Core::RuntimeResult` from `RuntimeResult.h`. **No foundation math capability** is granted to this module or its tests (research R8), so it physically cannot include a Forge header. No new third-party dependency.

**Storage**: one slot vector plus a free list per table, held in memory for the session. Nothing is serialized, and nothing reaches the GPU.

**Testing**: `JET_TEST`/`JET_CHECK` from `Engine/Tests/TestFramework.h`; a new `ObjectRuntimeTests` application target; extensions to `EngineRuntime/Tests/FramePhaseOrderTests.cpp` for the pinned release order; a new project test in `Projects/Sandbox/Source/Sandbox/Tests/` for the consumer; the two architecture scans in `Tests/Architecture/`.

**Target Platform**: Windows 10+ and Android arm64. Behaviour is identical on both; there is no platform-specific code in this feature. Android arm64 native compilation is required for completion, per `07-implementation-sequencing.md`.

**Project Type**: one new native engine runtime static library plus one new test application inside the authored, generated build graph. Both authored manifests change.

**Performance Goals**: no new per-frame work when nothing is destroyed — the flush is a length check on an empty queue. Resolution is a bounds check, an alive check, and a counter comparison, with no allocation. Object creation allocates once.

**Constraints**: single-threaded frame thread; the table is not thread-safe and its contract says so. No hidden global: the table and registry are owned by the engine session and passed explicitly, and a test constructs its own (Constitution VI). No public type in the module exposes a foundation type or a shared-ownership smart pointer. Immediate destruction is valid only inside an open safe-point marker. Nothing in `World` changes.

**Scale/Scope**: one new module with five public headers and three private sources; one public accessor added to `EngineRuntime`; one line and one diagnostic marker added to the deferred-release phase; one object type and one test added to `Sandbox`; two authored manifests extended; two architecture scanners extended to cover the new module.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Check | Status |
|---|---|---|
| I — Dependencies flow toward the Engine | Every new edge points downward: `ObjectRuntime` (L2) → `Core` (L1); `EngineRuntime` (L4) → `ObjectRuntime`; `Sandbox` (L7) → `ObjectRuntime`. `ObjectRuntime` declares no edge to any module above it, and research R7 identified the two scanner edits that make that checkable rather than promised. | **Pass** |
| II — The Forge is contained | Stronger than "no violation": the module is authored **without** the foundation math capability (R8), so no Forge include root reaches its command line. No new Forge include site anywhere. | **Pass** |
| III — Core remains foundational | `Core` is unchanged. `ObjectRuntime` consumes `Core::Owned` and `Core::RuntimeResult` and adds nothing to `Core`. | **Pass** |
| IV — Cross-module architecture requires an ADR | ADR-0011 accepted 2026-08-20 authorizes the module, the layer, the memory model, and the release-phase change. This plan implements stages 1 and 2 without deviation, and explicitly excludes stage 3, which ADR-0011 gates on a consumer. | **Pass** |
| V — Public contracts state ownership and lifetime | The feature *is* an ownership and lifetime contract. Owned versus registered, deferred versus immediate destruction, the safe-point rule, the borrow terms of a resolved pointer, and the "an object may not use its own identity in its constructor" rule are all stated in [contracts/object-runtime-contract.md](contracts/object-runtime-contract.md) and each is pinned by a test. | **Pass** |
| VI — Proportional verification | Every functional requirement maps to a named headless test; the pinned phase order extends the existing harness; the consumer is verified by a project test; the two scanners cover the boundary. Android native compilation gates completion. | **Pass** |
| VII — Generated output is never source | Only authored manifests change; generated solutions and Gradle projects regenerate from them untouched. No generated file is edited. | **Pass** |

**Result**: no violations, so *Complexity Tracking* is omitted.

**Post-design re-check (after Phase 1)**: unchanged. The design added the
safe-point marker (R3), which strengthens principle V rather than straining any
gate, and added no dependency edge beyond the three listed under principle I.

## Project Structure

### Documentation (this feature)

```text
specs/008-object-runtime-core/
├── plan.md              # This file
├── research.md          # Phase 0 — ten findings, all resolved from repository source
├── data-model.md        # Phase 1
├── quickstart.md        # Phase 1
├── contracts/
│   └── object-runtime-contract.md
├── checklists/
│   └── requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks — not created here)
```

### Source Code (repository root)

```text
Engine/Source/Runtime/ObjectRuntime/          # NEW MODULE — layer L2
├── Public/
│   ├── ObjectId.h                            # value handle: index + generation
│   ├── Object.h                              # base class, virtual dtor, non-copyable
│   ├── ClassInfo.h                           # ClassInfo, JET_OBJECT_BODY/IMPL, Cast, IsA
│   ├── ClassRegistry.h                       # explicit name -> class map
│   └── ObjectTable.h                         # owner, resolver, safe-point marker
├── Private/
│   ├── Object.cpp
│   ├── ClassRegistry.cpp
│   └── ObjectTable.cpp
├── Tests/
│   ├── ObjectIdTests.cpp                     # US1: identity semantics
│   ├── ObjectLifetimeTests.cpp               # US1/US2: create, destroy, flush, reuse
│   ├── ObjectRegistrationTests.cpp           # US2: registered mode, unregister, immediate
│   ├── ClassIdentityTests.cpp                # US4: hierarchy, Cast, IsA
│   └── ClassRegistryTests.cpp                # US3: construct by name, rejections
└── README.md                                 # ownership, dependencies, lifetime, invariants

Engine/Source/Runtime/EngineRuntime/
├── Public/EngineRuntime.h                    # + one accessor returning ObjectTable&
├── Private/EngineRuntime.cpp                 # + table and registry members (declared
│                                             #   before worldContext_); + flush as step 1
│                                             #   of DeferredRelease with its own marker;
│                                             #   + safe-point marker around the phase
└── Tests/FramePhaseOrderTests.cpp            # + pinned three-step release order

Projects/Sandbox/Source/Sandbox/
├── Public/SandboxGameInstance.h              # + the demonstrated object type
├── Private/SandboxGameInstance.cpp           # + construct by name on open, release on close
└── Tests/SandboxObjectConsumerTests.cpp      # NEW: live count returns to zero

Scripts/Build/
├── Windows/JetEngineBuild.psd1               # + ObjectRuntime, + ObjectRuntimeTests, and
└── Android/JetEngineAndroidBuild.psd1        #   consumer edges on JetEngineRuntime,
                                              #   Sandbox, JetEngineSandbox, JetEngineTests,
                                              #   JetEngineRuntimeTests, HeadlessHostTests,
                                              #   SandboxPublicContractCompile. Reference
                                              #   lists are explicit and flat: no target
                                              #   links ObjectRuntime transitively.

Tests/Architecture/
├── verify-world-vocabulary.ps1               # + ObjectRuntime in $moduleRoots (+ fixture)
└── verify-foundation-boundary.ps1            # + ObjectRuntime forbidden-edge check
```

**Structure Decision**: the module follows the flat `Public`/`Private`/`Tests`
shape that `World` uses, not the `Public/Jet/<Module>` shape that `Core` and
`EngineRuntime` carry, because `World` is the closest neighbour in both layer and
purpose and its headers are included unprefixed by every consumer. Every public
header is includable on its own; `ObjectTable.h` is the only one that pulls in
another (`ObjectId.h`).

## Implementation Sequence

Ordered so that each step leaves Windows buildable, per
`07-implementation-sequencing.md`. `/speckit-tasks` expands these into tasks.

1. **Module skeleton and identity** — `ObjectId.h`, `Object.h`, empty
   `ObjectTable`, both manifests including **every consumer edge**, `README.md`,
   and both scanner edits **with both fixture sets**. Ends with the module
   compiling and the scans passing on an almost-empty module, which is what
   proves the boundary edits work before there is anything to hide behind. The
   consumer edges land here rather than later because reference lists in these
   manifests are explicit and flat — step 6 cannot link without them.
2. **Table: owned mode** — create, resolve, request destruction, flush, slot
   reuse with counter advance, slot retirement at saturation, live count.
   Satisfies US1 and the deferred half of US2.
3. **Table: registered mode and immediate destruction** — register, unregister,
   the safe-point marker, `DestroyImmediate`, double-registration rejection,
   teardown behaviour. Completes US2.
4. **Class identity** — `ClassInfo`, the macro pair, `Cast`, `IsA`. Satisfies US4.
5. **Class registry and construction by name** — registry, factory, rejections.
   Satisfies US3.
6. **Engine session wiring** — table and registry members, the public accessor,
   the flush as step 1 of `DeferredRelease` with its diagnostic marker, the
   safe-point marker around the phase, and the extended phase-order test.
7. **The consumer** — the Sandbox object type, construction by name on world
   open, release on world close, and the project test asserting a zero live
   count. This is what stops the tier landing bare.
8. **Android arm64 native compilation** of the module and its tests, closing the
   sequence.

Steps 2 and 3 both touch `ObjectTable`; they are separate because registered mode
and the safe-point rule are independently reviewable and each has its own failure
mode. Steps 4 and 5 are separable for the same reason, and step 5 depends on 4.

## Risks

| Risk | Why it matters | Mitigation in this plan |
|---|---|---|
| The safe-point marker is opened too widely, making `DestroyImmediate` legal everywhere | The rule would become decorative, and the one operation that can dangle would be unguarded | L4 opens it in exactly two places, both named in the contract; a test asserts `DestroyImmediate` is rejected with no marker open |
| A destructor requests destruction and corrupts the queue being walked | Silent memory corruption at the safe point, the worst failure class this feature can produce | R4 fixes the walk to be index-based with a re-read length; a test destroys an object whose destructor destroys another and asserts both are gone after one flush |
| The two scanners silently keep passing because they never learned about the new module | The boundary would be a promise in a document, which ADR-0011 explicitly rejects | Step 1 makes both scanner edits before the module has any content, and the vocabulary scanner's fixture layout is extended so its own self-test proves the new root is visited |
| The Sandbox demonstration grows into a configuration subsystem | Scope creep past what any ADR authorizes | R9 fixes the demonstration to a project-supplied string; the spec's *Out of Scope* names configuration formats explicitly |
| `EngineRuntime` destroys the table before the World | Objects holding entity identities would outlive the storage they name | The table member is declared before `worldContext_`, so it is destroyed after it; the ordering is stated in the contract and covered by a teardown test |
