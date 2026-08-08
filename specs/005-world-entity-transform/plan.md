# Implementation Plan: World Entity and Transform Storage

**Branch**: `005-world-entity-transform` | **Date**: 2026-08-08 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/005-world-entity-transform/spec.md`

## Summary

Implement accepted [ADR-0008](../../Docs/Architecture/Decisions/0008-handle-based-entity-core.md)
inside the existing `Engine/Source/Runtime/World` module: a generation-checked
`EntityId` value handle; `CreateEntity` / `IsAlive` / `DestroyEntity` with
destruction always deferred to the existing `DeferredRelease` frame-phase safe
point; one implicit built-in transform record per entity (local
`Math::Transform`, cached world `Math::Mat4`, optional parent, dirty flag) with
narrow local-transform access, guarded parent assignment, and
`UpdateTransforms()` propagating `parent.world * child.local` per the pinned
Forge TRS convention. Entity destruction becomes the deferred-release queue's
first production producer and the synthetic `ReleaseToken` seam is removed in
the same change. Lifecycle validation is extended so `WorldId`, `EntityId`,
and a non-identity transform survive an Android-style presentation-surface
replacement. Everything is headless-testable; Windows and Android builds stay
green. This is roadmap Sequence 2 (items 003.06-003.14).

## Technical Context

**Language/Version**: C++17 (MSVC v142 toolset on Windows; NDK clang, arm64-v8a on Android — pinned by both authored build generators)

**Primary Dependencies**: `JetEngineCore` (`RuntimeResult`, `Core/Public/Math.h` gateway over the pinned Forge ModifiedSonyMath), `Application` (`FrameTime`). No new third-party or Forge dependency; math is consumed exclusively through the eight ADR-0006 aliases.

**Storage**: In-memory only, private to `World` — a slot array with per-slot generation and free-list reuse, plus a per-World tag stamped into every issued identity (see [research.md](research.md) R1, R2). No serialization, no persistence.

**Testing**: Custom `JET_TEST`/`JET_CHECK` framework (`Engine/Tests/TestFramework.h`); `WorldTests` target for module tests; `JetEngineRuntimeTests` (`FramePhaseOrderTests`) for phase-order guarantees; `HeadlessHostTests` for GPU-free session validation; PowerShell integration scripts (`Tests/Integration/render-surface-reload.ps1`, `android-surface-resume.ps1`) for surface-recreation validation; PowerShell architecture scripts (`Tests/Architecture/`) for boundary enforcement.

**Target Platform**: Windows 10+ (D3D12 production host) and Android arm64 (Vulkan production host). All new logic is platform-neutral and must pass identically under the headless host with no GPU.

**Project Type**: Native game-engine runtime module (static library) inside an authored, generated build graph (PowerShell-generated `.sln`/`.vcxproj` on Windows, generated CMake includes on Android).

**Performance Goals**: `UpdateTransforms()` proportional to alive entities per call with recomputation limited to dirty subtrees; create/destroy/liveness/transform access O(1) amortized; no steady-state per-frame heap allocation once slot capacity is warm.

**Constraints**: Single-threaded frame thread per the documented threading policy; public contract exchanges handles and value copies only (no pointers/references into storage); SIMD-aligned math values must always be explicitly initialized (ModifiedSonyMath default constructors intentionally leave values uninitialized); no direct Forge includes anywhere in this feature.

**Scale/Scope**: Hundreds to low thousands of entities for the near-term vertical slice; a 12-byte identity (32-bit world tag + 32-bit slot index + 32-bit generation) gives headroom far beyond that (see research R1). One module extended, no new modules; one new Android test executable so the cross-platform math claim is measured rather than assumed (research R11).

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| # | Principle | Assessment |
|---|---|---|
| I | Dependencies flow toward the Engine | **PASS.** All work is inside `Engine/Source/Runtime/World` plus its existing consumers (`EngineRuntime` tests, Sandbox, integration scripts). `World` keeps its dependency set: `Core`, `Application`. No new edges, none upward. |
| II | The Forge is contained except the exact Core math gateway | **PASS.** New headers include `Math.h` (the approved gateway) and use only the eight `JetEngine::Math` aliases. No `Common_3/**` or `MathTypes.h` include is added anywhere. The TRS helper lives in `World`, not in the gateway file, which must keep exposing only the eight aliases (research R6). |
| III | Core remains foundational | **PASS.** `Core` is not modified. The composition helper deliberately does **not** go into `Core` because Principle II fixes the gateway to aliases only and Principle III forbids expanding Core's ownership. |
| IV | Cross-module architecture requires an ADR | **PASS.** ADR-0008 was accepted 2026-08-08 before this plan. This feature adds no dependency, moves no responsibility, and changes the public `World` contract exactly as that ADR authorizes. The `ReleaseToken` removal is the ADR's own recorded follow-up, not a new decision. |
| V | Public contracts state ownership and lifetime | **PASS (design obligation).** The entity contract ([contracts/world-entity-contract.md](contracts/world-entity-contract.md)) states: identities are observation-only values with no lifetime; transforms are exchanged by value; `World` owns all storage; destruction timing is the release safe point; thread affinity is the frame thread. `World/README.md` and `World.h` documentation are updated in the same contribution. |
| VI | Implementation includes proportional verification | **PASS (design obligation).** Every FR maps to at least one automated test (quickstart.md lists the suites); phase-order instrumentation covers the safe-point guarantee; integration scripts cover surface recreation; docs (`World/README.md`, module map, roadmap, lifecycle-design seated table) change in the same contribution. |
| VII | Generated output is never source | **PASS.** Only the two authored manifests (`JetEngineBuild.psd1`, `JetEngineAndroidBuild.psd1`) are edited; generated solutions/CMake are regenerated, never hand-edited. |

**Post-Phase-1 re-check (2026-08-08)**: design artifacts introduce no new module, dependency, Forge include, or contract shape beyond what ADR-0008 authorizes. Gates unchanged — all PASS. One gap discovered and planned as new work rather than a violation: the gameplay-vocabulary boundary scan promised by ADR-0007/0008 validation does not exist yet in `Tests/Architecture/` and is added by this feature (research R10).

## Project Structure

### Documentation (this feature)

```text
specs/005-world-entity-transform/
├── plan.md              # This file
├── research.md          # Phase 0 output
├── data-model.md        # Phase 1 output
├── quickstart.md        # Phase 1 output
├── contracts/
│   └── world-entity-contract.md
└── tasks.md             # Phase 2 output (/speckit-tasks — NOT created by /speckit-plan)
```

### Source Code (repository root)

```text
Engine/Source/Runtime/World/
├── Public/
│   ├── World.h                  # extended: entity API; ReleaseToken API removed
│   ├── WorldId.h                # unchanged
│   ├── WorldDesc.h              # unchanged
│   ├── EntityId.h               # NEW: generation-checked identity value
│   └── EntityTransform.h        # NEW: local-placement value type + ToWorldMatrix helper
├── Private/
│   └── World.cpp                # extended: slot storage, destruction flush, transform update
│                                # (slot record nested privately in World.h, house style —
│                                #  no separate private storage header)
├── Tests/
│   ├── WorldLifetimeTests.cpp    # updated: synthetic-token assertions replaced by entities
│   ├── EntityIdTests.cpp         # NEW: 003.06 identity semantics
│   ├── EntityLifetimeTests.cpp   # NEW: 003.07/003.08 create/destroy/stale/phase gating
│   ├── EntityTransformTests.cpp  # NEW: 003.09-003.11 transforms + ToWorldMatrix convention
│   └── EntityHierarchyTests.cpp  # NEW: 003.12-003.13 parenting, propagation, detach
└── README.md                    # updated contract documentation

Engine/Source/Runtime/EngineRuntime/
├── Private/WorldContext.cpp             # unchanged flow; FlushCurrentWorldRelease now flushes entities
└── Tests/
    ├── FramePhaseOrderTests.cpp         # updated: release-phase assertions use a real entity
    └── RenderSurfaceLifecycleTests.cpp  # updated: entity survives surface replacement (US4)
Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp  # creates the marker entity (US4)
Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp          # extended: entity-API compile guards (FR-012)
Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp  # records entity markers in the lifecycle trace (US4)

Tests/Integration/render-surface-reload.ps1     # extended: entity + transform survive reload
Tests/Integration/android-surface-resume.ps1    # extended: same on device
Tests/Integration/android-world-tests.ps1       # NEW: run the World suite on device (R11)
Tests/Architecture/verify-world-vocabulary.ps1  # NEW: gameplay-word ban in World module

Scripts/Build/Windows/JetEngineBuild.psd1        # World/WorldTests sources extended
Scripts/Build/Android/JetEngineAndroidBuild.psd1 # same, plus the new JetEngineWorldTests executable
Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1  # emit NativeExecutable entries from a loop (R11)
Scripts/Build/Android/BuildJetEngineAndroid.ps1  # build the new test executable

Docs/Architecture/02-module-map.md              # World module description gains entity storage
Docs/Architecture/07-core-engine-roadmap.md     # Sequence 2 items checked off as delivered
Docs/Architecture/08-core-lifecycle-design.md   # "Deferred, but seated" object-model row resolved
```

**Structure Decision**: No new runtime modules. ADR-0008 places the entity
core inside the existing Engine `World` module, so this feature extends
`World`'s `Public/`, `Private/`, and `Tests/` trees, updates the consumers
that must observe the change (`EngineRuntime` phase and surface tests,
Sandbox marker entity, the host's lifecycle trace), and extends the existing
validation scripts. Both authored build manifests gain the new sources under
their existing `World` / `WorldTests` entries; Android additionally gains one
new native test executable (`JetEngineWorldTests`) so FR-013/SC-002's
cross-platform claim is measured on NEON rather than assumed (research R11).

**Post-analysis revisions (2026-08-08)**: the first `/speckit-analyze` pass
found that the original two-field identity could not satisfy FR-003 (an
identity from another World would be accepted), that the generation-increment
point was specified inconsistently, and that the cross-platform claim had no
Android execution path. All three are corrected above and in research R1, R5,
R11. The second pass moved the Android parity work out of Polish into its own
phase (it delivers FR-013/SC-002, not polish), added a non-zero world-tag
precondition, and surfaced an open governance question: ADR-0007 and ADR-0008
forbid *camera* inside the Engine `World` module while roadmap 003.17 places
an active-camera record there. This feature keeps the ban and enforces it
mechanically; tasks.md T032 records that 003.17 needs a superseding or
clarifying ADR before it can proceed.

## Complexity Tracking

No constitution violations to justify. Two deliberate simplicity choices are
recorded in research (parent-pointer-only hierarchy, R3; unified slot record,
R2) with explicit revisit conditions instead of speculative generality.
