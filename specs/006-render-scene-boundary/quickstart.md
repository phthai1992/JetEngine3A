# Quickstart: Render Scene Boundary

**Feature**: 006-render-scene-boundary

How to validate this feature end to end. Details of the types live in
[contracts/](contracts/render-scene-contract.md) and
[data-model.md](data-model.md); this file is the run guide.

Steps 1-4 need no GPU and are the fastest way to know the boundary works.
Steps 5-7 need a real device.

## Prerequisites

- Windows 10+ with the pinned MSVC toolset, for everything.
- For the Android legs: the opt-in Android prerequisites under
  `Scripts/Build/Android/`, and **ARM64 silicon**. A translation-layer emulator
  reports `arm64-v8a` while running on x86_64; feature 005 closed with two
  obligations deferred for exactly this reason, and this feature inherits them.

## 1. Generate and build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Build\Windows\GenerateJetEngineSolution.ps1
```

Expect `RenderCore`, `Renderer`, `RenderCoreTests`, and `RendererTests` in the
generated solution. They are authored in `Scripts/Build/Windows/JetEngineBuild.psd1`;
if they are missing there, the generator is not the thing to fix.

Build Debug, Release, and Automation.

## 2. Snapshot and view maths — headless, no GPU

```powershell
Build\TestRun\RenderCoreTests.exe
```

Expect:

- **Builder reuse**: after the first frame, `Begin()` followed by refilling
  allocates nothing — capacity is retained. The test asserts the vector's
  capacity is unchanged across 1,000 cycles.
- **Cap behaviour**: adding 129 items accepts 128, returns `false` for the last,
  and reports `DroppedCount() == 1`. Nothing overruns and the frame does not fail.
- **`MakeViewFromWorld`**: inverting a placement with translation, rotation, **and
  non-uniform scale** round-trips within the pinned epsilon. Non-uniform scale is
  the case that separates a correct affine inverse from a transpose-based one, so
  a test without it proves nothing.
- **`MakePerspective`**: a known field of view, aspect, and depth range produces
  the expected matrix; a zero field of view, a zero aspect, an infinite or NaN
  aspect (what a zero-height or zero-size extent divides to), and an inverted
  depth range each return identity rather than a plausible wrong matrix.

The same executable must pass on Android arm64 — this is the SSE/NEON parity
check, in the same shape as the transform-convention tests from feature 003.

## 3. The extraction seam — headless, no GPU

```powershell
Build\TestRun\JetEngineRuntimeTests.exe
```

Expect:

- The extraction pass runs **exactly once per frame**, and only in the `Extract`
  phase — asserted against the phase recorder, not by counting alone.
- `CurrentViewpoint` is asked exactly once per frame; an invalid viewpoint entity
  yields a frame that draws nothing rather than an undefined view.
- Neither runs when no world is playing, and that frame's snapshot is empty.
- The world is observably unchanged by the pass: entity count, liveness,
  placements, and parent relationships all match before and after.
- Only entities marked drawable appear; marking one mid-frame during `OnTick`
  shows up in that same frame's snapshot.
- The same world state produces byte-identical snapshots over 1,000 frames, in
  the same order.
- A game that implements nothing still completes frames and shuts down.

## 4. The per-frame settle step — headless, no GPU

Still in `JetEngineRuntimeTests`, and worth running on its own because it fixes a
live defect independently of anything being drawn:

- Move an entity during `OnTick`; its item in **that same frame's** snapshot
  carries the new placement.
- Move a parent during `OnTick`; every descendant's item reflects it that frame.
- Destroy a parent during `OnTick`; surviving children appear as roots with
  correct placements, and the destroyed entity contributes no item.
- `World::UpdateTransforms()` runs **after** the release flush inside
  `DeferredRelease`, asserted through the phase recorder.

Before this feature, the only production caller was
`SandboxGameInstance::OnWorldOpening`. Confirm that call is gone.

## 5. Draw commands — no display required

```powershell
Build\TestRun\RendererTests.exe
```

Expect a snapshot of two items to produce: one constant-buffer update, one
constant-buffer bind, one pipeline bind, one vertex-buffer bind, and one draw
with an instance count of two. Zero descriptor updates per item.

Assert the composed matrix against a **CPU-computed expectation**, not against
itself. Nothing in JetEngine currently pins the shader-side multiplication order —
the existing triangle shader does no transformation at all — so an inverted
multiply will look plausible and be wrong.

## 6. On screen — Windows

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\render-surface-reload.ps1
```

Expect two triangles at visibly different positions, and `Status: Passed`. Resize
the window: the world, its entity identities, and their placements are unchanged
and drawing continues.

Place the two entities **asymmetrically** — different X and different Y — so a
mirrored or inverted result cannot pass. A symmetric arrangement would hide
exactly the class of defect step 7 exists to catch.

## 7. On screen — Android

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\android-world-tests.ps1 -DeviceSerial <serial> -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\android-surface-resume.ps1 -DeviceSerial <serial>
```

Expect the same two triangles in the **same orientation and framing** as Windows.
This is the payoff of research R1: the pinned Forge normalizes the Y-axis
difference inside its Vulkan backend, so one projection matrix is correct on both.
If Android renders vertically mirrored, that normalization is the first thing to
check — not the projection maths.

After a surface loss and recreation, the same entity identities and placements
must be described and drawn.

Record `NativeArm64Silicon` from the first script. If it is `False`, the leg did
not run on ARM silicon and must be reported as **deferred** in this feature's
closure, not as passed.

## 8. Architecture gates

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-world-vocabulary.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-foundation-boundary.ps1 -RequireProductionEntry
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-forge-math-governance.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-generated-output.ps1
```

The vocabulary gate must now scan `RenderCore` and `Renderer` as well as `World`,
and must fail if reserved gameplay vocabulary enters them. Verify that by
temporarily adding a fixture, not by trusting the scan root list.

## 9. The structural outcome

The point of the whole feature:

```powershell
Select-String -Path Projects\Sandbox\Source\**\*.cpp, Projects\Sandbox\Source\**\*.h `
              -Pattern 'IGraphicsDevice|FrameContext|ICommandList|RenderSurfaceDesc'
```

Expect **zero** matches. If the project still names a graphics contract for
ordinary lifecycle or drawing, the boundary this feature exists to build is not
finished, whatever the screen shows.
