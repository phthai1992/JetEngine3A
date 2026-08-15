# Implementation Plan: Depth Buffer and Reverse-Z

**Branch**: `007-depth-reverse-z` | **Date**: 2026-08-15 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/007-depth-reverse-z/spec.md`

## Summary

Implement accepted [ADR-0010](../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md):
the render surface gains a device-owned depth buffer, and the engine adopts
reverse-Z as its one depth convention, so overlapping opaque items resolve by
distance from the viewpoint instead of by description order.

Everything lands at L3 per [09-runtime-layers.md](../../Docs/Architecture/09-runtime-layers.md);
no module above L3 changes. `ForgeBackend` creates one depth target beside the
swapchain in `LoadRenderSurface` and destroys it in `UnloadRenderSurface`;
`FrameContext` lends it through a new borrowed `depthTarget` handle.
`ICommandList::ClearRenderTarget` gains a defaulted depth parameter whose clear
value is not caller-selectable; `SetRenderTarget` binds depth beside colour when
the frame carries one. `GraphicsPipelineDesc` gains `depthTest` and
`depthWrite`, both defaulting to `false`, so every existing description stays
valid and colour-only. `RenderCore::MakePerspective` switches to
`perspectiveLH_ReverseZ` — same signature, same R1 conversion, same rejections;
near now maps to 1 and far to 0 — and `ForgeBackend` privately sets compare
GreaterEqual, depth clear 0, and a 32-bit float depth format. `SceneRenderer`
opts into both depth flags and clears colour and depth together. The game
contract is untouched; the sample project changes only entity placements, to an
overlapping arrangement that makes occlusion visible.

The convention lives in exactly two places — the projection in `RenderCore` and
the compare/clear translation in `ForgeBackend/Private` — and each half is
pinned by its own test, so neither can flip alone (research R5).

## Technical Context

**Language/Version**: C++17 (MSVC v142 on Windows; NDK clang, arm64-v8a on Android — both authored build generators, unchanged by this feature)

**Primary Dependencies**: existing modules only — `RenderCore`, `Renderer`, `GraphicsRHI`, `ForgeBackend`, and their test targets. No new module, no new build target, no new third-party dependency, no shader change.

**Storage**: one GPU depth target per loaded surface generation, sized to the surface extent, owned by the device beside the swapchain. Nothing is serialized.

**Testing**: `JET_TEST`/`JET_CHECK`; recomputed expectations in `ViewMatrixConventionTests`; the two-order draw test in `SceneRendererTests`; the compare/clear pin in `ForgeBackend` private-aware tests; existing `RenderSurfaceLifecycleTests`, `HeadlessHostSmokeTests`, and `Tests/Integration/render-surface-reload.ps1` unchanged in intent; the seven `ICommandList` implementations tracked by research R4.

**Target Platform**: Windows 10+ (D3D12) and Android arm64 (Vulkan). Depth behaviour must be identical; the Android device legs inherit the 006 hardware-deferral rule.

**Project Type**: native engine runtime modules inside the authored, generated build graph — no manifest change.

**Performance Goals**: no new per-frame CPU work beyond one extra field in the bind/clear structures the backend already fills; depth clear rides the existing render-pass load action, not a separate command.

**Constraints**: single-threaded frame thread. The depth convention appears in no public type; the depth format appears in no public type; the clear value is not a caller parameter. A frame with an invalid `depthTarget` must behave byte-for-byte as today (headless double, colour-only pipelines). Coplanar items stay order-resolved and no claim is made otherwise.

**Scale/Scope**: four public headers touched — three contract changes (`FrameContext`, `ICommandList`, `GraphicsTypes`) and one behaviour note (`ViewMatrices.h`) — one behaviour change in `RenderCore`, one backend translation, seven `ICommandList` implementations updated (one real, six test doubles), one renderer opt-in, one sample-placement change, one visual reference re-captured.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Check | Status |
|---|---|---|
| I — Dependencies flow toward the Engine | No dependency edge is added or removed anywhere. All changes stay inside existing L3 modules and their tests. | **Pass** |
| II — The Forge is contained | No new Forge include site. Depth reaches the foundation only inside `ForgeBackend/Private` (`addRenderTarget`, `BindDepthTargetDesc`, `DepthStateDesc`, the depth format). The public additions are engine-owned: a borrowed handle, two booleans, a defaulted parameter. | **Pass** |
| III — Core remains foundational | `Core` is unchanged. | **Pass** |
| IV — Cross-module architecture requires an ADR | ADR-0010 accepted 2026-08-15 covers the public-contract changes, the convention, and the ownership model. This plan implements it without deviation. | **Pass** |
| V — Public contracts state ownership and lifetime | `depthTarget` documents the same borrow terms as `renderTarget`; the clear parameter documents why its value is fixed; the pipeline booleans document their defaults and that compare belongs to the convention. See [contracts/](contracts/depth-boundary-contract.md). | **Pass** |
| VI — Proportional verification | Each convention half has a named pinning test; the decisive two-order draw test covers the pair; existing suites verify non-regression; the visual reference covers the end-to-end result. | **Pass** |
| VII — Generated output is never source | No manifest change; generated projects regenerate untouched. The re-captured visual reference is a recorded test artifact, as it was in 006. | **Pass** |

## Project Structure

### Documentation (this feature)

```text
specs/007-depth-reverse-z/
├── plan.md              # This file
├── research.md          # Phase 0 — five facts, all resolved from pinned source
├── data-model.md        # Phase 1
├── quickstart.md        # Phase 1
├── contracts/
│   └── depth-boundary-contract.md
├── checklists/
│   └── requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks — not created here)
```

### Source Code (repository root)

```text
Engine/Source/Runtime/
├── GraphicsRHI/Public/
│   ├── FrameContext.h                   # + depthTarget (borrowed), IsValid unchanged
│   ├── ICommandList.h                   # ClearRenderTarget gains defaulted depth param;
│   │                                    #   SetRenderTarget binds depth when carried
│   └── GraphicsTypes.h                  # GraphicsPipelineDesc + depthTest, depthWrite
├── ForgeBackend/
│   ├── Private/ForgeGraphicsDevice.cpp  # depth target beside the swapchain; handle issue;
│   │                                    #   pipeline pDepthState + depth format when opted in
│   ├── Private/ForgeCommandList.{h,cpp} # Begin carries the depth RenderTarget*;
│   │                                    #   mDepthStencil filled on bind/clear
│   └── Tests/                           # compare-GEQUAL and clear-0 pins (private-aware)
├── RenderCore/
│   ├── Private/ViewMatrices.cpp         # perspectiveLH -> perspectiveLH_ReverseZ
│   └── Tests/ViewMatrixConventionTests.cpp  # recomputed expectations; near->1, far->0 pin
├── Renderer/
│   ├── Private/SceneRenderer.cpp        # depth flags on; clear colour+depth together
│   └── Tests/SceneRendererTests.cpp     # RecordingCommandList updated; two-order test
└── EngineRuntime/Tests/                 # three ICommandList doubles: signature update only

Engine/Tests/NullGraphicsDevice.h        # NoopCommandList signature update; depthTarget
                                         #   deliberately left invalid (colour-only path)

Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp
                                         # overlapping placements at distinct depths

Tests/Integration/render-surface-reload.ps1   # unchanged in logic; re-captured reference
specs/006-render-scene-boundary/windows-visual-reference.png  # superseded by 007's capture
```

**Structure Decision**: no new module and no manifest change — this is the
first feature since 004 that adds zero build targets. The work is a contract
widening plus a convention switch inside modules 006 created, which is why the
whole feature stays at L3 and every layer above it is untouched.

## Implementation phasing

Ordered so every step leaves Windows buildable, per `07-implementation-sequencing.md`.

| # | Step | Verified by |
|---|---|---|
| 1 | Reverse-Z in `MakePerspective`; recompute every expectation | `ViewMatrixConventionTests`: hand-computed matrix, near→1 / far→0 pin, all rejections unchanged |
| 2 | Public contract: `FrameContext.depthTarget`, `ClearRenderTarget` depth param, pipeline booleans; update all seven `ICommandList` implementations | Everything compiles; existing suites pass unchanged — the defaulted parameter and false defaults mean zero behavioural delta |
| 3 | `ForgeBackend`: depth target lifecycle beside the swapchain; handle issued into `FrameContext`; bind/clear translation | `ForgeBackend` tests: depth target exists per loaded generation and dies with it; compare-GEQUAL and clear-0 pins |
| 4 | Pipeline translation honours the booleans (`pDepthState`, depth format) | Private-aware pipeline test; colour-only pipelines produce today's `PipelineDesc` |
| 5 | `SceneRenderer` opts in: depth flags, clear colour+depth | `SceneRendererTests`: the decisive two-order test — identical recorded streams, near item wins |
| 6 | Sandbox overlapping placements; re-capture the Windows visual reference | `render-surface-reload.ps1` end to end; occlusion matches the hand-computed nearer item |
| 7 | Full sweep: all suites, all gates, 20 surface-recreation cycles | T-final sweep; Android legs recorded deferred without ARM64 silicon |

Steps 1–2 need no GPU. Step 2 is the wide-but-shallow one: seven signature
updates with no behaviour change, which is why it lands as one step with the
whole existing test wall as its verifier.

## Complexity Tracking

No constitution violation, no deviation from ADR-0010, and no unknown left for
implementation. One risk is named rather than hidden: the depth target is a
second per-surface resource whose barrier/state handling lives in the same
private acquire/submit path as the colour barrier; research R2 records the
state model so the implementing task does not improvise it.
