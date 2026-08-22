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
  - `InputFocusTracker.h` — added during the review below. Turns the
    foundation's per-frame focus *level* into the *transition* the host acts on,
    as a pure type with no foundation include, so contract C7's third trigger is
    measured headless like the other two rather than only read.
  - `JetEngineApp.cpp` — owns one `ForgeInputSource`, one
    `InputSampleAssembler`, and one `InputFocusTracker` on the long-lived host
    object; polls, assembles, and passes the sample to `runtime_->Tick`; records
    `Input.Bindings` and `Input.Interrupt` into the lifecycle report; calls
    `Interrupt()` on every path it already classifies as a reload reason and on
    every frame the application is not focused; and suppresses device polling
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
`ObjectRuntime/` changed.** `git diff --name-only cd56f03` — the merge base with
`main` — lists no path under any of those four directories, before or after the
review corrections below. (An earlier revision of this document put a file count
here as well; it did not match any base this branch actually has, so the check
above, which is the one that matters and is reproducible, replaces it.)

---

## Verification record

Every count below was observed on 2026-08-22 on the tree at the tip of
`009-input-path`. The first three rows were **re-observed after the review
corrections below**, on a tree rebuilt clean in all three configurations; the
counts they carried before those corrections were 30/30, the same runtime
numbers, and 71/71 Debug and Automation with 60/60 Release.

| Leg | Result |
|---|---|
| `JetEngineSandboxFoundationHostTests` (the rules, headless) | 34/34 in Debug, Release, Automation |
| `JetEngineSandboxRuntimeTests` (commitment, phase order) | 51/51 Debug and Automation; 40/40 Release |
| `JetEngineSandboxTests` (the consumer) | 72/72 Debug and Automation; 61/61 Release |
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

**The focus interruption was observed in a real run, not only in tests.** The
`render-surface-reload.ps1` run after the correction recorded, in one
`entry-lifecycle.json`, **20 `Input.Interrupt` events with reason `FocusLost`**
alongside the 20 `Resize` and one `Shutdown` it already produced — the scripted
resize/minimize/restore cycles drive the focus flag through the foundation, so
the new path is exercised by an existing gate rather than only by its own suite.
Both compared payloads came back byte-identical to the strings above, so
publishing an interruption on those frames changes nothing the reload gate
measures. `run-entry-lifecycle-validation.ps1` passed its whole matrix on the
same tree.

**The binding names were confirmed at runtime, not only read.** Two Automation
runs recorded `Input.Bindings resolved=18;expected=18`, and the
`--inject-device-reset` run recorded it **again** in session generation 2 after
the foundation cleared and rebuilt its custom-binding table. That second line is
the register-every-`Init` decision under test on exactly the path a
register-once-per-process design would have failed silently.

---

## Corrected after review (2026-08-22)

A review of this branch raised six findings, all resolved on the branch rather
than carried. Four are here: two changed behaviour, and each was driven by a test
confirmed failing first; two were records the corpus was missing. The other two
are records that belong to sections further down and were added there instead —
FR-004's collapsed edge under "What was deferred", and the Android consequence
under T006. They are listed here because the record above and below was written
before them and would otherwise read as if none had ever been open.

### 1. Focus loss did not reach the input path at all

C7, `InputSnapshot.h`, and this document all named **three** interruption
triggers. The host implemented two. `PublishInputInterruption` was called only
from `IApp::Unload`, and the pinned foundation never routes focus loss there:
`WindowsWindow.cpp:546-553` answers `WM_KILLFOCUS` by assigning
`mSettings.mFocused` and scheduling no reload, `WindowsInput.cpp` has no focus
handling at all so its value array keeps the last key state, and the run loop
keeps calling `IApp::Update` while unfocused as long as the window is not
minimized. Holding a movement key, alt-tabbing away, and releasing it in the
other application left the Sandbox viewpoint walking forward for as long as you
stayed there.

**Fixed, not narrowed.** `JetEngineApp::Update` now reads `mSettings.mFocused`
through the new `InputFocusTracker` and makes the frame's sample an interruption
instead of a poll for **every** frame focus is absent, recording the transition
once per excursion as `Input.Interrupt` with reason `FocusLost`.

Publishing one interruption on the transition and then resuming the poll — the
literal reading of the finding — was tried against the reproduction and does not
fix it: the player's key-up goes to whatever they alt-tabbed to, the platform
layer never clears its value, so the very next frame's baseline sample reports
the key held again and the viewpoint walks on. Suppressing the poll for the whole
excursion is what the clause actually needs, and it costs no extra `Tick`:
the interruption *is* that frame's sample rather than an additional frame.
Repeating `Interrupt()` also leaves the assembler in its baseline state for the
whole excursion, so the first sample after focus returns adopts what is genuinely
held and emits no press edge — C8, unchanged, on a path it previously never saw.

Driven by four new cases in `InputSampleAssemblerTests`, including the alt-tab
reproduction itself. They were confirmed failing first against a deliberately
inert tracker: `31/34 tests passed`, with the three focus cases red.

**What this does not fix, and cannot from here.** If the player releases a key
while unfocused, the platform layer never learns of it, so the first sample after
focus returns reports that key still held. It is adopted as a baseline rather
than as a press, and it clears on the next key-up the application does receive.
Closing it needs a focus reset inside the platform input layer, which is a
foundation change.

### 2. A saturated pitch wrote to the world every frame

`SandboxGameInstance::SteerViewpoint` computed `turned` from the requested
deltas, *before* the pitch clamp. Once pitch saturated, a player holding "look
up" against the limit called `SetLocalTransform` with an identical placement on
every frame, dirtying the viewpoint's subtree and re-entering the settle path —
the exact cost R11's no-write rule exists to avoid, in the one case the rule as
written did not cover. It now accumulates first and compares the accumulators
against their previous values, so the question asked is "what changed" rather
than "what was asked for". Driven by a new case in `SandboxInputSteeringTests`,
confirmed failing first at `71/72 tests passed`.

### 3. and 4. Two records the corpus was missing

`Docs/Architecture/04-runtime-lifecycle.md` is the authority on the frame phase
list and described a frame as what `IApp::Update` drives. It now names all three
drivers, including the full frame that runs from `IApp::Unload` —
`PublishInputInterruption` calls `runtime_->Tick(0.0, released)`, which runs
`BeginFrame` through `DeferredRelease` and advances `tickIndex_`. 08's sequence
diagram had it; 04 did not.

The `hasPointer` gap is recorded below, alongside the `MOUSE_1` gap it is coupled
to, and in [research Appendix A.7](research.md).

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

### FR-004's collapsed edge — implemented, tested, unreachable in production

**FR-004** — a button pressed and released inside one sampling interval reports
both edges — is exercised by `InputSampleAssemblerTests` and by nothing else.
`DeviceReading::transient` is the field that expresses it, and **neither
platform's poll populates it**, as `InputSampleAssembler.h` itself states at the
field: the foundation exposes `inputGetValue` (state now) and
`inputGetLastValue` (state at the previous *platform* update, whose cadence is
not this host's), and neither can answer "did this go down and come back up
between my last two samples". There is no sub-frame signal to read.

The rule is kept rather than dropped because it is a rule of the contract (C3),
because it is what a sub-frame or event-fed poll would populate, and because it
costs one OR per frame. But it is deferred in the sense that matters here: on
this pinned foundation, nothing in production can make it fire, so the tests are
its only exercise and a reader should not take FR-004's passing cases as evidence
that a real device ever produced a collapsed edge.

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

**The consequence, stated plainly: none of the three new test suites run on
Android.** `InputSampleAssemblerTests`, the commitment suite in
`JetEngineRuntimeTests`, and `SandboxInputSteeringTests` are Windows-only. What
the ARM64 build compiles of this feature is the **production headers** —
`InputSampleAssembler.h`, `InputFocusTracker.h`, and `ForgeInputSource.h`,
reached through `JetEngineApp.cpp` — and nothing else. That is enough to catch a
compile error on the phone toolchain and nothing more; every rule these suites
assert is asserted on Windows only, and the argument that this is sufficient
rests on the assembler being a pure value transform with no platform branch
anywhere in it.

---

## Three findings recorded rather than papered over

The first two are one gap seen from two sides, and they are listed together for
that reason: **closing either alone introduces a defect the other was masking.**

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

### 2. `hasPointer` is unconditional, so C6's new-touch case cannot fire — and it is coupled to the gap above

`ForgeInputSource::Poll` sets `reading.hasPointer = true` unconditionally, so the
assembler's `hasPointer == false` branch is **dead in production**: it is reached
only where the host supplies a reading it did not poll, which today is the
automation capture suppression alone. Contract C6's third case — a zero pointer
delta on "the first sample of a new touch" — is implemented and tested and can
never fire on a device.

On the phone that is not academic. `TouchInput.h:328-329` and `:361-362` write
`gCursorPos` on touch events and **never reset it on lift**, and
`AndroidInput.cpp:412-413` copies it into `MOUSE_X`/`MOUSE_Y` every frame — so a
lift at one corner and a new touch at the other produce one frame whose pointer
delta is the distance between them.

**It is masked today only by finding 1.** Touch does not feed `MOUSE_1`, the
sample game gates pointer look behind `MouseLeft`, and so nothing on the phone
consumes the pointer delta at all. Whoever closes the `MOUSE_1` gap makes this
delta live in the same change. **The two must be closed together; closing
`MOUSE_1` alone introduces a visible defect.**

Neither can be closed here. There is nothing on the binding interface to derive
`hasPointer` from — `IInput.h` exposes `inputGetValue`, `inputGetLastValue`,
character input and the gamepad calls, and `DECL_INPUTS` declares no touch input
at all — and reaching `TouchInput.h` for the finger table would open a new
foundation include boundary, which FR-022 makes an architecture change rather
than an implementation detail. Recorded in research Appendix A.7 beside the
`MOUSE_1` gap, in contract C6, and at the assignment itself in
`ForgeInputSource.h`.

### 3. The capture-suppression negative control did not work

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

- **Do not reduce the unfocused interruption to a single publish.** It is
  tempting to read C7 as "one interruption per excursion" and interrupt only on
  the `Lost` transition. The platform layer routes the player's key-up to
  whatever they alt-tabbed to and never clears its own value array, so the next
  poll reports the key still held and the viewpoint walks on — the exact
  reproduction the correction above was raised against. The whole excursion has
  to stop believing the poll, and the case in `InputSampleAssemblerTests` that
  fails if someone makes that change is "A key held across a focus loss is
  released once and never held while away".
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
- The `MOUSE_1`-from-touch gap **and** the `hasPointer` gap, which are coupled
  and must be closed together: both need a foundation change or a touch-down
  signal on the interface. T052 cannot pass as written until `MOUSE_1` is closed,
  and closing it without also closing `hasPointer` ships a whole-screen pointer
  delta on the first frame of every new touch.
- A key released while the application is unfocused. The platform input layer
  never learns of it, so the first sample after focus returns reports that key
  still held — adopted as a baseline, never as a press, and cleared by the next
  key-up the application does receive. Closing it needs a focus reset inside the
  foundation's platform input layer.
- FR-004's collapsed edge, which no production poll can populate on this pinned
  foundation and which therefore has no coverage outside its own tests.
- A capture-suppression negative control that actually discriminates, if the
  claim is ever to rest on a differential measurement rather than on the three
  narrower facts above.
