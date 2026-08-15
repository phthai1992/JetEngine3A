# Quickstart: Depth Buffer and Reverse-Z

**Feature**: 007-depth-reverse-z

How to validate this feature end to end. Type details live in
[contracts/](contracts/depth-boundary-contract.md) and
[data-model.md](data-model.md); this is the run guide.

Steps 1–3 need no GPU. Steps 4–6 need a real device.

## Prerequisites

- Windows 10+ with the pinned MSVC toolset, for everything.
- For the Android legs: the opt-in prerequisites under `Scripts/Build/Android/`
  and **ARM64 silicon** — the 006/005 deferral rule is inherited unchanged.

## 1. Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts\Build\Windows\GenerateJetEngineSolution.ps1
```

No new target should appear — this feature adds zero build targets. Build
Debug, Release, and Automation.

## 2. The projection half — headless, no GPU

```powershell
Build\TestRun\RenderCoreTests.exe
```

Expect:

- **The reverse-Z pin**: a point at the near plane projects to NDC depth 1 and
  a point at the far plane to NDC depth 0, asserted through the matrix against
  the algebra in research R1 — never against the function's own output.
- **Recomputed expectations**: the hand-computed matrix matches; only the two
  Z-column cells differ from the 006 values; X/Y framing cells are identical.
- **Rejections unchanged**: every degenerate input from 006 — non-finite or
  non-positive FOV or aspect, inverted depth range — still returns identity.

The same executable must pass on Android arm64 (SSE/NEON parity).

## 3. The comparison half and the pair — headless, no GPU

```powershell
Build\TestRun\ForgeBackendTests.exe
Build\TestRun\RendererTests.exe
Build\TestRun\JetEngineRuntimeTests.exe
Build\TestRun\HeadlessHostTests.exe
```

Expect:

- **ForgeBackend pins** (private-aware, the one place allowed to look): an
  opted-in pipeline's depth state uses GreaterEqual; the depth clear value is
  0; a colour-only pipeline produces exactly today's pipeline description.
- **The decisive two-order test**: two items at different view depths,
  described in both orders, record identical command streams; the clear
  carries the frame's depth target.
- **Nothing regresses**: the extraction, phase-order, lifecycle, and headless
  suites pass **unmodified in intent** — only `ICommandList` double signatures
  changed (research R4). The headless host still completes frames with an
  invalid depth handle: that is FR-007 passing, not a gap.

## 4. On screen — Windows

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\render-surface-reload.ps1
```

The two triangles now **overlap at distinct depths**. Expect the
hand-computed nearer item visible where they overlap — record which one that
is beside the re-captured `windows-visual-reference.png`. Resize the window:
same occlusion at the new extent. 20 surface generations: byte-identical
payloads, no growth in live rendering resources — the depth target must join
the per-generation accounting (research risk 1).

A vacuous pass is the named risk: if the triangles do not actually overlap on
screen, or sit at the same depth, this step proves nothing (research risk 2).

## 5. Draw-order flip check — the mutation demonstration (review step)

Once, locally, during review of the implementing PR:

1. Flip the projection half only (`perspectiveLH_ReverseZ` → `perspectiveLH`):
   the reverse-Z pin in step 2 must fail.
2. Flip the comparison half only (GreaterEqual → LessEqual): the ForgeBackend
   pin in step 3 must fail, and on screen the far item wins.
3. Revert both. This is SC-007's demonstration; nothing ships from this step.

## 6. On screen — Android

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\android-world-tests.ps1 -DeviceSerial <serial> -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Integration\android-surface-resume.ps1 -DeviceSerial <serial>
```

Expect the same occlusion as the Windows reference — same entity wins the
overlap. After surface loss and recreation, occlusion is unchanged. Record
`NativeArm64Silicon`; if `False`, the leg is **deferred**, never passed.

## 7. Architecture gates

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-world-vocabulary.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-foundation-boundary.ps1 -RequireProductionEntry
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-forge-math-governance.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests\Architecture\verify-generated-output.ps1
```

All unchanged and all green — this feature adds no module, no edge, and no
manifest entry, so any gate failure means something leaked that should not
exist.

## 8. The structural outcome

```powershell
Select-String -Path Engine\Source\Runtime\GraphicsRHI\Public\*.h -Pattern 'GEQUAL|GreaterEqual|D32|ReverseZ|reverse'
```

Expect **zero** matches: the convention and the format appear in no public
contract. That absence is the point — no consumer can select or observe the
depth convention, so no consumer can ever disagree with it.
