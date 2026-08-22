# Research: Input Path

**Feature**: 009-input-path | **Date**: 2026-08-22 | **Plan**: [plan.md](plan.md)

Every decision below was taken against the pinned foundation source in
`Engine/Foundation/TheForge` and the accepted architecture corpus, not from
memory. Line references are to the pinned submodule as of this date.

---

<a id="r1"></a>

## R1. Where the foundation input interface may be used — and whether this needs an ADR

**Decision**: The private host uses `Common_3/OS/Interfaces/IInput.h`, and this
feature requires **no ADR and no constitution amendment**. Spec FR-022 is closed
in the negative.

**Rationale**: Four independent facts settle it.

1. `Common_3/Application/Interfaces/IApp.h` — the header the constitution names
   as permitted for the private host, and which `JetEngineApp.cpp` already
   includes — itself includes `../../OS/Interfaces/IInput.h`. The input
   interface is therefore *already* in scope in the exact file that needs it.
2. `JetEngineApp.cpp` already includes `Common_3/OS/Interfaces/IOperatingSystem.h`.
   An `OS/Interfaces` header inside the private host is established practice in
   accepted, scanned code, not a new category of dependency.
3. `Tests/Architecture/verify-foundation-boundary.ps1` allowlists the whole
   `Launcher/Private/FoundationHost` directory for foundation includes. The
   include is mechanically permitted today.
4. ADR-0004 already states the host's job includes converting "host
   lifecycle/**input** values to JetEngine-owned values". The seat was decided
   when the host was accepted.

Against principle IV's list of triggers: no module, program, service, or project
type is added; no dependency is added, removed, or reversed; no public lifecycle,
threading model, or persistent format changes; no backend-specific knowledge is
exposed. The `Input` phase and its invariant are already accepted and documented
in `04-runtime-lifecycle.md`; implementing a documented phase is not changing it.

**Alternatives considered**: Opening an ADR anyway "to be safe" — rejected
because an ADR that decides nothing dilutes the corpus, and principle IV is a
list of triggers rather than an invitation. Amending the constitution's principle
II wording to name input headers explicitly — rejected as unnecessary given fact
1, though noted as a wording clarification someone may make later for its own
reasons.

---

<a id="r2"></a>

## R2. Naming device inputs by string rather than by enumerator

**Decision**: Author a binding table as a text literal and resolve each entry
through the foundation's public `inputAddCustomBindings` /
`inputGetCustomBindingEnum` pair. Never include `Common_3/OS/Input/InputCommon.h`.

**Rationale**: The concrete device enumerators (`K_W`, `MOUSE_1`, `MOUSE_X`, …)
are defined in `InputCommon.h`, which lives outside `Interfaces/` and is included
only by platform implementation files and HID parsers. It is not part of the
foundation's interface surface. The binding table, by contrast, names inputs as
**strings** that the foundation resolves internally through its own name table,
and both registration and lookup are declared in `IInput.h`. This is also the
path The Forge's own examples use. The consequence is that no foundation
enumerator symbol ever appears in JetEngine source, the device-to-engine mapping
becomes an authored, reviewable table rather than a switch statement, and the
containment story stays as narrow as it can be.

**Alternatives considered**: Including `InputCommon.h` directly — simpler and
mechanically permitted by the scanner, but it reaches past the foundation's own
interface boundary for no benefit, and it would put upstream enumerator spellings
into JetEngine source where an upstream rename becomes a compile break instead of
a table edit. Rejected. Using the foundation's *built-in* bindings (`move_x`,
`look_x`, `pt_down`) — rejected: they are pre-scaled analog values with
delta-time removal baked in, which cannot express the fourteen declared digital
buttons and would violate FR-018's units.

---

<a id="r3"></a>

## R3. Who derives the press and release edges

**Decision**: The host derives them itself, comparing this frame's held mask
against **its own** previous held mask. The foundation's last-value query is not
used for this.

**Rationale**: The foundation keeps a previous-value array stepped by the
platform layer's own loop, not by JetEngine's frames. The host's `Update` is
skipped whenever there is nothing drawable, and the platform loop keeps running
underneath, so the two cadences diverge exactly when it matters — around surface
loss and backgrounding. Deriving against the host's own mask makes edges a
function of what JetEngine actually observed, which is the only definition that
can satisfy FR-015 (no backlog) and FR-014 (no fabricated press on resume). It
also makes the rule a pure function of two masks, which is what puts it in a
headless test.

**Alternatives considered**: `inputGetValueReset` and `inputGetLastValue` —
correct for an application that never skips a frame, wrong for this host, and
untestable without a device either way.

---

<a id="r4"></a>

## R4. Where the pointer delta comes from

**Decision**: Derive it from consecutive pointer positions. Do not use the
foundation's raw pointer delta.

**Rationale**: The raw delta is populated on Windows from raw mouse input, and on
Android it is **written to zero every frame and never set** — `AndroidInput.cpp`
sets `MOUSE_DX`/`MOUSE_DY` to `0` in its last-state step and nowhere else, while
touch position flows into `MOUSE_X`/`MOUSE_Y` through the cursor position. Taking
the platform delta would therefore produce a phone that cannot look around, and
the defect would only surface on hardware. Deriving from position gives one rule
on both platforms, and it is the only form expressed in the surface pixels R5
requires — the raw delta is in device counts, which are not pixels.

**Alternatives considered**: Platform-conditional delta — rejected on FR-017's
no-platform-branch requirement and because it would leave two code paths where
one suffices. Reporting both — rejected: FR-021 fixes the snapshot's shape.

---

<a id="r5"></a>

## R5. Pointer coordinate space and units

**Decision**: Drawable-surface pixels, origin top-left, x right and y down;
deltas in the same units. Positions outside the surface bounds are reported as
they are, not clamped.

**Rationale**: It is what both platforms produce natively — the desktop cursor
position and the Android cursor position are both surface-relative pixels — so
no conversion is invented on either side. A look-control consumes the delta and
does not care about the origin; a future picking consumer consumes the position
and does. Clamping would invent a position the player is not pointing at and
would silently destroy the information that the pointer left the window.

**Alternatives considered**: Normalized coordinates surviving a resize — a real
benefit for a future consumer, but it requires the surface extent at sample time
inside the host and it converts away information no current consumer needs.
Recorded in the contract as what a future consumer would convert *from*.

---

<a id="r6"></a>

## R6. Registering the binding table exactly once

**Decision**: Register the table once per process, guarded by long-lived host
state that survives a device-reset `Exit`→`Init` cycle, **and** treat any
non-zero polled value as held rather than comparing against 1.0.

**Rationale**: `inputAddCustomBindings` is additive: registering the same binding
name twice appends a second element to the same binding, and the poll **sums**
every element. A held button would read 2.0 after one re-registration. The host
already deliberately survives a device-reset cycle and already keeps state across
it, so this is a real path, not a hypothetical. Doing both — registering once and
comparing against zero — means neither mistake alone can produce a wrong reading.

**Alternatives considered**: Removing bindings on exit and re-adding them —
possible through `inputRemoveCustomBinding`, but it requires retaining every
returned enum for the teardown and adds a failure mode where a partial teardown
leaves a half-registered table. Rejected as more moving parts for no gain.

---

<a id="r7"></a>

## R7. Guarding against an unresolvable device name

**Decision**: Verify every declared name against the foundation's own name table
as an implementation task, and record the number of resolved bindings as a host
diagnostic at startup.

**Rationale**: An unrecognised name in the binding table trips an upstream
assertion in a debug build and is otherwise quiet, so a typo becomes "that key
never works" on one platform. The two arrow-key and modifier spellings in
particular are not guessable — the foundation uses its own names — and they must
be read from the declaration list rather than assumed. A recorded count turns a
silent zero into a visible line in the lifecycle report the integration scripts
already read.

**Alternatives considered**: Trusting the debug assertion alone — rejected: the
device legs run release builds, and the automation gates parse the lifecycle
report, so a diagnostic reaches further than an assertion.

---

<a id="r8"></a>

## R8. Where the rules live, and how they are tested without a device

**Decision**: Two private headers in the foundation host. `ForgeInputSource.h`
holds the authored binding table and the poll, and yields a plain reading —
booleans and floats, no foundation types. `InputSampleAssembler.h` is pure: it
takes a reading plus its own retained state and produces a snapshot. Only the
assembler is tested, and it is tested in the existing `FoundationHostTests`
target.

**Rationale**: This is the pattern feature 007 established for exactly this
reason — `ForgeSurfaceBindingState.h` and `ForgeDepthConvention.h` exist because
their rules could not otherwise be exercised without a live renderer, and pulling
them out let the tests pin the real code path rather than a copy of it. Every
rule this feature is judged on — edges, delta, interruption, sequence — lives in
the assembler, so every one of them is headless. `FoundationHostTests` already
includes `Core/Public`, `Application/Public`, and the private host directory in
its include list, so the target needs no manifest change beyond the new source
file.

**Alternatives considered**: Writing the logic inline in `JetEngineApp::Update` —
rejected: it would put stories 2, 3, and 4 permanently beyond automated
verification, which SC-008 forbids.

---

<a id="r9"></a>

## R9. How the engine commits the frame's input, and how a game reaches it

**Decision**: The session holds one snapshot member, assigned by value at
`FramePhase::Input`, and the game update context references **that** member
rather than the caller's argument. Two additive public accessors ship with it:
`EngineRuntime::CurrentInput()`, and a free `SessionInput(EngineRuntime&)`
declared in `IGameInstance.h`.

**Rationale**: Copying at the phase is what makes the documented invariant a
property of the code: after the copy, nothing the caller does can be observed by
a reader in that frame. The free function exists for the same reason
`SessionObjects` and `SessionClasses` exist after feature 008 — `EngineRuntime.h`
takes a graphics surface descriptor by value, so a game module cannot include it
without acquiring a graphics include path that ADR-0009 and the boundary scanner
deliberately deny it. `IGameInstance.h` already forward-declares `EngineRuntime`,
so a free function taking a reference to it needs nothing more. It also gives US3
its second reader: a game can compare what it sees during its update against what
it sees during the viewpoint question, which runs in a different phase.

**Alternatives considered**: Widening `GameUpdateContext` — rejected for the same
reason feature 008 rejected it: every game and several existing tests construct
that struct. Keeping the caller's reference and documenting immutability —
rejected: that is the promise-in-a-document state the spec exists to end.

---

<a id="r10"></a>

## R10. Keeping automation captures deterministic

**Decision**: While the automation capture option is enabled at runtime, publish a
zeroed sample and do not poll the device. Advance the sample sequence regardless.

**Rationale**: The visual reference gate compares a captured frame against a
stored image, and the sample game will now move its viewpoint when input arrives.
A stray mouse movement across the window during a capture run would change the
image and fail the gate with no defect behind it. Gating on the runtime capture
option rather than on the build configuration keeps an Automation-configuration
build that is not capturing exercising the real path. Advancing the sequence
anyway keeps the commitment and sequence rules under test in that configuration.

**Alternatives considered**: Suppressing input for the whole Automation
configuration — rejected as broader than the problem. Relying on a build machine
having no input — rejected: it is true until someone runs the gate on their
desktop, which is how these gates are usually run.

---

<a id="r11"></a>

## R11. How the sample game steers without disturbing the zero-input path

**Decision**: Accumulate the input-driven yaw, pitch, and translation in the game,
and call the world's transform setter **only when the accumulated input for that
frame is non-zero**. With no input, the game performs no write at all.

**Rationale**: US6 and SC-005 require the zero-input run to be identical to the
pre-feature run. "Writing a transform that happens to equal identity" is very
nearly identical, and nearly is not the standard: a write dirties the entity's
subtree and re-enters the settle path, which is exactly the machinery four
features' gates measure. Not writing at all removes the question. It is also
cheaper, and it is one branch.

**Alternatives considered**: Always writing the accumulated transform and relying
on the arithmetic being exact at zero — rejected: it is probably true and it is
not worth being probably right about, and it would leave the dirty-flag path
behaving differently from the pre-feature build even when the numbers match.

---

<a id="r12"></a>

## R12. Interruption, resume, and the two honest limits

**Decision, interruption**: On losing the surface, being backgrounded, or losing
focus, the host emits a final sample that reports nothing held, carries a release
edge for everything that *was* held, and carries zero deltas — then clears its
mask and marks a re-baseline. The first sample after resume adopts the current
device state as the new baseline: it reports what is genuinely held, emits **no**
press edges, and carries zero deltas. Normal derivation resumes on the sample
after that.

**Rationale**: This is what makes FR-012, FR-013, FR-014, and FR-015 hold at once.
Releasing on interruption unlatches anything the game latched on a press. Adopting
a baseline on resume means a player who alt-tabbed away with a key held and came
back still holding it does not see a press fire again — which is the behaviour a
latched action needs — while `down` still reports the truth, because it is the
truth. Both halves are pure functions of two masks and a flag, so both are
headless.

**Decision, limits recorded rather than hidden**:

1. **Scroll is a direction, not a magnitude.** The foundation reports wheel up
   and wheel down as two separate per-frame flags, so the snapshot's scroll value
   is −1, 0, or +1 per frame rather than a distance. Stated in the contract; a
   consumer needing magnitude reopens it.
2. **The phone reports one pointer.** Multi-touch is out of scope, and the
   primary touch is what feeds the pointer and the primary button. A second
   finger is not reported at all rather than being reported as something else.

---

<a id="appendix-a"></a>

## Appendix A. The upstream input names, read from the pinned foundation (T001)

Read on 2026-08-22 from `Engine/Foundation/TheForge/Common_3/OS/Input/InputCommon.h`
lines 37-180 (`DECL_INPUTS`), the pinned submodule at commit
`7443530ef7e888771f307de74b7872becfd64450`. **No name below is inferred.** The
arrow keys in particular are not spelled the way a reader would guess, which is
the case [R7](#r7) exists for.

### A.1 The fourteen declared buttons

`Engine/Source/Runtime/Application/Public/InputSnapshot.h` declares fourteen
`InputButton` enumerators. Each row names the exact `DECL_INPUTS` token that
feeds it.

| `Application::InputButton` | Upstream `DECL_INPUTS` name | `InputCommon.h` line |
|---|---|---|
| `Escape` | `K_ESCAPE` | 53 |
| `Enter` | `K_ENTER` | 97 |
| `Space` | `K_SPACE` | 115 |
| `Left` | `K_LEFTARROW` | 140 |
| `Right` | `K_RIGHTARROW` | 143 |
| `Up` | `K_UPARROW` | 135 |
| `Down` | `K_DOWNARROW` | 148 |
| `W` | `K_W` | 91 |
| `A` | `K_A` | 69 |
| `S` | `K_S` | 87 |
| `D` | `K_D` | 72 |
| `MouseLeft` | `MOUSE_1` | 39 |
| `MouseRight` | `MOUSE_2` | 40 |
| `MouseMiddle` | `MOUSE_3` | 41 |

**The four names a guess gets wrong**: the arrow keys are `K_LEFTARROW`,
`K_RIGHTARROW`, `K_UPARROW`, and `K_DOWNARROW` -- not `K_LEFT`, `K_UP`, or
`K_ARROW_LEFT`. `K_HOME`, `K_END`, `K_PGUP`, and `K_PGDN` sit beside them
without the suffix, so the spelling is not even internally uniform. There is
also a full keypad set (`K_KP_LEFTARROW`, `K_KP_UPARROW`, ...) whose names
differ only by the `KP_` infix; those are the numeric keypad and are **not**
what `InputButton::Left` means.

### A.2 The pointer and the two wheel signals

| Snapshot field | Upstream name | Line | Notes |
|---|---|---|---|
| `pointerX` | `MOUSE_X` | 45 | Cursor position in surface pixels, top-left origin |
| `pointerY` | `MOUSE_Y` | 46 | Same |
| `scrollDelta` `+1` | `MOUSE_WHEEL_UP` | 43 | A per-frame flag, zeroed by `platformUpdateLastInputState` |
| `scrollDelta` `-1` | `MOUSE_WHEEL_DOWN` | 44 | Same |

`MOUSE_DX` / `MOUSE_DY` (lines 47-48) exist and are **not used**, per
[R4](#r4). Appendix A.5 records the measurement that confirms R4's reason.

### A.3 There is no public route to a hardware name except a custom binding

`InputGetEnum(const char*)`, the function that resolves a `DECL_INPUTS` token,
is `static` in `InputCommon.h` (line 688) and is therefore not reachable from
JetEngine source. `IInput.h` exposes only `inputGetCustomBindingEnum`, which
returns `INPUT_NONE` for anything that is not a **custom binding** name. The
authored binding table is consequently not a stylistic preference but the only
public path to a device value, which strengthens [R2](#r2) rather than
weakening it.

Two mechanical constraints follow, both of which the binding table must respect:

1. **Names are capped at 32 bytes.** `INPUT_ENUM_NAME_LENGTH_MAX` is 32 and
   `InputGetCustomBinding` copies with `strncpy`, so a name of 32 or more
   characters is not null-terminated. Every authored name stays well under it.
2. **Names must not collide with the foundation's own built-ins.**
   `InputInitCommon` pre-registers `move_x`, `move_y`, `move_up`, `look_x`,
   `look_y`, `reset_view`, `toggle_ui`, `toggle_interface`, `dump_profile`,
   `toggle_fs`, `reload_shaders`, `exit`, `pt_x`, `pt_y`, and `pt_down`.
   `InputGetCustomBinding` matches by name and **appends** to an existing
   binding, and `inputGetValue` **sums** a binding's elements -- so reusing one
   of those names would silently add the foundation's own value to ours. Every
   JetEngine name is prefixed to make a collision impossible.

An unresolvable name is safe rather than undefined: `inputGetCustomBindingEnum`
returns `INPUT_NONE` (0), and `inputGetValue(port, INPUT_NONE)` reads
`gInputValues[0]`, a slot no platform layer ever writes. It reads a constant
zero -- which is exactly why [R7](#r7)'s recorded binding count matters, since
nothing else makes the failure visible.

The port index is irrelevant for every entry in this table: `inputGetValue`
returns `gInputValues[btn]` for any `btn < GPAD_BTN_FIRST`, and a custom
binding recurses with the same index into elements that are all keyboard or
mouse inputs. No gamepad element exists in the table, so no port is consulted.

### A.4 Correction to R6 -- the foundation *clears* the binding table on a device reset

**R6's mitigation is half right and its mechanism is wrong, and the difference
changes the implementation.** R6 says to register once per process behind
long-lived host state that survives a device-reset `Exit`->`Init` cycle. The
pinned source says otherwise:

- `WindowsBase.cpp:591-599` -- on a reset the loop runs `exitBaseSubsystems()`,
  then `initBaseSubsystems()`, then `pApp->Init()`. `AndroidBase.cpp:833-844`
  does the same.
- `initBaseSubsystems` calls `platformInitInput` (`WindowsBase.cpp:174`,
  `AndroidBase.cpp:325`).
- `platformInitInput` calls `InputInitCommon` (`WindowsInput.cpp:586`,
  `AndroidInput.cpp:370`).
- `InputInitCommon` runs `memset(gCustomInputs, 0, sizeof(gCustomInputs))`
  (`InputCommon.h:426`) and then re-registers the fifteen built-ins.

So by the time `JetEngineApp::Init()` runs -- first time or after a reset --
the custom binding table holds the built-ins and nothing else. Registering only
once per process would leave the host holding `InputEnum` values that, after a
reset, name **the foundation's own bindings** in the slots ours used to occupy:
`MouseLeft` would read `look_x`. That is a worse defect than the doubling R6
set out to prevent, and it lands on a path this repository deliberately tests
(`-InjectDeviceReset`).

**Implementation consequence**: register the table from `Init()` **every time**
and re-resolve every enum immediately afterwards. The doubling hazard R6
describes is real but is confined to registering twice *within one session*,
which registering exactly once per `Init` prevents. The second half of R6's
mitigation is untouched and still required: treat any **non-zero** polled value
as held rather than comparing against `1.0f`, so no single mistake can produce
a wrong reading.

### A.5 What the phone actually reports -- a limit for US5 to close

Measured in the pinned source, recorded here because it decides what T049 can
honestly claim.

- **Pointer position: works.** `Common_3/Application/Config.h:360-362` defines
  `ENABLE_FORGE_TOUCH_INPUT` automatically for `ANDROID && !QUEST_VR`, so it is
  on for this build without any manifest change. `ProcessTouchEvents`
  (`TouchInput.h:328` and `:361`) writes the primary touch position into
  `gCursorPos`, and `AndroidInput.cpp:412-413` copies it into
  `MOUSE_X`/`MOUSE_Y`. The pointer half of FR-017 is fed.
- **Primary button: not fed by touch.** `MOUSE_1` is written in exactly one
  place on Android -- `AndroidInput.cpp:492` -- inside the `AINPUT_SOURCE_MOUSE`
  branch. `MOUSE_1` appears nowhere in `TouchInput.h`. A finger down therefore
  moves the pointer and leaves `MouseLeft` clear. The foundation's own
  `pt_down` binding has the same gap, so this is upstream behaviour rather
  than a JetEngine mapping error.
- **Pointer delta: confirmed unusable.** `AndroidInput.cpp:389-390` writes
  `MOUSE_DX`/`MOUSE_DY` to `0` in `platformUpdateLastInputState` and nowhere
  else. This is the measurement [R4](#r4) rests on, now verified against the
  pinned file rather than recalled.

**Consequence for US5, recorded not hidden**: a game whose look control
requires the primary button to be held while dragging turns on the desktop and
does not turn on the phone under this pinned foundation. The sample game's
steering must therefore not gate pointer look behind `MouseLeft` if T052 is
ever to pass, or T049 must record the gap. This is a mapping question inside
`ForgeInputSource.h` and the game's own rules -- it widens no public contract
and opens no new include boundary, so it is not an FR-022 stop.

### A.6 The names, confirmed at runtime (T019's diagnostic in action)

Appendix A.1 and A.2 were read from the source. This is the same table checked
against the running foundation, which is the only thing that proves a spelling
rather than asserting one.

`JetEngineApp::RegisterInputBindings` records `Input.Bindings` into the
lifecycle report with the resolved and expected counts. Two runs of the
Automation build:

```
--automation
  {"stage":"Input.Bindings","reason":"resolved=18;expected=18","outcome":"Success",
   "sessionGeneration":1,...}

--automation --inject-device-reset
  {"stage":"Input.Bindings","reason":"resolved=18;expected=18","outcome":"Success",
   "sessionGeneration":1,...}
  {"stage":"DeviceReset.Requested","outcome":"Success","sessionGeneration":1,...}
  {"stage":"Input.Bindings","reason":"resolved=18;expected=18","outcome":"Success",
   "sessionGeneration":2,...}
```

All eighteen names resolve, and they resolve **again** in session generation 2
after the foundation cleared and rebuilt its custom-binding table. That second
line is A.4 under test on the exact path R6 was worried about: a
register-once-per-process design would have shown a silent stale-enum failure
here with no diagnostic to catch it, because the count would still have read 18
from the first registration.

### A.7 T049 — the touch-fed signals, confirmed against the pinned foundation

Re-read on 2026-08-22 against the same pinned submodule, this time asking the
narrower question T049 poses: do the pointer and primary-button entries in
`ForgeInputSource.h` name the signals the **Android** platform layer feeds from
touch? The three measurements below are the answer, and they are the same three
A.5 recorded — repeated here as a confirmation, not as a fresh claim.

| `ForgeInputSource.h` entry | Upstream name | Fed from touch on Android? | Where |
|---|---|---|---|
| `je_pointer_x` | `MOUSE_X` | **Yes** | `TouchInput.h:328,361` writes the primary touch position into `gCursorPos`; `AndroidInput.cpp:412` copies `gCursorPos[0]` into `gInputValues[MOUSE_X]` |
| `je_pointer_y` | `MOUSE_Y` | **Yes** | Same pair, `AndroidInput.cpp:413` |
| `je_btn_mouse1` | `MOUSE_1` | **No** | `AndroidInput.cpp:492` is the only write, and it sits inside the `AINPUT_SOURCE_MOUSE` branch. `MOUSE_1` does not appear in `TouchInput.h` at all |
| *(not bound)* | `MOUSE_DX`/`MOUSE_DY` | **No — and zeroed** | `AndroidInput.cpp:389-390` writes both to `0` in `platformUpdateLastInputState` and nothing else ever writes them |

`ENABLE_FORGE_TOUCH_INPUT` is defined automatically for `ANDROID && !QUEST_VR`
(`Common_3/Application/Config.h:360-362`), so the touch path above is compiled
in for this build with no manifest change.

**Why the derived delta is what makes the phone work.** The last row is the
load-bearing one. `MOUSE_DX`/`MOUSE_DY` are the foundation's own pointer delta,
and on Android they are a constant zero — set to `0` every frame and never set
to anything else. Had the assembler taken the platform delta, `pointerDeltaX`
and `pointerDeltaY` would be zero on every phone frame no matter how far the
finger travelled, and the defect would have been invisible on the desktop and
invisible to every headless test, surfacing only on hardware. Deriving the delta
from the difference between consecutive `MOUSE_X`/`MOUSE_Y` positions
(`InputSampleAssembler::Assemble`) uses the one signal touch *does* feed, so a
single rule produces a working delta on both platforms and no platform branch
exists anywhere in the path — which is what FR-017 asks for and what
[R4](#r4) decided in advance. This paragraph is T049's recorded finding.

**The gap T049 records rather than closes.** `MOUSE_1` is not fed by touch, so a
finger down moves the pointer and leaves `InputButton::MouseLeft` clear. The
sample game's steering gates pointer look behind `MouseLeft`
(`SandboxGameInstance.cpp:348`), so under this pinned foundation a drag turns
the view on the desktop and does **not** turn it on the phone. A.5 offered two
ways out — ungate the sample game's pointer look, or record the gap — and this
is the recorded-gap branch, taken deliberately:

- Ungating would change desktop behaviour (the view would swing on any mouse
  move, held button or not), which is a regression against the interactive
  expectation T025 and the quickstart describe, in exchange for a phone leg no
  attached hardware can confirm either way this session.
- Making the gate platform-conditional inside the game is forbidden outright:
  FR-017, SC-009 and contract [C14](contracts/input-contract.md) require one
  game source for both platforms, and T058 mechanically checks for exactly that
  conditional.
- Feeding `MOUSE_1` from touch inside `ForgeInputSource.h` is not possible
  through the binding interface: the interface exposes no touch-down signal
  (A.5), and reaching `TouchInput.h` would open a new foundation include
  boundary, which FR-022 makes an architecture change rather than an
  implementation detail.

So the honest state is: the pointer half of FR-017 is fed and derived correctly;
the primary-button half is an **upstream** gap — the foundation's own `pt_down`
binding has the identical hole — and closing it needs either a foundation change
or a touch-down signal added to the interface, both outside this feature's
scope. Recorded here, in `closure.md`, and inherited by T052.

**A second gap, coupled to the first: `hasPointer` is unconditional, so contract
C6's new-touch case cannot fire.** Recorded on 2026-08-22 during the review of
this feature, alongside the `MOUSE_1` gap rather than separately, because the two
are the same missing signal seen from two sides and because **closing `MOUSE_1`
alone would turn a hidden defect into a visible one**.

`DeviceReading::hasPointer` exists so that a sample with no comparable pointer
predecessor reports a zero delta — contract
[C6](contracts/input-contract.md)'s third case, "the first sample of a new
touch". `InputSampleAssembler` implements it (a reading with `hasPointer` false
carries the previous position forward and drops the predecessor) and
`InputSampleAssemblerTests` drives it. But `ForgeInputSource::Poll` assigns
`reading.hasPointer = true` unconditionally, so in production the false branch is
reached only where the **host** supplies a reading it did not poll — the
automation capture suppression. Nothing on the phone ever produces it.

The measurement, in the same pinned files A.5 and the table above were read from:

| Fact | Where |
|---|---|
| `gCursorPos` is written on `TOUCH_BEGAN` and `TOUCH_ENDED` | `TouchInput.h:328-329` |
| and on `TOUCH_MOVED` | `TouchInput.h:361-362` |
| It is **never** reset on lift — no write clears it, and `ClearFingers` does not touch it | `TouchInput.h`, whole file |
| It is copied into `MOUSE_X`/`MOUSE_Y` every frame regardless of whether anything is touching | `AndroidInput.cpp:412-413` |
| The binding interface exposes no touch-down, finger-count, or pointer-present signal: `inputGetValue`, `inputGetLastValue`, `inputGetCharInput`, and the gamepad calls are all of it, and `DECL_INPUTS` declares no touch input at all | `Common_3/OS/Interfaces/IInput.h`, `InputCommon.h:37-188` |

The consequence on hardware: a finger lifted at one corner leaves `gCursorPos`
there, a new touch at the other corner moves it across, and the frame that
observes the new touch reports a pointer delta equal to the distance between the
two — a whole-screen delta for a gesture that travelled nothing. A look control
reading that delta would swing the view across the world on the first frame of
every new touch.

Why it is invisible today, and why that is fragile: the sample game gates pointer
look behind `MouseLeft` (`SandboxGameInstance.cpp`), and `MOUSE_1` is the gap
above — touch does not feed it — so on the phone nothing consumes
`pointerDeltaX`/`pointerDeltaY` at all. **The masking is the `MOUSE_1` gap
itself.** Whoever closes `MOUSE_1` — by a foundation change, or by a touch-down
signal added to the interface — makes this delta live in the same commit, and
must close both together or ship a visible defect.

Neither can be closed from inside the containment boundary. There is no
pointer-present signal to derive `hasPointer` from, and reaching `TouchInput.h`
to read the finger table directly would open a new foundation include boundary,
which spec FR-022 makes an architecture change rather than an implementation
detail. So this is recorded, not fixed, exactly as `MOUSE_1` was — and it is
recorded *here*, in the same appendix, so the coupling cannot be missed by
someone reading only one of them.
