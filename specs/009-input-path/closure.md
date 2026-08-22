# Closure: Input Path

**Feature**: 009-input-path
**Closed**: 2026-08-22
**Authority**: no ADR. [research R1](research.md#r1) closes spec FR-022 in the
negative with four pieces of evidence, and the Constitution Check in
[plan.md](plan.md#constitution-check) records the principle-by-principle result.
Nothing during implementation required widening a public contract or opening a
new foundation include boundary, so the negative held and no ADR was raised.

---

## What shipped

The engine is interactive. What the player does at the keyboard and mouse
reaches the game, once per frame, as a value the session commits — and it does
so without an action, a binding, a mapping, or a configuration layer anywhere in
the engine.

- **`Engine/Source/Programs/Launcher/Private/FoundationHost`** (the private
  host, and the only place any of this is visible):
  - `InputSampleAssembler.h` — the whole of the feature's rules as a pure,
    device-free type. `DeviceReading` carries no foundation type at all;
    `MakeHeldMask` treats any **non-zero** polled value as held exactly once;
    `Assemble` derives `pressed`/`released` against the assembler's **own**
    previous published mask, derives the pointer delta from consecutive
    positions, maps the two wheel flags to a `scrollDelta` direction, and
    advances `sampleSequence` by exactly one per published sample.
    `Interrupt()` and the `Baseline` phase implement the release-everything and
    no-press-on-resume rules.
  - `ForgeInputSource.h` — the authored binding table as a text literal, naming
    all eighteen upstream inputs by **string**. Registers from `Init` on every
    session (the foundation clears its custom-binding table on every
    `platformInitInput`, including the device-reset cycle this host survives),
    re-resolves every enum immediately, and returns the resolved count so a
    silent zero is visible.
  - `JetEngineApp.cpp` — owns one `ForgeInputSource` and one
    `InputSampleAssembler` on the long-lived host object; polls, assembles, and
    passes the sample to `runtime_->Tick`; records `Input.Bindings` and
    `Input.Interrupt` into the lifecycle report; calls `Interrupt()` on every
    path it already classifies as a reload reason; and suppresses device polling
    while the automation **capture** option is on, gated on the runtime option
    rather than the build configuration.
- **`Engine/Source/Runtime/EngineRuntime`** (L4): a committed
  `Application::InputSnapshot` member on `Impl`, assigned **by value** during
  `FramePhase::Input` before any game update, with `GameUpdateContext.input`
  pointing at the member rather than at the caller's argument.
  `EngineRuntime::CurrentInput()` returns a const reference to it, and the free
  `SessionInput(EngineRuntime&)` in `IGameInstance.h` reaches it from a game
  module that cannot include `EngineRuntime.h` — the same shape `SessionObjects`
  and `SessionClasses` already use.
- **`Projects/Sandbox`** (L7): accumulated yaw, pitch (clamped so the viewpoint
  cannot invert), and position on `SandboxGameInstance`, accumulated from the
  snapshot during `OnTick`, with `SetLocalTransform` called **only** when the
  frame's accumulated change is non-zero — so a frame with no input performs no
  world write at all. This is the consumer, and it is also the proof that the
  engine interprets none of it: every rule about what a button *means* lives
  here.
- **`Engine/Source/Runtime/Application/Public/InputSnapshot.h`**: comments only.
  The struct's shape is byte-for-byte what it was before this feature.
- **One build-manifest entry** adding three test sources to targets that already
  existed.

**No new build target.** `git diff 92b67db..HEAD -- Scripts/Build/Windows/JetEngineBuild.psd1`
adds source-file entries to `JetEngineTests`, `JetEngineRuntimeTests`, and
`FoundationHostTests` and nothing else — no target, no include path, no
reference.

**Nothing under `Engine/Source/Runtime/World/`, `RenderCore/`, `Renderer/`, or
`ObjectRuntime/` changed.** The 009 diff touches 23 files and lists none of
those directories.

---

## Verification record

Every count below was observed on 2026-08-22 on the tree at the tip of
`009-input-path`.

| Leg | Result |
|---|---|
| `JetEngineSandboxFoundationHostTests` (the rules, headless) | 30/30 in Debug, Release, Automation |
| `JetEngineSandboxRuntimeTests` (commitment, phase order) | 51/51 Debug and Automation; 40/40 Release |
| `JetEngineSandboxTests` (the consumer) | 71/71 Debug and Automation; 60/60 Release |
| `ObjectRuntimeTests` / `WorldTests` / `RenderCoreTests` / `RendererTests` | 38/38, 39/39, 9/9, 5/5 in all three |
| `HeadlessHostTests` / `JetEngineSandboxForgeBackendTests` | 5/5, 9/9 in all three |
| `SandboxPublicContractCompile` | compiles and exits 0 in all three |
| `verify-foundation-boundary.ps1 -RunFixtureTests` | passed, fixtures and production scan |
| `verify-world-vocabulary.ps1 -RunFixtureTests` | passed, fixtures and 4 roots / 44 files |
| `run-entry-lifecycle-validation.ps1` | `Complete entry/lifecycle validation matrix passed` |
| `render-surface-reload.ps1` | all five `[PASS]` lines, 20 cycles, 21 surface generations |
| Android arm64-v8a Debug and Release | both `BUILD SUCCESSFUL`; APKs 9,804,953 and 7,601,281 bytes |

**The pre-feature comparison was a real run, not a recollection.** The merge
base `cd56f03` was checked out into a separate worktree, built, and
`render-surface-reload.ps1` run there. Both compared payloads are byte-identical
between that run and the feature tip:

- `Sandbox.MarkerEntity`: `worldId=1;entityWorld=1;entityIndex=0;entityGeneration=1;alive=1;tx=2.500000;ty=-3.250000;tz=4.750000;rx=0.000000;ry=0.000000;rz=0.186403;rw=0.982473;sx=2.000000;sy=3.000000;sz=0.500000;w30=2.500000;w31=-3.250000;w32=4.750000`
- `Sandbox.SceneEntities`: `firstIndex=1;firstGeneration=1;firstDrawable=1;fx=-0.200000;fy=0.300000;fz=3.000000;secondIndex=2;secondGeneration=1;secondDrawable=1;sx=0.300000;sy=-0.400000;sz=6.000000`

**The binding names were confirmed at runtime, not only read.** Two Automation
runs recorded `Input.Bindings resolved=18;expected=18`, and the
`--inject-device-reset` run recorded it **again** in session generation 2 after
the foundation cleared and rebuilt its custom-binding table. That second line is
the register-every-`Init` decision under test on exactly the path a
register-once-per-process design would have failed silently.

---

## What was deferred, and why

### The two device legs — deferred, not passed

**T051 — `android-surface-resume.ps1` on hardware: DEFERRED.** `adb devices`
reports an empty device list. No ARM64 hardware was attached at any point in
this session. The script was not run, nothing stands in for it, and it is **not**
recorded as passed.

**T052 — the finger-drag comparison on hardware: DEFERRED.** Same reason. It is
**not** recorded as passed.

What *was* done for the phone: both configurations cross-compiled and linked for
`arm64-v8a` with the input path in place (T050, required for completion and
done), and the touch-fed signals were confirmed against the pinned foundation
source (T049, recorded as research Appendix A.7).

### The interactive desktop leg — partially deferred

**T025's automated half passed** and is recorded there. Its interactive half —
a person holding a movement key and watching the two triangles shift — was not
executed, because it needs a person at the keyboard. T024a is the mechanical
substitute and does pass: through a real session, one tick carrying `W` leaves
the viewpoint entity's world matrix already moved by the end of that same tick,
which is SC-007's measurable form. Quickstart step 7 is the same leg and is
likewise not executed.

### T006 — not applicable, and recorded as such

`JetEngineAndroidBuild.psd1` declares no `FoundationHostTests`,
`JetEngineTests`, or `JetEngineRuntimeTests` target. Adding the three test
sources there would have meant **creating three build targets**, which the task
list forbids outright. No manifest edit was made. The Android manifest therefore
carries the production input path (through `JetEngineSandbox`) but not the host
test targets, which run on Windows only.

---

## Two findings recorded rather than papered over

### 1. Touch does not feed the primary button (upstream gap)

`MOUSE_X`/`MOUSE_Y` **are** fed from touch on Android — `TouchInput.h` writes
the primary touch position into `gCursorPos` and `AndroidInput.cpp` copies it
into those two inputs every frame. `MOUSE_1` is **not**: its only Android write
sits inside the `AINPUT_SOURCE_MOUSE` branch, and it appears nowhere in
`TouchInput.h`. A finger down therefore moves the pointer and leaves
`InputButton::MouseLeft` clear. The foundation's own `pt_down` binding has the
identical hole, so this is upstream behaviour, not a JetEngine mapping error.

The sample game gates pointer look behind `MouseLeft`, so under this pinned
foundation a drag turns the view on the desktop and would not turn it on the
phone. Research A.5 offered two ways out and the **recorded-gap** branch was
taken deliberately: ungating would regress the desktop feel in exchange for a
phone leg no attached hardware can confirm either way; a platform-conditional
gate inside the game is forbidden by FR-017, SC-009, and contract C14 and is
mechanically checked by T058; and feeding `MOUSE_1` from touch inside
`ForgeInputSource.h` is impossible through the binding interface, which exposes
no touch-down signal — reaching `TouchInput.h` would open a new foundation
include boundary, which FR-022 makes an architecture change rather than an
implementation detail.

The pointer half of FR-017 is fed and derived correctly. The primary-button half
needs either a foundation change or a touch-down signal added to the interface.
Recorded in research Appendix A.7 and inherited by T052.

### 2. The capture-suppression negative control did not work

T057's positive result is solid: with a cursor driver making 4,604 verified
moves during the reload run and 4,678 during the capture run — logged from
`GetCursorPos` so the motion is evidenced, not asserted — the reload payloads
were unchanged and the capture PNG, **deleted before the run so it had to be
regenerated**, came back with SHA-256
`730313f390f86d8f09d91d1d5bc3bbcf4bafb46e7f63c16ccfce4e75ca5844ea`, identical to
the baseline, with `MatchingTrianglePixels 3540` against the reference image.

The **negative** control failed to discriminate. With the `SampleDevice` early
return temporarily removed and Automation rebuilt, the capture was rerun twice —
once under plain cursor motion, once under a genuine drag with the left button
held for the whole run (3,339 logged moves) — and **both produced the identical
hash**. The synthetic pointer input is evidently not reaching the application
under this harness, which launches the process without foregrounding its window
and captures within the first four ticks. So the measurement does not establish
that the suppression is what kept the frame stable, and this closure does not
claim it does.

What does establish the suppression is narrower and stated as such: the gate at
`JetEngineApp.cpp:437` returns a zeroed `DeviceReading` whenever the runtime
capture option is on; `InputSampleAssemblerTests` proves a zeroed reading
publishes a snapshot with nothing held and zero deltas while still advancing the
sequence; and `SandboxInputSteeringTests` proves a zero snapshot performs no
world write at all. The source was restored, Automation rebuilt, and the
restored line re-verified in place.

---

## Deviations from the planning artifacts

**R6 was corrected during T001 and the correction changed the implementation.**
R6 said to register the binding table once per process behind host state that
survives a device reset. The pinned source says the foundation *clears* the
custom-binding table on every `platformInitInput`, which runs before
`IApp::Init` on first start and again on the reset cycle. Registering once per
process would have left the host holding `InputEnum` values naming the
**foundation's own** bindings — `MouseLeft` would have read `look_x` — a worse
defect than the doubling R6 set out to prevent, on a path this repository
deliberately tests with `-InjectDeviceReset`. The implementation registers from
`Init` every time and re-resolves immediately. R6's second half is untouched and
still required: any non-zero polled value means held, so no single mistake can
produce a wrong reading. Recorded as research Appendix A.4.

**The FoundationHost test binary has a fourth Device Guard rename.** It ships as
`JetEngineSandboxFoundationHostTests.exe`, not `FoundationHostTests.exe`. The
quickstart's path note lists three renames and should list four.

**`BuildJetEngineAndroid.ps1` builds one configuration per invocation.**
Quickstart step 8 shows a single invocation and says to expect Debug and
Release; it takes two, with `-Configuration Release` for the second.

**Quickstart step 5 lists `SandboxPublicContractCompile.exe` among the suites to
run.** It is a compile-time guard: it prints nothing and its assertions are
checked by the compiler, so a reader expecting a pass line finds an empty output
and cannot tell a pass from a silent failure. Its exit code is the only signal.

---

## Notes for the next reader

- **Do not "simplify" `previousHeld_` into `inputGetLastValue`.** The assembler's
  previous mask is deliberately its own. The foundation's previous-value store
  is stepped by a loop whose cadence differs from this host's whenever a frame is
  skipped, and the collapsed-edge case in `InputSampleAssemblerTests` is the case
  that fails if someone makes that change.
- **Do not "tidy" `MakeHeldMask` back to `== 1.0f`.** A doubly-registered binding
  polls 2.0, and the mask test drives exactly that value.
- **Do not take the platform pointer delta.** Android writes `MOUSE_DX`/`MOUSE_DY`
  to zero every frame and never sets them; the defect would surface only on
  hardware. The derived delta is the one rule that works on both platforms.
- **`InputSnapshot`'s shape is pinned.** `SandboxPublicContractCompile.cpp`
  fails to compile if the size, the field types, or `InputButton::Count` move.
  That is intentional: widening the public snapshot is an architecture change
  under FR-022, not an implementation detail.
- **There is deliberately no mapping layer.** No action, no binding, no
  configuration. Deciding what a button *means* is a game decision, made in the
  game's own source. Adding one to the engine is an architecture change.

---

## Open

- T051 and T052, the two device legs, when ARM64 hardware is available. The
  Release APK from T050 is the artifact to run.
- The `MOUSE_1`-from-touch gap, which needs a foundation change or a touch-down
  signal on the interface. T052 cannot pass as written until it is closed.
- A capture-suppression negative control that actually discriminates, if the
  claim is ever to rest on a differential measurement rather than on the three
  narrower facts above.
