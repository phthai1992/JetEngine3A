---

description: "Task list for 007-depth-reverse-z"
---

# Tasks: Depth Buffer and Reverse-Z

**Input**: Design documents from `/specs/007-depth-reverse-z/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/depth-boundary-contract.md), [quickstart.md](quickstart.md)

**Authority**: [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md), accepted 2026-08-15.

**Tests**: Included and non-optional. Constitution principle VI requires proportional automated verification in the same contribution, and the convention-pin tests are the mechanism that keeps the two halves of reverse-Z from flipping apart (research R5).

**No task may reopen the ADR's settled questions**: the depth buffer is device-owned with the surface (A2), the convention is reverse-Z with a fixed clear value and a non-public compare function (B2), and the public surface is two pipeline booleans plus a defaulted clear parameter and a borrowed frame handle (C2). The convention lives in `RenderCore` (projection) and `ForgeBackend/Private` (compare/clear) and nowhere else.

**This feature adds no build target and no dependency edge.** Both authored manifests are untouched; any manifest diff in review is a defect.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel — different files, no dependency on an incomplete task
- **[Story]**: `[US1]`…`[US4]`, mapping to the user stories in [spec.md](spec.md)

## Path Conventions

Native engine modules under `Engine/Source/Runtime/<Module>/{Public,Private,Tests}`. Generated `.sln`/`.vcxproj` are output, never edited.

---

## Phase 1: Setup

**Purpose**: There is nothing to set up — recorded so its absence is read as deliberate, not as an oversight.

- [X] T001 Regenerate the Windows solution with `Scripts/Build/Windows/GenerateJetEngineSolution.ps1` and confirm the target list is unchanged — this feature adds no module, no test target, and no manifest entry (Constitution VII guard)

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: The projection half of the convention, and the contract widening every story builds on. Needs no GPU.

**⚠️ Recompute expectations from research R1's algebra — never by running the function and pasting its output.**

- [X] T002 Switch `MakePerspective` from `perspectiveLH` to `perspectiveLH_ReverseZ` in `Engine/Source/Runtime/RenderCore/Private/ViewMatrices.cpp`, keeping the signature, the R1 vertical-FOV/inverse-aspect conversion, and every rejection rule byte-identical; update the function comment in `Public/ViewMatrices.h` to the contract wording (near → 1, far → 0, precision-at-distance rationale)
- [X] T003 Recompute every hand-computed expectation in `Engine/Source/Runtime/RenderCore/Tests/ViewMatrixConventionTests.cpp` from the research R1 algebra — only the two Z-column cells change from the 006 values, and the test asserts that X/Y framing cells are identical to before — and add the **projection convention pin**: a point at the near plane projects to NDC depth 1 and a point at the far plane to NDC depth 0, asserted through the matrix (research R5 half 1)
- [X] T004 Run `RenderCoreTests` on Windows in Debug, Release, and Automation
- [X] T005 Widen the public contract per [contracts/depth-boundary-contract.md](contracts/depth-boundary-contract.md): add the borrowed `depthTarget` handle to `Engine/Source/Runtime/GraphicsRHI/Public/FrameContext.h` with `IsValid()` unchanged, add the defaulted depth parameter to `ClearRenderTarget` in `Public/ICommandList.h` with the fixed-clear-value comment, and add `depthTest`/`depthWrite` (both `false`) to `GraphicsPipelineDesc` in `Public/GraphicsTypes.h` with `IsValid()` unchanged
- [X] T006 Update all seven `ICommandList` implementations to the new `ClearRenderTarget` signature per the research R4 table — `ForgeBackend/Private/ForgeCommandList.{h,cpp}` (signature only in this task; translation is T008), `Engine/Tests/NullGraphicsDevice.h`, `Renderer/Tests/SceneRendererTests.cpp`, and the four doubles in `EngineRuntime/Tests/{FramePhaseOrderTests,LifecycleObserverTests,RenderSurfaceLifecycleTests,RenderExtractionTests}.cpp` — then run every existing test executable on Windows: zero behavioural delta is the assertion, because the defaults make this change invisible

**Checkpoint**: The projection maps near → 1 / far → 0 and is pinned; the contract carries depth; nothing else has changed and every 006 test still passes.

---

## Phase 3: User Story 1 — Near things hide far things (Priority: P1) 🎯 MVP

**Goal**: Overlapping opaque items resolve by distance from the viewpoint, not by description order.

**Independent test**: Two overlapping items at different view depths, described in both orders, record identical command streams headlessly; a real frame shows the nearer item where they overlap.

- [X] T007 [US1] Create the depth target beside the swapchain in `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp`: `addRenderTarget` after the swapchain succeeds in `LoadRenderSurface` (surface extent, private 32-bit float depth format, `mStartState = RESOURCE_STATE_DEPTH_WRITE`, clear value 0 — no per-frame barrier per research R2), destroy it in `UnloadRenderSurface` before the swapchain under the existing `waitQueueIdle`, destroy it on the late-failure path too, and add it to the per-generation resource accounting the reload gate reads (research risk 1)
- [X] T008 [US1] Issue the depth handle and translate bind/clear in `ForgeGraphicsDevice.cpp` and `ForgeCommandList.{h,cpp}`: `AcquireFrame` sets `FrameContext::depthTarget` (a `RenderTargetHandle` carrying the surface generation, distinct index namespace from colour) and passes the depth `RenderTarget*` through `ForgeCommandList::Begin`; `SetRenderTarget` and `ClearRenderTarget` fill `BindRenderTargetsDesc::mDepthStencil` with `LOAD_ACTION_LOAD`/`LOAD_ACTION_CLEAR` and clear value 0 when the frame carries depth, and leave it empty — today's exact behaviour — when it does not
- [X] T009 [US1] Honour the pipeline booleans in `ForgeGraphicsDevice.cpp` `CreateGraphicsPipeline`: when `depthTest || depthWrite`, fill `DepthStateDesc{mDepthTest, mDepthWrite, CMP_GEQUAL}` into `pDepthState` and set `mDepthStencilFormat` to the private depth format; when both are false, emit exactly today's `PipelineDesc` (research R3)
- [X] T010 [P] [US1] Extend `Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingContractTests.cpp` (private-aware, the one place allowed to look): the **comparison convention pin** — an opted-in pipeline's depth state uses GreaterEqual and the depth clear value is 0 (research R5 half 2); a colour-only pipeline produces a `PipelineDesc` with null `pDepthState` and unset depth format; the depth target exists per loaded generation and is destroyed with it
- [X] T011 [US1] Opt `SceneRenderer` in, in `Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp`: set `depthTest = true` and `depthWrite = true` on the pipeline description, and pass `frame.depthTarget` to `ClearRenderTarget` so colour and depth clear together
- [X] T012 [US1] Extend `Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp`: `RecordingCommandList` records the depth handle passed to the clear; the **decisive two-order test** — the same two items at different view depths, described in both orders, produce identical recorded command streams, and the clear carries the frame's depth target (research R5 half 3, headless part)

**Checkpoint**: Depth resolves overlap in the recorded stream. This alone is the MVP.

---

## Phase 4: User Story 2 — Everything that worked keeps working (Priority: P1)

**Goal**: No game-facing change, no headless regression, no colour-only behaviour change — certified, not assumed.

**Independent test**: Every pre-existing suite passes; the sample project compiles untouched; public headers contain no trace of the convention.

- [X] T013 [P] [US2] Extend `Engine/Tests/HeadlessHostSmokeTests.cpp` with the explicit FR-007 assertion: the no-GPU host completes frames and shuts down with `FrameContext::depthTarget` invalid, and `NullGraphicsDevice::AcquireFrame` deliberately leaves it invalid — the colour-only path is the feature being tested, not a gap
- [X] T014 [US2] Run every test executable on Windows in Debug, Release, and Automation and confirm the only diffs to pre-existing test files are the T006 signature updates and the T012/T013 additions — no pre-existing assertion was weakened or rewritten in intent; confirm `Projects/Sandbox` compiles with zero source change (placements change later, in T016)
- [X] T015 [P] [US2] Verify the structural absence check from quickstart step 8 now: `Select-String` over `GraphicsRHI/Public/*.h` for `GEQUAL|GreaterEqual|D32|ReverseZ|reverse` returns zero matches — the convention and the format appear in no public contract. Recording the check in `GraphicsRHI/README.md` belongs to T024, so this task touches no file and stays safely parallel

**Checkpoint**: The widening is certified invisible everywhere nothing opted in.

---

## Phase 5: User Story 3 — Depth behaves identically on both platforms (Priority: P2)

**Goal**: The same overlapping scene shows the same occlusion on Windows and Android.

**Independent test**: Recomputed expectations pass on both instruction sets; the overlapping reference arrangement shows the same winner on both platforms.

- [X] T016 [US3] Change the sample placements in `Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp` to two triangles that **overlap on screen at distinct view depths**, keeping the asymmetric X/Y arrangement from 006 so mirroring is still catchable; hand-compute which item is nearer and record the expectation in a comment beside the placements (research risk 2 — a non-overlapping or coplanar arrangement makes the decisive test pass vacuously)
- [X] T017 [US3] Run `Tests/Integration/render-surface-reload.ps1` on Windows, re-capture `specs/007-depth-reverse-z/windows-visual-reference.png`, and verify the occlusion matches the hand-computed nearer item from T016; record beside the image which item wins and why
- [X] T018 [US3] Run `RenderCoreTests` on Android arm64 through `Tests/Integration/android-world-tests.ps1 -DeviceSerial <serial>` — the SSE/NEON parity check for the recomputed matrices; record `NativeArm64Silicon`, and if hardware is unavailable mark this leg **deferred**, never passed. **Deferred 2026-08-15**: `adb devices` lists no attached device, so no ARM64 silicon was available. `RenderCoreTests` cross-compiles and links for arm64-v8a in both Android configurations; the on-device run remains open
- [X] T019 [US3] Run the Android visual leg and compare occlusion, orientation, and framing against the T017 reference; same deferral rule without ARM64 silicon. **Deferred 2026-08-15**: no ARM64 silicon attached. The Windows reference and its hand-computed expectation are recorded in [windows-visual-reference.md](windows-visual-reference.md) for the comparison when hardware is available

**Checkpoint**: Parity is measured where hardware exists and honestly deferred where it does not.

---

## Phase 6: User Story 4 — Depth survives losing and regaining the screen (Priority: P3)

**Goal**: The new per-surface resource follows the existing lifecycle: no leak, no reset, no ordering change.

**Independent test**: Repeated surface teardown/recreation preserves the occlusion result and grows no resource count.

- [X] T020 [US4] Extend `Tests/Integration/render-surface-reload.ps1` assertions: across 20 surface generations the drawn-scene payloads remain byte-identical (now including the depth-resolved overlap), and the per-generation resource accounting — which T007 taught about the depth target — shows at most one surface's resources live at any moment
- [X] T021 [US4] Extend `Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp`: the depth-opted pipeline is recreated per surface generation exactly as before, and shutdown still releases `SceneRenderer` resources before the graphics device with depth present
- [X] T022 [US4] Run `Tests/Integration/android-surface-resume.ps1 -DeviceSerial <serial>` and confirm the same occlusion is described and drawn after recreation; same deferral rule without ARM64 silicon. **Deferred 2026-08-15**: no ARM64 silicon attached. The Windows equivalent -- 20 surface generations with byte-identical drawn-scene payloads and no resource growth -- passes, and both Android configurations cross-compile

**Checkpoint**: The feature holds under every lifecycle event that already exists.

---

## Phase 7: Polish & Cross-Cutting Concerns

- [ ] T023 Perform quickstart step 5's mutation demonstration during review: flip the projection half alone and watch T003's pin fail; flip the comparison half alone and watch T010's pin fail; revert both and record the demonstration in the review notes — this is SC-007 and nothing from it ships
- [ ] T024 [P] Update `Engine/Source/Runtime/RenderCore/README.md`, `Engine/Source/Runtime/Renderer/README.md`, and `Engine/Source/Runtime/GraphicsRHI/README.md`: the convention's two homes, the borrowed depth handle's terms, the two opt-in booleans, and the quickstart step-8 absence check as a `GraphicsRHI` review note (moved here from T015); update `Docs/Architecture/02-module-map.md` maturity notes if they name colour-only rendering
- [ ] T025 Run every architecture gate — `verify-world-vocabulary.ps1`, `verify-foundation-boundary.ps1 -RequireProductionEntry`, `verify-forge-math-governance.ps1`, `verify-generated-output.ps1` — plus every test executable in all three Windows configurations and both Android configurations
- [ ] T026 Write `specs/007-depth-reverse-z/closure.md` recording what shipped, the mutation demonstration, and any Android leg that could not run on ARM silicon as **deferred**, never as passed

---

## Dependencies

```text
Phase 1 (T001 — no-target guard)
   └─> Phase 2 (T002-T006: projection half + contract widening)
          ├─> Phase 3 (US1 — MVP: backend depth + renderer opt-in)
          │      ├─> Phase 4 (US2 — certification; T013/T015 can start after Phase 2)
          │      ├─> Phase 5 (US3 — needs something depth-resolved on screen)
          │      └─> Phase 6 (US4 — needs T007's accounting)
          └─> (T013, T015 need only Phase 2)
```

Within Phase 2: T002 → T003 → T004; T005 → T006. T002/T003 and T005/T006 are
independent pairs and may run in parallel.

Within Phase 3: T007 → T008 → T009; T010 after T009; T011 after T008; T012
after T011. Within Phase 5: T016 → T017 → T019; T018 independent after Phase 2.
Within Phase 6: T020 after T017; T021 after T011; T022 after T016.

## Parallel opportunities

- **Phase 2**: the RenderCore pair (T002-T004) and the contract pair (T005-T006) in parallel.
- **Phase 3**: T010 alongside T011/T012 once T009 lands.
- **Phase 4**: T013 and T015 in parallel, and both alongside Phase 3.
- **Phase 5**: T018 alongside T016/T017.
- **Phase 7**: T024 alongside anything.

## Implementation strategy

**MVP is Phase 1 + Phase 2 + Phase 3**: depth resolves overlap in the recorded
command stream, pinned from both halves. Everything after certifies, measures
parity, or exercises lifecycle.

**Phase 2 first, always.** The projection switch (T002-T004) is the half of the
convention with no GPU dependency; landing it first means every later
on-screen check already runs against reverse-Z, so a half-flipped state never
exists on the branch longer than one task.

**Do not write T016's placements without doing its hand-computation.** The
decisive test is only decisive if the items genuinely overlap at distinct
depths and the expected winner is recorded before the first frame is drawn —
an arrangement that happens to look right proves nothing (research risk 2).
