# Data Model: Input Path

**Feature**: 009-input-path | **Date**: 2026-08-22 | **Plan**: [plan.md](plan.md)

Four values, one of which already exists and does not change shape. Two are
private to the foundation host, one is the public snapshot, one belongs to the
sample game.

---

## 1. Device reading — private to the host, transient

Produced by the poll, consumed by the assembler in the same statement, never
stored. It exists so the assembler can be pure: nothing in it comes from the
foundation's type system.

| Field | Type | Meaning |
|---|---|---|
| `held` | `std::uint64_t` | One bit per declared engine button, set when the device reports that button non-zero this frame |
| `pointerX`, `pointerY` | `float` | Pointer position in drawable-surface pixels, origin top-left ([R5](research.md#r5)) |
| `hasPointer` | `bool` | Whether a pointer position was reported at all this frame — false on a phone with nothing touching the screen |
| `wheelUp`, `wheelDown` | `bool` | The two per-frame wheel flags the foundation reports ([R12](research.md#r12)) |

**Rules**

- The bit for a button is set when the polled value is **non-zero**, never by
  comparing against 1.0 ([R6](research.md#r6)).
- The reading carries no edges, no deltas, and no sequence. Those are the
  assembler's to compute, because only the assembler knows what came before.

---

## 2. Assembler state — private to the host, retained across frames

The whole of what the host remembers about input. Owned by the long-lived host
object so it survives a device-reset cycle, and reset explicitly at the points
named below.

| Field | Type | Meaning |
|---|---|---|
| `previousHeld` | `std::uint64_t` | The held mask of the last sample this assembler produced — not the last frame the platform saw |
| `previousPointerX`, `previousPointerY` | `float` | The pointer position of the last sample that had one |
| `hasPreviousPointer` | `bool` | Whether a delta can be computed at all |
| `sequence` | `std::uint64_t` | Count of samples published, starting at 0 and advancing by exactly one per publication |
| `phase` | `enum { Normal, Baseline }` | Whether the next sample adopts a baseline instead of deriving press edges |

**Invariants**

- `previousHeld` changes only when a sample is published. A frame the host does
  not update leaves it exactly as it was, which is what makes a skipped frame
  produce no backlog (FR-015).
- `sequence` advances on every publication including a zeroed one, so a reader
  can always distinguish a new sample from a repeat (FR-006).
- `hasPreviousPointer` is false after any interruption and after construction, and
  a sample with no comparable predecessor reports a zero delta (FR-005).

### State transitions

```text
                     ┌──────────────────────────────────────┐
                     │                                      │
   construct         ▼                                      │
      │      ┌───────────────┐   Assemble(reading)   ┌───────────────┐
      └─────▶│   Baseline    │──────────────────────▶│    Normal     │
             └───────────────┘  publish: down = read └───────────────┘
                     ▲          pressed = 0                   │
                     │          released = 0                  │
                     │          deltas = 0                    │
                     │                                        │
                     │            Interrupt()                 │
                     └────────────────────────────────────────┘
                        publish: down = 0
                                 pressed = 0
                                 released = previousHeld
                                 deltas = 0
```

| Transition | When | What the published sample carries |
|---|---|---|
| construct → `Baseline` | Host start, and after any interruption | — |
| `Baseline` → `Normal` | The first `Assemble` after a baseline is requested | `down` = what is genuinely held; **no** press edges; no release edges; zero deltas |
| `Normal` → `Normal` | Every ordinary `Assemble` | Edges derived against `previousHeld`; delta derived against the previous position |
| any → `Baseline` | `Interrupt` — surface lost, backgrounded, focus lost | `down` = 0; release edge for every bit in `previousHeld`; zero deltas |

The two rules that make this correct are stated in [R12](research.md#r12): an
interruption unlatches whatever a game latched on a press, and a resume never
fabricates a press for a button the player never released.

---

## 3. Input snapshot — public, shape unchanged

`Engine/Source/Runtime/Application/Public/InputSnapshot.h`. **No field is added,
removed, renamed, or retyped by this feature** (FR-021). What changes is that the
fields acquire a producer and stated semantics.

| Field | Produced as |
|---|---|
| `sampleSequence` | The assembler's `sequence`, advancing by one per published sample |
| `down` | The device reading's held mask, or 0 after an interruption |
| `pressed` | `held & ~previousHeld`, and always 0 in a baseline sample |
| `released` | `previousHeld & ~held`, and `previousHeld` in an interruption sample |
| `pointerX`, `pointerY` | Surface pixels; the last known position when no pointer is reported this frame |
| `pointerDeltaX`, `pointerDeltaY` | Difference against the previous sample's position; 0 when there is no comparable predecessor |
| `scrollDelta` | `+1` for a wheel-up frame, `−1` for wheel-down, `0` otherwise — a direction, not a magnitude ([R12](research.md#r12)) |

**Derived rules**

- A button pressed and released inside one sampling interval is reported by
  `pressed` **and** `released` in the same sample, with its `down` bit clear
  (FR-004). This falls out of deriving both edges from the same pair of masks and
  is not a special case in the code.
- `down`, `pressed`, and `released` are never inconsistent with each other: a bit
  in `pressed` is in `down` unless the press and release collapsed into one
  sample, and a bit in `released` is never in `down`.

### The declared buttons and what feeds them

The fourteen buttons `InputSnapshot.h` already declares, and their sources. The
exact foundation spellings are read from the foundation's declaration list at
implementation time, never assumed ([R7](research.md#r7)).

| Engine button | Desktop | Phone |
|---|---|---|
| `Escape`, `Enter`, `Space`, `W`, `A`, `S`, `D`, `Left`, `Right`, `Up`, `Down` | Keyboard | Not reported — a phone has no keyboard, which is a defined absence, not a gap |
| `MouseLeft` | Mouse button 1 | The primary touch, which the platform layer feeds into the same signal |
| `MouseRight`, `MouseMiddle` | Mouse buttons 2 and 3 | Not reported |

The phone's coverage is the pointer and the primary button. That is the whole of
US5, and it is why the sample game's steering must be expressible through the
pointer alone as well as through keys.

---

## 4. Committed frame input — owned by the engine session

One `Application::InputSnapshot` member of the session, assigned by value during
`FramePhase::Input`.

| Property | Value |
|---|---|
| Owner | The engine session, for the session's whole life |
| Assigned | Once per frame, at `FramePhase::Input`, before any game update |
| Valid | For the whole frame that committed it |
| Lent to | The game update context, and any reader that asks the session |
| Thread | Frame thread only |

Before the first frame, and in a session that has never ticked, it is the
default-constructed snapshot: nothing held, no edges, zero deltas, sequence 0.
A reader therefore never sees uninitialized input, including a reader that runs
before any host sample exists (FR-011).

---

## 5. Viewpoint steering state — owned by the sample game

Not engine data. Listed because US1 and US6 are judged on it.

| Field | Meaning |
|---|---|
| `yawRadians`, `pitchRadians` | Accumulated look, changed by pointer delta while the primary button is held, and by the arrow keys |
| `position` | Accumulated movement, changed by the movement keys |

**Rule that carries US6**: the game writes the viewpoint entity's transform only
on a frame where the accumulated change is non-zero. A frame with no input
performs no world write at all, so the transform hierarchy, the dirty flags, the
settle pass, and everything downstream behave exactly as they did before this
feature existed ([R11](research.md#r11)).

Pitch is clamped so the viewpoint cannot invert. Nothing else about the steering
is a rule the engine knows: it is a game decision, at L7, exactly where
`09-runtime-layers.md` places "which entity the world is seen through and how it
moves".
