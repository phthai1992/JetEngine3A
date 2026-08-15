# Closure: Render Scene Boundary

**Feature**: 006-render-scene-boundary
**Closed**: 2026-08-15
**Authority**: [ADR-0009](../../Docs/Architecture/Decisions/0009-render-scene-boundary.md) (accepted, decision B4)

## What shipped

Entity data now reaches the screen through a boundary the renderer cannot see
past, and the project owns no GPU work.

- **RenderCore** (new module, L3): `RenderScene` / `RenderItem` / `RenderView`,
  the capacity-preserving `RenderSceneBuilder`, `kMaxItems = 128`, and the view
  construction helpers. `MakeViewFromWorld` uses the foundation's full inverse
  — its `affineInverse` divides by an approximate reciprocal whose ~6e-5 error
  fails the pinned round-trip epsilon under non-uniform scale, a defect the
  convention test caught before any pixel did. `MakePerspective` converts the
  conventional vertical-FOV, width-over-height form to the foundation's
  horizontal-FOV, inverse-aspect parameters (research R1) and returns identity
  for every degenerate input a minimized window can produce, including the
  non-finite aspects and planes a sign check alone would miss.
- **Renderer** (new module, L3): `SceneRenderer`, keeping the deleted
  `BuiltinTriangle`'s exact lifecycle shape. One `projection * view`
  composition per frame — pinned against a CPU-computed expectation — one
  buffer update, one constant bind, one instanced draw. `SceneConstants`
  static_asserts its array length against `RenderCore::kMaxItems`.
- **World** (L5): the drawable record — the second built-in, not a component
  system; ADR-0008's two-consumer condition stands — and
  `ExtractRenderScene`, a `const` pass appending one item per alive drawable
  entity in slot order, identifiers packed index-low/generation-high, one-way
  by contract. The world settles at the end of every `DeferredRelease` (after
  the release flush) and additionally when a world opens (see deviations).
- **EngineRuntime** (L4): owns the session's one snapshot buffer with capacity
  reserved at initialize; in `Extract` asks the game for its viewpoint once,
  guards the extent, resolves the report into matrices, runs the pass, and
  emits the builder's drop count on the diagnostic channel (FR-017). An
  invalid viewpoint leaves the identity view and an empty snapshot — a
  defined frame that draws nothing.
- **IGameInstance**: `ViewpointDesc` + `CurrentViewpoint()` — entity, field of
  view, depth range, and nothing else. The whole of a game's involvement in
  rendering beyond the drawable marks.
- **GraphicsRHI**: four narrow additions — `BufferUsage::Uniform`,
  `UpdateBuffer`, `BindConstantBuffer`, an instance count on `Draw`.
  `ForgeBackend` translates them privately per research R2: one native buffer
  per frame in flight, a descriptor set created and filled once at buffer
  creation, never updated per draw; draws always start at instance 0 because
  `SV_InstanceID` and `gl_InstanceIndex` disagree about start-instance
  offsets. The `UpdateBuffer` rejection rules live in the resource registry so
  they are testable without a live renderer.
- **Deleted**: `EngineRuntime::Private::BuiltinTriangle`, completing ADR-0007's
  removal strategy. The sample geometry moved into `Renderer/Private`; the
  triangle shaders stayed project content, their contents now applying the
  composed matrix by instance index. The remaining residue — engine sample
  code naming a project-authored shader — is recorded in `Renderer/README.md`
  and leaves with the asset path.
- **Gates**: the vocabulary gate scans `World`, `RenderCore`, and `Renderer`
  from a root list whose self-test plants a violation beneath every root and
  requires each to be rejected. The foundation-boundary gate fails on any
  RenderCore/Renderer edge to World, Framework, or a project (FR-023) and on
  any Sandbox GraphicsRHI/backend edge (SC-004); both checks were verified to
  reject planted violations before landing.

Both spikes stayed closed as resolved: no `ClipSpaceConvention` type exists
(R1), and per-item data travels in one uniform buffer per frame-in-flight with
a single instanced draw (R2).

## Verification record

- All test executables pass in Debug, Release, and Automation on Windows —
  including the new `RenderCoreTests` (8), `RendererTests` (3),
  `ExtractRenderSceneTests`, `RenderExtractionTests` (1,000-frame determinism
  against the uploaded constant bytes), `TransformSettleTests`, and the
  extended surface-lifecycle, headless, and ForgeBackend suites.
- `render-surface-reload.ps1` passes end to end on D3D12: 20 resize cycles,
  marker and drawn-scene payloads byte-identical across 20 surface
  generations, at most one surface's rendering resources live at any moment
  across 21 loads.
- The Windows visual reference (`windows-visual-reference.png`) shows the two
  asymmetric triangles at their hand-computed projected positions — X, Y-up,
  and depth scaling all verified against manual projection math.
- All four architecture gates pass, including fixture self-tests.
- All four Android native test executables cross-compile and link for
  arm64-v8a in both Android configurations through the same CMake graph.

## Deferred — honestly, not passed

No ARM64 silicon was attached during implementation. Per the inherited
feature-005 obligations, the following are recorded as **deferred**, not
passed:

| Leg | Task | What remains |
|---|---|---|
| `RenderCoreTests` on device (SSE/NEON parity for the view maths) | T014 | Run `android-world-tests.ps1 -DeviceSerial <serial>` on native ARM64; it now pushes and runs the RenderCore suite alongside the World suite and reports `NativeArm64Silicon` |
| Visual parity against the Windows reference | T037 | Compare orientation, framing, and placement of the two asymmetric triangles against `windows-visual-reference.png` |
| Surface-resume identity/placement survival on device | T044 | `android-surface-resume.ps1 -DeviceSerial <serial>` |

SC-001, SC-005, and SC-006's Android halves are open exactly to the extent of
those three legs. Everything reachable without hardware — cross-compilation,
the shared-source suites on SSE, the R1 reasoning that one projection serves
both targets — is done.

## Deviations from the planning artifacts

Recorded so a reader knows these were deliberate:

1. **A world is settled at open as well as per-frame.**
   `WorldContext::ApplyPendingTransition` calls `World::UpdateTransforms()`
   after begin-play. Tasks T031/T032 named only the `DeferredRelease` settle,
   but the first game update of a frame runs *before* that frame's release
   phase, and the feature-005 reload gate compares marker payloads —
   including world-matrix cells read during `OnTick` — byte-for-byte from
   tick 0. The engine taking over exactly what the removed Sandbox one-shot
   provided preserves that guarantee; `04-runtime-lifecycle.md` records it.
2. **`MakeViewFromWorld` uses `inverse`, not `affineInverse`.** The contract's
   "affine inverse" is what the function returns (an affine matrix's full
   inverse is its affine inverse); the foundation *function* of that name was
   rejected for its approximate-reciprocal division. Found by T011's
   non-uniform-scale round-trip doing precisely the job the tasks assigned it.
3. **`MakePerspective` also rejects non-finite near/far planes** — a strict
   widening of the contract's rejection set, in the same visible-failure
   spirit.
4. **SC-007's resource count is measured by proxy.** The lifecycle report
   carries only host events and game-authored diagnostics, so the script
   asserts the host's load/unload pairing (never more than one surface's
   resources live) while the 1:1 renderer-resources-per-surface relation and
   the shutdown ordering are pinned by `RenderSurfaceLifecycleTests` — the
   same measured-proxy honesty SC-003 already applies to allocations.
5. **`Renderer` carries `UsesFoundationMath=$true`** although T003 named only
   `RenderCore`; `SceneConstants` mirrors `Math::Mat4` and cannot compile
   without the gateway. Research R7's actual rule — neither module gets the
   Forge *graphics* include root — holds and is now gate-enforced.

## Follow-on work this feature deliberately left

- The three deferred Android legs above, when hardware exists.
- Depth buffering (overlapping items resolve in submission order; US3
  excludes depth ordering on purpose).
- The asset path that removes the last built-in-triangle residue.
- Direct3D 12 debug layer / Vulkan validation enablement (noted by SC-007's
  correction as its own piece of work).
