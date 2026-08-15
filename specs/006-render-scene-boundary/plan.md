# Implementation Plan: Render Scene Boundary

**Branch**: `006-render-scene-boundary` | **Date**: 2026-08-15 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/006-render-scene-boundary/spec.md`

## Summary

Implement accepted [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md):
add two Engine runtime modules — `RenderCore`, holding the immutable per-frame
render-scene snapshot and the matrix helpers that build it, and `Renderer`,
which turns that snapshot into draw commands.

Placement follows [09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md).
`World` (World Runtime, L5) gains a drawable record per entity and a `const`
extraction pass that pushes items **down** into a `RenderCore` builder (L3) —
the same direction Unreal's `UPrimitiveComponent` pushes into `FScene`. The
game's only involvement is a game rule: `IGameInstance::CurrentViewpoint`
reports which entity the world is seen through and with what field of view.
`EngineRuntime` (L4) sequences: it owns the single reused snapshot buffer,
resolves the reported viewpoint into view and projection matrices using the
current render extent, asks `World` to append its items, and hands the snapshot
to `Renderer`. It also gains a per-frame transform settle step at the end of
`DeferredRelease`, replacing the one-shot call the Sandbox makes today.
`BuiltinTriangle` is deleted once `Renderer` owns its behaviour, leaving
`Projects/Sandbox` free of every graphics contract.

Both required spikes are resolved in [research.md](research.md). The first one
removed a public type ADR-0009 had planned: the pinned Forge already normalizes
the Direct3D 12 / Vulkan clip-space difference with a negative-height viewport
that JetEngine's backend already goes through, so one projection matrix works on
both and no `ClipSpaceConvention` descriptor is needed. The second selected the
foundation's own pattern — a per-frame uniform buffer holding the
view-projection matrix and an array of world matrices, updated once per
frame-in-flight at load time and never per draw, with a single instanced draw
selecting each item's matrix by instance index.

## Technical Context

**Language/Version**: C++17 (MSVC v142 toolset on Windows; NDK clang, arm64-v8a on Android — pinned by both authored build generators)

**Primary Dependencies**: `JetEngineCore` (`RuntimeResult`, the `Core/Public/Math.h` gateway over the pinned Forge ModifiedSonyMath), `GraphicsRHI` (device, command list, frame context), `World` (read-only, from the game side only). No new third-party dependency. Math is consumed exclusively through the eight ADR-0006 aliases.

**Storage**: In-memory only. One `RenderScene` value buffer owned by `EngineRuntime` for the session; one GPU uniform buffer per frame-in-flight owned by `Renderer`. Nothing is serialized or persisted; SIMD-aligned math values are never written to a stream as raw memory.

**Testing**: `JET_TEST`/`JET_CHECK` (`Engine/Tests/TestFramework.h`); new `RenderCoreTests` and `RendererTests` targets; extended `JetEngineRuntimeTests` for the extraction seam and phase order; `HeadlessHostTests` for GPU-free session validation; `Tests/Integration/render-surface-reload.ps1` and `android-surface-resume.ps1` for surface recreation; `Tests/Architecture/verify-world-vocabulary.ps1` extended over the new modules.

**Target Platform**: Windows 10+ (D3D12) and Android arm64 (Vulkan). Every new module must compile and pass headless on both; the snapshot path must work with no GPU at all.

**Project Type**: Native game-engine runtime modules (static libraries) inside an authored, generated build graph — PowerShell-generated `.sln`/`.vcxproj` on Windows, generated CMake includes on Android.

**Performance Goals**: A steady-state frame performs no heap allocation to build the snapshot; one descriptor bind and one buffer write per frame; zero descriptor updates per draw; the view-projection matrix is composed once per frame rather than per item.

**Constraints**: Single-threaded frame thread. `Extract` and `Render` never mutate world state, and the snapshot must be a value with no pointer, no `EntityId`, and nothing needing `World` to interpret — this is what keeps a render thread a private change later. Item cap is 128, chosen so the constant buffer fits inside Vulkan's guaranteed 16 KiB `maxUniformBufferRange`. No depth buffer exists, so overlapping items resolve in submission order and this feature must not claim depth ordering.

**Scale/Scope**: Two new modules, four narrow `GraphicsRHI` additions, one `IGameInstance` addition, one deletion (`BuiltinTriangle`), one shader change, two build manifests, one architecture gate extended. Two sample entities plus one viewpoint entity.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Check | Status |
|---|---|---|
| I — Dependencies flow toward the Engine | `RenderCore` → `Core`, `GraphicsRHI`. `Renderer` → `RenderCore`, `GraphicsRHI`, `Core`. `EngineRuntime` → both. **`World` → `RenderCore` public contract**, a downward edge at the layer boundary 09-runtime-layers.md defines; the reverse stays forbidden and is enforced by T042. Neither render module depends on `World`, Framework, or a project. | **Pass** |
| II — The Forge is contained | No new Forge include site. `RenderCore` uses the eight math aliases through the Core gateway. The descriptor-set and viewport machinery stays inside `ForgeBackend/Private`; the public additions are engine-owned (`BufferUsage::Uniform`, `UpdateBuffer`, `BindConstantBuffer`, an instance count). | **Pass** |
| III — Core remains foundational | `Core` is unchanged by this feature. | **Pass** |
| IV — Cross-module architecture requires an ADR | ADR-0009 accepted 2026-08-15 covers the two new modules, the dependency edge, the seam, and the snapshot rule. Its projection-convention rule was corrected in place on the same date after the spike it mandated disproved the premise; the plan implements the corrected text, so no deviation remains. | **Pass** |
| V — Public contracts state ownership and lifetime | Every new contract states it: the snapshot's validity window, the builder's single-phase borrow, the `const World&` borrow, the frame context's existing lease. See [contracts/](contracts/render-scene-contract.md). | **Pass** |
| VI — Proportional verification | Module tests for `RenderCore` and `Renderer`, contract and phase-order tests for the seam, integration scripts for surface recreation, architecture gates for boundaries. Documentation updated in the same change. | **Pass** |
| VII — Generated output is never source | Two build manifests are edited; generated `.vcxproj`/CMake output is regenerated, never hand-edited. Compiled shaders stay generated. | **Pass** |

## Project Structure

### Documentation (this feature)

```text
specs/006-render-scene-boundary/
├── plan.md              # This file
├── research.md          # Phase 0 — both spikes, resolved
├── data-model.md        # Phase 1
├── quickstart.md        # Phase 1
├── contracts/
│   └── render-scene-contract.md
├── checklists/
│   └── requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks — not created here)
```

### Source Code (repository root)

```text
Engine/Source/Runtime/
├── RenderCore/                          # new module
│   ├── Public/
│   │   ├── RenderScene.h                # RenderView, RenderItem, RenderScene
│   │   ├── RenderSceneBuilder.h         # fills a RenderScene without releasing capacity
│   │   └── ViewMatrices.h               # MakeViewFromWorld, MakePerspective
│   ├── Private/
│   │   ├── RenderSceneBuilder.cpp
│   │   └── ViewMatrices.cpp
│   └── Tests/
│       ├── RenderSceneBuilderTests.cpp
│       └── ViewMatrixConventionTests.cpp
├── Renderer/                            # new module
│   ├── Public/SceneRenderer.h
│   ├── Private/
│   │   ├── SceneRenderer.cpp
│   │   └── SceneConstants.h             # CPU mirror of the shader constant block
│   └── Tests/SceneRendererTests.cpp
├── GraphicsRHI/Public/
│   ├── GraphicsTypes.h                  # + BufferUsage::Uniform
│   ├── IGraphicsDevice.h                # + UpdateBuffer
│   └── ICommandList.h                   # + BindConstantBuffer, instance count on Draw
├── ForgeBackend/Private/                # descriptor set + uniform buffer translation
│   ├── ForgeGraphicsDevice.cpp
│   └── ForgeCommandList.cpp
├── World/Public/World.h                 # + SetDrawable/IsDrawable, ExtractRenderScene
├── EngineRuntime/
│   ├── Public/IGameInstance.h           # + ViewpointDesc, CurrentViewpoint
│   ├── Private/
│   │   ├── EngineRuntime.cpp            # owns the snapshot; Extract/Render phases
│   │   ├── WorldContext.cpp             # + settle transforms after the release flush
│   │   ├── BuiltinTriangle.{h,cpp}      # DELETED once Renderer owns the behaviour
│   │   └── TriangleGeometry.h           # the vertex data, moved into Renderer
│   └── Tests/RenderExtractionTests.cpp
└── World/Private/World.cpp              # + drawable record, extraction pass

Projects/Sandbox/
├── Source/Sandbox/
│   ├── Public/SandboxGameInstance.h     # viewpoint entity + drawable list
│   └── Private/SandboxGameInstance.cpp  # marks entities drawable; CurrentViewpoint; one-shot settle removed
└── Content/Shaders/Triangle/            # stays project-owned content
    ├── Triangle.srt.h                   # + PerFrame constant block
    └── Triangle.vert.fsl                # + MVP transform

Scripts/Build/Windows/JetEngineBuild.psd1        # + RenderCore, Renderer, their tests
Build/Android/CMakeLists.txt (generated inputs)  # same two targets
Tests/Architecture/verify-world-vocabulary.ps1   # scans World + RenderCore + Renderer
```

**Structure Decision**: Both new modules follow the established
`Public`/`Private`/`Tests` layout of every existing runtime module, and are
registered in both authored build manifests as static libraries with their own
test executables. No Framework directory is touched: per ADR-0009 decision B4,
extraction lives in `World` (L5) and the game keeps only its game rules — the
drawable marks and `CurrentViewpoint`. The gameplay-facing half of that seam
lifts into Framework only when its object layer exists, and extraction itself
never moves.

The triangle shaders **stay** in `Projects/Sandbox/Content/Shaders/`. They are
project content, and `Engine/Shaders/README.md` states the standing rule:
project-specific shaders belong under each project's `Content/Shaders`, and only
shared engine shaders live under `Engine/Shaders`. This feature does not change
that.

The coupling worth naming is the opposite one. Until an asset path exists, the
engine's sample-drawing code names a shader the project authored, and the
`JetEngineSandbox` application target compiles it. That is a real Engine-consumes-
Project edge, and it is not made acceptable by moving content into the Engine —
that would deepen the temporary arrangement ADR-0007 recorded as debt, and the
asset feature would have to move it back out. It is the last piece of the
built-in-triangle hack, it stays visible, and it is removed when a game can
supply drawable content through an asset contract instead of by being compiled
into the engine's launcher target.

## Implementation phasing

Ordered so every step leaves Windows buildable and no step mixes World storage,
snapshot, and backend concerns — per `07-implementation-sequencing.md`.

| # | Step | Verified by |
|---|---|---|
| 1 | `RenderCore` module, snapshot types, builder | `RenderCoreTests`; capacity retained across `Begin()` |
| 2 | `MakeViewFromWorld`, `MakePerspective` + the vertical→horizontal FOV conversion | Convention tests on SSE and NEON |
| 3 | Per-frame transform settle at the end of `DeferredRelease`; remove the Sandbox one-shot | `FramePhaseOrderTests`; a `Tick` move visible in the same frame |
| 4 | `World` drawable record + `ExtractRenderScene`; `EngineRuntime` owns the buffer, resolves the viewpoint, runs the pass | `WorldTests` for the pass; `RenderExtractionTests`: once per frame, `Extract` only, deterministic, world unmutated |
| 5 | Sandbox marks entities drawable and reports `CurrentViewpoint` | Headless snapshot contents |
| 6 | `GraphicsRHI` additions and their `ForgeBackend` translation | `ForgeBackendTests`; invalid sizes and ordering rejected |
| 7 | `Renderer` module taking `BuiltinTriangle`'s lifecycle unchanged, clearing only | Existing surface-lifecycle tests pass unmodified |
| 8 | Move geometry and pipeline into `Renderer`; delete `BuiltinTriangle` | Triangle still renders; no reference remains |
| 9 | Constant buffer, shader MVP, instanced draw | Composed matrix asserted against a CPU expectation |
| 10 | Two entities with different placements; vocabulary gate extended | Cross-platform gate, both hosts |

Steps 1-5 need no GPU. Step 3 is independently valuable: it fixes a live defect
regardless of whether anything is drawn.

## Complexity Tracking

No unjustified constitution violation. Both spikes changed the design away from
what was first sketched, and in both cases the authoritative document was
corrected rather than the plan carrying a permanent deviation:

| What changed | Where it was corrected |
|---|---|
| The public `GraphicsRHI::ClipSpaceConvention` descriptor is not added; the pinned foundation already normalizes the Direct3D 12 / Vulkan difference inside its Vulkan backend, which `ForgeBackend` already routes through. | ADR-0009's decision text, corrected in place 2026-08-15 with a note at the end of its *Consequences*, on the same terms ADR-0008 recorded its own planning correction. `spec.md` FR-014 restated to match. |
| Spec US1 acceptance scenario 2 described draw-call topology ("two separate draws") rather than the property that matters — each item positioned by its own recorded placement, FR-011. Research R2 selected one instanced draw with a per-item matrix array. | `spec.md`, scenario reworded. Topology is not a contract and changes again when items stop sharing one geometry. |
