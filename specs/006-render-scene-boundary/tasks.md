---

description: "Task list for 006-render-scene-boundary"
---

# Tasks: Render Scene Boundary

**Input**: Design documents from `/specs/006-render-scene-boundary/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/render-scene-contract.md), [quickstart.md](quickstart.md)

**Authority**: [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md), accepted 2026-08-15.

**Tests**: Included and non-optional. Constitution principle VI requires proportional automated verification in the same contribution, and the architecture gates are build gates.

**Revised 2026-08-15** after `/speckit-analyze` and the review that followed it. See *Review corrections* at the end.

**Both spikes are resolved** — no task may reopen them:

- No `ClipSpaceConvention` type is added. The pinned foundation normalizes the Direct3D 12 / Vulkan Y-axis difference in its own Vulkan `cmdSetViewport`, which `ForgeBackend` already calls. One projection is correct on both targets (research R1).
- Per-item data travels in one uniform buffer per frame-in-flight holding `viewProjection` plus a 128-entry matrix array, updated once per frame and never per draw, consumed by a single instanced draw (research R2).

**Layer placement is fixed by
[09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md).** The
extraction pass belongs to `World` (L5), which calls **down** into `RenderCore`
(L3) — the direction Unreal's `UPrimitiveComponent` uses to push into `FScene`.
The game contributes only game rules: which entities are drawable, and which one
the world is seen through. No task may move extraction into a project or a
framework module.

**The triangle shaders stay in the project.** They are project content;
`Engine/Shaders/README.md` states that rule and this feature does not change it.
No task moves them.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel — different files, no dependency on an incomplete task
- **[Story]**: `[US1]`…`[US5]`, mapping to the user stories in [spec.md](spec.md)

## Path Conventions

Native engine modules under `Engine/Source/Runtime/<Module>/{Public,Private,Tests}`, per [plan.md](plan.md). Build targets are authored in `Scripts/Build/Windows/JetEngineBuild.psd1` and the Android generator; the generated `.sln`/`.vcxproj` are output, never edited.

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: Two empty modules that build on both platforms, so every later task lands in a target that already exists.

- [X] T001 [P] Create the `RenderCore` module tree with `Public/`, `Private/`, and `Tests/` in `Engine/Source/Runtime/RenderCore/`
- [X] T002 [P] Create the `Renderer` module tree with `Public/`, `Private/`, and `Tests/` in `Engine/Source/Runtime/Renderer/`
- [X] T003 Register `RenderCore`, `Renderer`, `RenderCoreTests`, and `RendererTests` as targets in `Scripts/Build/Windows/JetEngineBuild.psd1`, giving `RenderCore` `UsesFoundationMath=$true` and neither module the Forge graphics include root
- [X] T004 Register the same four targets in `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` and its manifest `JetEngineAndroidBuild.psd1`
- [X] T005 Regenerate the Windows solution with `Scripts/Build/Windows/GenerateJetEngineSolution.ps1` and confirm all four targets build empty in Debug, Release, and Automation

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: The snapshot vocabulary and the view maths. Blocks User Story 1. Needs no GPU and no engine change.

**⚠️ Every `Math::Mat4` and `Math::Transform` here must be explicitly initialized — ModifiedSonyMath default constructors deliberately leave garbage.**

- [X] T006 [P] Add `RenderView`, `RenderItem`, `RenderScene`, and `kMaxItems = 128` in `Engine/Source/Runtime/RenderCore/Public/RenderScene.h`, per [contracts/render-scene-contract.md](contracts/render-scene-contract.md)
- [X] T007 [P] Add the drawable record to the entity slot in `Engine/Source/Runtime/World/Private/World.cpp` with `SetDrawable` / `IsDrawable` on `Engine/Source/Runtime/World/Public/World.h`, rejecting invalid, destroyed, and foreign identities on the same terms as every other operation; cover it in `Engine/Source/Runtime/World/Tests/EntityLifetimeTests.cpp`. This is the second built-in record, **not** a component system — ADR-0008's two-consumer condition still governs that
- [X] T008 Implement `RenderSceneBuilder` — `Begin`, `SetView`, `AddItem`, `ItemCount`, `DroppedCount` — in `Engine/Source/Runtime/RenderCore/Public/RenderSceneBuilder.h` and `Private/RenderSceneBuilder.cpp`; `Begin()` clears without releasing capacity
- [X] T009 Implement `MakeViewFromWorld` (affine inverse) and `MakePerspective` in `Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h` and `Private/ViewMatrices.cpp`, converting the caller's vertical field of view and aspect ratio to the foundation's horizontal-FOV and inverted-aspect parameters, and returning identity for a non-finite or non-positive field of view, a non-finite or non-positive aspect, or a near plane at or beyond the far plane — non-finite matters because a zero-height extent divides to an infinite aspect and a zero-size extent to NaN, and a non-positive check alone catches neither
- [X] T010 [P] Write `RenderSceneBuilderTests` in `Engine/Source/Runtime/RenderCore/Tests/RenderSceneBuilderTests.cpp`: item-storage capacity is unchanged from the second `Begin()` onward across 1,000 cycles (this is what SC-003 measures); the 129th `AddItem` returns false and increments `DroppedCount`; a frame with no `SetView` leaves the identity view
- [X] T011 [P] Write `ViewMatrixConventionTests` in `Engine/Source/Runtime/RenderCore/Tests/ViewMatrixConventionTests.cpp`: `MakeViewFromWorld` round-trips a placement with translation, rotation, **and non-uniform scale** within the pinned epsilon; `MakePerspective` matches a hand-computed matrix; each degenerate input returns identity — a non-positive field of view, an inverted depth range, and **a zero-sized view extent**, covering both the zero-width case (aspect 0) and the zero-height case (aspect infinity, or NaN at 0×0) that a minimized window produces
- [X] T012 Run `RenderCoreTests` on Windows in all three configurations
- [X] T013 Add a device runner for the `RenderCore` suite — extend `Tests/Integration/android-world-tests.ps1` to push and run `RenderCoreTests` alongside the World suite, or add a sibling script following its structure, reporting the same `NativeArm64Silicon` field
- [ ] T014 Run `RenderCoreTests` on Android arm64 through T013's runner — this is the SSE/NEON parity check; record whether the device reports native ARM64 silicon. **Deferred 2026-08-15**: no ARM64 device attached; the arm64-v8a binary cross-compiles and links through the same CMake graph, but the NEON run itself awaits hardware

**Checkpoint**: The snapshot vocabulary exists and its maths are pinned on both instruction sets. Nothing in the engine has changed yet.

---

## Phase 3: User Story 1 — See what the world contains (Priority: P1) 🎯 MVP

**Goal**: Entities a game nominates appear on screen at their world placements, seen from an entity the game nominates, with no graphics contract in the project's code.

**Independent test**: From the headless host, populate a world with two entities at distinct placements plus a viewpoint, run one frame, and inspect the snapshot and recorded draw commands. Then run a real frame and see two triangles.

### The extraction pass (L5 pushes down into L3)

- [X] T015 [US1] Add `void ExtractRenderScene(RenderCore::RenderSceneBuilder&) const` to `Engine/Source/Runtime/World/Public/World.h` and implement it in `Private/World.cpp`: one item per alive drawable entity in slot order, carrying the cached world placement and an identifier packed from index and generation; stop appending when the builder reports its cap. Forward-declare the builder — no `RenderCore` header may enter a `World` public include. Add the `RenderCore` include path to the `World` target in both build manifests
- [X] T016 [P] [US1] Write `Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp`: one item per alive drawable entity and none for entities that are not drawable, not alive, or foreign; the World is observably unchanged (entity count, liveness, placements, parents); the pass stops cleanly at the builder's cap; an empty or all-hidden World yields no items
- [X] T017 [US1] Add `ViewpointDesc` and the defaulted `CurrentViewpoint()` to `Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h` — entity plus vertical field of view, near and far plane, and nothing else. No matrix, no extent, no builder, no graphics type
- [X] T018 [US1] In the `Extract` phase in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`: own one session-lived `RenderScene` with capacity reserved at initialize; `Begin()` the builder; ask the game for its viewpoint once; resolve it into a `RenderView` via `MakeViewFromWorld` and `MakePerspective` with the aspect ratio from the current extent; then call `World::ExtractRenderScene`. Skip the whole phase when no World is playing. An invalid viewpoint entity **or a zero-sized render extent** leaves the identity view and draws nothing — the runtime guards the extent before resolving, and `MakePerspective`'s non-finite rejection backs it up
- [X] T019 [P] [US1] Write `Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp`: the pass and `CurrentViewpoint` each run exactly once per frame and only in `Extract`, asserted through the phase recorder; neither runs with no World; 1,000 frames over an unchanged world produce identical contents and order; an invalid viewpoint entity yields a frame that draws nothing rather than an undefined view; an entity marked drawable during `OnTick` appears in that same frame's snapshot — the quickstart states this expectation and this is the test that pins it
- [X] T020a [US1] Emit the builder's `DroppedCount()` on the engine diagnostic channel after the pass in `EngineRuntime.cpp`, and assert the event in `RenderExtractionTests` — FR-017 requires the drop to be observable to diagnostics, not merely queryable on the builder
- [X] T020b [P] [US1] In `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp` mark two entities drawable and implement `CurrentViewpoint` returning a third entity plus its field of view — split from T020a because the two halves touch different modules with different owners and can land in parallel

### The graphics contract

- [X] T021 [US1] Add `BufferUsage::Uniform` to `Engine/Source/Runtime/GraphicsRHI/Public/GraphicsTypes.h`, `UpdateBuffer` to `Public/IGraphicsDevice.h`, and `BindConstantBuffer` plus an instance count on `Draw` to `Public/ICommandList.h`, each documenting ownership, borrow duration, and invalidation
- [X] T022 [US1] Translate the three new operations in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp` and `ForgeCommandList.cpp`: a uniform buffer per frame-in-flight, a descriptor set created once and updated once per frame index at load time, and `cmdBindDescriptorSet` at bind time — never a descriptor update per draw
- [X] T023 [P] [US1] Extend `Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingContractTests.cpp`: `UpdateBuffer` rejects a size that does not match the buffer, rejects a buffer not created for CPU writes, and `BindConstantBuffer` before `BindGraphicsPipeline` is rejected or ordered deterministically

### The renderer

- [X] T024 [US1] Create `SceneRenderer` in `Engine/Source/Runtime/Renderer/Public/SceneRenderer.h` and `Private/SceneRenderer.cpp` with exactly `BuiltinTriangle`'s lifecycle shape, initially clearing the render target only
- [X] T025 [US1] Move the triangle vertex data and pipeline creation from `Engine/Source/Runtime/EngineRuntime/Private/BuiltinTriangle.cpp` into `Renderer/Private/`, then delete `BuiltinTriangle.h` and `BuiltinTriangle.cpp` and every reference to them
- [X] T026 [US1] Declare the `PerFrame` constant block in `Projects/Sandbox/Content/Shaders/Triangle/Triangle.srt.h` and apply the composed matrix in `Triangle.vert.fsl`, selecting the row by instance index — the shaders stay where they are; only their contents change
- [X] T027 [US1] Implement `SceneRenderer::Render` in `Private/SceneRenderer.cpp`: compose `projection * view` once per frame, copy each item's matrix into `SceneConstants`, `UpdateBuffer`, `BindConstantBuffer`, then one `Draw` with the item count as instance count; add a `static_assert` in `Private/SceneConstants.h` binding the array length to `RenderCore::kMaxItems`, so the two modules cannot drift apart silently
- [X] T028 [P] [US1] Write `Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp` against a recording command list: two items produce one buffer update, one constant bind, one pipeline bind, one vertex-buffer bind, and one draw with instance count 2; assert the composed matrix against a **CPU-computed expectation**, since nothing currently pins the shader-side multiplication order
- [X] T029 [US1] Drive `SceneRenderer` from the `Render` phase in `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`, and release it before the graphics device during shutdown
- [X] T030 [P] [US1] Extend `Engine/Tests/HeadlessHostSmokeTests.cpp` so the no-GPU host completes frames and shuts down cleanly with the render path present — FR-019's explicit case, rather than leaving it to the Phase 8 sweep to notice

**Checkpoint**: Two entities render from World data. This alone is a viable increment.

---

## Phase 4: User Story 2 — Placements stay current every frame (Priority: P1)

**Goal**: A placement changed during a gameplay update is what gets drawn that same frame.

**Independent test**: Move an entity and reparent another during `OnTick`, then read `World::GetWorldMatrix` after the frame — no snapshot and no drawing involved.

**This phase depends only on Phase 1** and can be done before Phase 3. It repairs a defect that exists today.

- [X] T031 [US2] Call `World::UpdateTransforms()` as the last step of the `DeferredRelease` phase — after the release flush — through `Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp`, which already holds the `World` friendship
- [X] T032 [US2] Remove the one-shot `world.UpdateTransforms()` call from `SandboxGameInstance::OnWorldOpening` in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`
- [X] T033 [P] [US2] Extend `Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp`: the settle step runs inside `DeferredRelease`, strictly after the release flush and strictly before `Extract`; and `Render` never runs before `Extract` in the same frame, which is the ordering FR-005's snapshot validity window rests on
- [X] T034 [P] [US2] Write `Engine/Source/Runtime/EngineRuntime/Tests/TransformSettleTests.cpp`, reading results through `World::GetWorldMatrix` and no snapshot at all: an entity moved during `OnTick` carries its new placement after that same frame; a moved parent updates every descendant; a parent destroyed during `OnTick` leaves surviving children as roots with correct placements

**Checkpoint**: Moving an entity changes what is drawn. Before this, only the placement set at world-open was ever visible.

---

## Phase 5: User Story 3 — The same world looks the same on both platforms (Priority: P2)

**Goal**: Identical orientation, framing, and on-screen placement on Windows and Android from identical world state.

**Independent test**: The convention tests already run on both instruction sets (T011, T014); this story adds the visual confirmation that the foundation's normalization holds end to end.

- [X] T035 [US3] Place the two sample entities **asymmetrically** — different X and different Y — in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`, so a mirrored or inverted result cannot pass
- [X] T036 [US3] Run `Tests/Integration/render-surface-reload.ps1` on Windows and capture the arrangement as the reference
- [ ] T037 [US3] Run the Android device leg and compare orientation, framing, and on-screen placement against the Windows reference; record `NativeArm64Silicon`, and if it is `False` mark the leg deferred rather than passed. **Deferred 2026-08-15**: no ARM64 device attached; the Windows reference is captured in `windows-visual-reference.png` (two asymmetric triangles, projected positions verified against hand-computed expectations)

**Checkpoint**: Cross-platform parity is measured, not assumed.

---

## Phase 6: User Story 4 — The project stops owning GPU work (Priority: P2)

**Goal**: The structural outcome the feature exists for, locked mechanically.

**Independent test**: Scan the project's code for graphics contracts and expect zero; run the gates over the new modules and expect them to reject planted fixtures. Project *content* is out of scope for this check — a project is supposed to own its content.

- [X] T038 [US4] Change `Tests/Architecture/verify-world-vocabulary.ps1` from a single scan root to a list — `World`, `RenderCore`, `Renderer` — keeping the explicit `exit 0` and the fixture self-test intact
- [X] T039 [P] [US4] Add a fixture under `Tests/Architecture/fixtures/world-vocabulary/` proving the new roots are actually scanned, and confirm the gate fails on it rather than trusting the root list
- [X] T040 [US4] Remove every `GraphicsRHI` include from `Projects/Sandbox/Source/` and confirm zero matches for `IGraphicsDevice`, `FrameContext`, `ICommandList`, and `RenderSurfaceDesc` in the project's sources
- [X] T041 [US4] Update `Engine/Source/Runtime/EngineRuntime/README.md` to delete the `BuiltinTriangle` section now that its removal strategy is complete, and record in `Engine/Source/Runtime/Renderer/README.md` that the sample geometry and its project-authored shader are the last of the built-in-triangle arrangement, removed when an asset path lets a game supply drawable content
- [X] T042 [US4] Extend `Tests/Architecture/verify-foundation-boundary.ps1` — which already reads the build manifests directly — to fail if `RenderCore` or `Renderer` declares an include or reference edge to `World`, to a Framework module, or to a project, so FR-023 is checked by machinery rather than by reading the manifest; and to fail if the `Sandbox` project target declares a `GraphicsRHI` include or reference edge, so SC-004's "verified mechanically" is a standing gate rather than T040's one-time scan — T040 removes the edges, this keeps them removed

**Checkpoint**: The boundary is enforced by machinery, not by review.

---

## Phase 7: User Story 5 — Drawing survives losing and regaining the screen (Priority: P3)

**Goal**: Entities come back where they were after a resize, a surface loss, or a device rotation.

**Independent test**: Drive a surface teardown and recreation from the automation host and compare described identities and placements across it.

- [X] T043 [US5] Extend `Tests/Integration/render-surface-reload.ps1` to compare the drawn item set and placements before and after each surface generation across at least 20 cycles, and to assert the count of live rendering resources does not grow across them — the measurable half of SC-007, which no longer claims a validation layer the project does not have
- [ ] T044 [US5] Run `Tests/Integration/android-surface-resume.ps1 -DeviceSerial <serial>` and confirm the same identities and placements are described after recreation; record the result honestly if hardware is unavailable. **Deferred 2026-08-15**: no ARM64 device attached; the Windows surface-reload leg passes with the new drawn-scene and resource-count assertions
- [X] T045 [US5] Add a shutdown-order assertion to `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp`: `SceneRenderer` resources are released before the graphics device, and a surface replaced between `Extract` and `Render` abandons the frame safely

**Checkpoint**: The feature holds under the lifecycle events that already exist.

---

## Phase 8: Polish & Cross-Cutting Concerns

- [X] T046 [P] Write `Engine/Source/Runtime/RenderCore/README.md` and `Engine/Source/Runtime/Renderer/README.md` stating ownership, dependencies, and the snapshot's validity window
- [X] T047 Update `Docs/Architecture/04-runtime-lifecycle.md` and `Docs/Architecture/08-core-lifecycle-design.md` to drop the "decided, not yet implemented" markers now that the behaviour exists
- [X] T048 Update the maturity line in `Docs/Architecture/02-module-map.md` so the `RenderCore`, `Renderer`, and `EngineRuntime` render rows read as implemented
- [X] T049 Run every architecture gate — `verify-world-vocabulary.ps1`, `verify-foundation-boundary.ps1 -RequireProductionEntry`, `verify-forge-math-governance.ps1`, `verify-generated-output.ps1` — plus every test executable in all three Windows configurations and both Android configurations
- [ ] T050 Write `specs/006-render-scene-boundary/closure.md` recording what shipped, and record any Android leg that could not run on ARM silicon as **deferred**, never as passed

---

## Dependencies

```text
Phase 1 (Setup)
   ├─> Phase 2 (Foundational: snapshot vocabulary + view maths)
   │      └─> Phase 3 (US1 — MVP)
   │             ├─> Phase 5 (US3 — needs something on screen)
   │             ├─> Phase 6 (US4 — needs BuiltinTriangle gone, T025)
   │             └─> Phase 7 (US5 — needs drawing to survive)
   └─> Phase 4 (US2 — independent of Phases 2-3; T032 edits SandboxGameInstance.cpp, which T020b also edits — sequence those two)
```

Within Phase 3: T015 → T016; T017 → T018 → T019 → T020a; T020b after T017; T021 → T022 → T023; T024 → T025 → T026 → T027 → T028; T029 last. T015 needs Phase 2's builder, and T018 needs both T015 and T017.

Within Phase 6: T040 before T042 — the extended gate fails while the Sandbox
manifest still declares the `GraphicsRHI` edge T040 removes.

## Parallel opportunities

- **Phase 1**: T001 and T002 together.
- **Phase 2**: T006 and T007 together; then T010 and T011 together once T008 and T009 land.
- **Phase 3**: three tracks — the extraction pass and viewpoint (T015-T020b), the graphics contract (T021-T023), and the renderer (T024-T028) — converging at T029. T016, T019, T020b, T023, T028, and T030 are parallel test/game tasks.
- **Phase 4**: T033 and T034 together, and the whole phase alongside Phase 2 or Phase 3 — except T032 and T020b, which edit the same `SandboxGameInstance.cpp` and must be sequenced.
- **Phase 6**: T039 alongside T040-T042.

## Implementation strategy

**MVP is Phase 1 + Phase 2 + Phase 3.** That is the point of the feature: entity data reaching the screen through a boundary the renderer cannot see past.

**Phase 4 can go first.** It needs only Phase 1, is four tasks, writes its own test file, and repairs a defect that exists today: `World::UpdateTransforms()` currently has one production caller, at world-open, so anything a game moves afterwards would be drawn at its old placement forever.

**Do not start Phase 3's renderer track before Phase 2 is green on both instruction sets.** An unpinned view or projection matrix produces an image that looks plausible and is wrong, and the cost of finding that later is a day of staring at a triangle.

---

## Review corrections (2026-08-15)

Applied after `/speckit-analyze` and the reviews that followed. Recorded so a reader knows these were deliberate, not drift.

| Finding | Change |
|---|---|
| **Extraction was placed at the wrong layer, twice** — first in the game project, then briefly proposed for a framework module | Fixed at the source: [09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md) was written and accepted, naming the layers and the rule that the simulation calls **down** into engine services. Extraction is now `World::ExtractRenderScene` (L5 → L3), matching `UPrimitiveComponent` → `FScene`. The game keeps only game rules: a drawable mark and `CurrentViewpoint`. **T007, T015-T020a/b** (T020 since split) rewritten; ADR-0009 option **B4** replaces B3, with a correction note in the ADR |
| Spec listed "target coordinate convention" as an engine-owned entity | Removed from `spec.md`; the R1 correction had already deleted the type it named |
| **Withdrawn** — a task was added to move the triangle shaders into `Engine/Shaders/`, reading FR-020's "graphics resources" as covering content | **Reversed.** The shaders are project content and stay in `Projects/Sandbox/Content/Shaders/`. `Engine/Shaders/README.md` already records that rule, and the shader has lived under the project since the commit that created it. FR-020 was the thing that was wrong, and is now scoped to graphics *code and contracts*; content is what a project is supposed to own. The real coupling — the engine's sample-drawing code naming a project-authored shader — is the last of the built-in-triangle arrangement, is named in `plan.md` and T041, and is removed by the asset feature, not by relocating content into the engine |
| Phase 4 claimed independence but its test extended a Phase 3 file | **T034** rewritten onto its own `TransformSettleTests.cpp`, reading through `World::GetWorldMatrix` with no snapshot |
| FR-017 requires the drop count observable to diagnostics; nothing emitted it | **T020a** carries the emission and its assertion |
| SC-007 named a validation layer the project does not have | SC-007 rewritten to what is measurable; **T043** carries the resource-count half |
| SC-003 claimed "zero allocations", which no test measured | SC-003 rewritten to capacity stability; **T010** states it is what SC-003 measures |
| US3 required matching depth ordering with no depth buffer in scope | Criterion narrowed to on-screen placement, with the reason recorded in the spec |
| Running `RenderCoreTests` on device had no script | **T013** added; T014 now runs through it |
| FR-023 was checked by reading a manifest by hand | **T042** added, extending the boundary gate |
| `kMaxItems` duplicated in `Renderer` with nothing binding them | `static_assert` folded into **T027** |
| FR-005's validity window rested on an untested ordering | Render-after-Extract assertion folded into **T033** |
| FR-019's no-GPU case relied on the Phase 8 sweep | **T030** added |
| Spec assumptions still described the spikes as pending | Rewritten to record both outcomes |
| FR-018's zero-extent path was untested | Case folded into **T011** |
