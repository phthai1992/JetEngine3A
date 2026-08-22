# Quickstart: Input Path

**Feature**: 009-input-path | **Date**: 2026-08-22 | **Plan**: [plan.md](plan.md)

How to run and verify the feature end to end. Every step states what to expect, so
a reader can tell a pass from a pass-shaped absence of evidence.

> **Path note, inherited from feature 008's closure**: the generated Windows
> solution writes to `Binaries\Win64\<Configuration>\`, and the generator's Device
> Guard mapping renames three targets there — `JetEngineTests` →
> `JetEngineSandboxTests`, `JetEngineRuntimeTests` → `JetEngineSandboxRuntimeTests`,
> `ForgeBackendTests` → `JetEngineSandboxForgeBackendTests`. `Build\TestRun\`
> holds stale binaries and is not the output location.

---

## 0. Prerequisites

```powershell
git submodule update --init --recursive
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1
```

Expect a report with no missing prerequisite. Android additionally needs
`Scripts/Build/Android/VerifyAndroidPrerequisites.ps1` to pass.

---

## 1. Generate and build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
```

Expect the solution to regenerate with **no new target** — this feature adds
source files to existing targets and nothing else. Build Debug, Release, and
Automation; expect all three to succeed.

---

## 2. The rules, with no device attached — the bulk of the feature

```powershell
Binaries\Win64\Debug\FoundationHostTests.exe
```

Expect the pre-existing lifecycle-policy cases **plus** the assembler cases, all
passing, with no window and no device. These are the cases that carry stories 2,
3, and 4:

| What it drives | Expect |
|---|---|
| Up, down, down, down, up, up | Exactly one press edge, exactly one release edge, held on the three middle samples |
| Down and up inside one interval | Press **and** release in the same sample, `down` clear |
| 100 press-and-release cycles | Zero missing edges, zero duplicate edges (SC-002) |
| A button held for 100 samples | Held in all 100 (SC-001) |
| Two identical consecutive readings | No edges, sequence still advanced by one |
| Pointer moved between samples | Delta equals the difference, in pixels |
| Wheel up, wheel down, neither, both | `scrollDelta` of `+1`, `-1`, `0`, `0` — a direction per frame, not a distance |
| First sample, and first after an interruption | Delta exactly zero |
| `Interrupt` with buttons held | Nothing held, release edge for each, zero deltas |
| The sample after a resume, button still held | Held reported, **no** press edge (SC-004) |
| A gap of skipped frames | No accumulated edges on resume |
| A polled value of 2.0, which a doubly-registered binding produces | Still one held button, not two — the guard that keeps the comparison off `== 1.0f` ([R6](research.md#r6)) |

A failure here is a real defect in the rules, not an environment problem — nothing
in this step depends on hardware.

---

## 3. Commitment and immutability

```powershell
Binaries\Win64\Debug\JetEngineSandboxRuntimeTests.exe
```

Expect the pre-existing suite unchanged, plus:

- a game observing, during its update, exactly the values supplied to the tick;
- a game observing **identical** values from a second reader running in a
  different phase — the viewpoint question during `Extract` — proving C10;
- the input commitment ordered before the game update in the phase trace;
- a session that has never ticked reporting the default snapshot rather than
  uninitialized values (C12).

---

## 4. The consumer

```powershell
Binaries\Win64\Debug\JetEngineSandboxTests.exe
```

Expect the sample game's steering cases: input accumulates into the viewpoint and
the viewpoint entity's transform changes; **and** the case that carries US6 — with
a zero snapshot, the game performs no world write at all, so the viewpoint's
transform and dirty state are exactly what they were.

---

## 5. Nothing that works today changed

Run every pre-existing suite and expect zero expectation changes:

```powershell
Binaries\Win64\Debug\ObjectRuntimeTests.exe
Binaries\Win64\Debug\WorldTests.exe
Binaries\Win64\Debug\RenderCoreTests.exe
Binaries\Win64\Debug\RendererTests.exe
Binaries\Win64\Debug\HeadlessHostTests.exe
Binaries\Win64\Debug\JetEngineSandboxForgeBackendTests.exe
Binaries\Win64\Debug\SandboxPublicContractCompile.exe
```

Then both architecture scans, production and fixture self-test:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests
```

Expect both to pass. `verify-foundation-boundary.ps1` is the one that proves C13:
the foundation input calls are inside the allowlisted private host and nowhere
else.

---

## 6. The gates that rest on a motionless scene

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/run-entry-lifecycle-validation.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/render-surface-reload.ps1
```

Expect `Status: Passed` from both, with the marker and scene-entity payloads
identical to the pre-feature run field for field, and the visual reference
comparison passing against the existing reference image. **This is SC-005**, and
it is the step that proves the feature bought interactivity without a regression.
Run it on a machine where you are not touching the mouse, or rely on the capture
suppression in [R10](research.md#r10) — both should give the same answer, and if
they do not, the suppression is not working.

---

## 7. See it move

```powershell
Binaries\Win64\Debug\JetEngineSandbox.exe
```

Hold a movement key and expect the two drawn triangles to shift as the viewpoint
moves; hold the primary pointer button and drag, and expect the view to turn.
Release everything and expect the image to hold still. Switch to another window
with a key held, switch back, and expect nothing to be drifting when you return —
that is C7 and C8 with your own eyes.

---

## 8. Android

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1
```

Expect Debug and Release to cross-compile and link for arm64-v8a. That is
required for completion (FR-019).

With ARM64 hardware attached, additionally:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-surface-resume.ps1 -DeviceSerial <serial>
```

and, by hand, drag a finger across the screen and confirm the view turns in the
same direction as the same drag with a mouse on the desktop, with no change to the
game's source between them — that is US5.

**Without hardware, record both device legs as deferred, never as passed.** That
rule comes from features 006 and 007 and it is not softened here.
