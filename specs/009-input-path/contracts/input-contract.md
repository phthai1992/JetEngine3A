# Contract: Input Path

**Feature**: 009-input-path | **Date**: 2026-08-22 | **Plan**: [../plan.md](../plan.md)

The clauses a reviewer checks and the tasks cite. Ownership, lifetime, and thread
affinity are stated for every value that crosses a boundary, per constitution
principle V.

Clause numbers are assignment order, not document order: C15 was added after the
first numbering pass and sits with the section it belongs to rather than at the
end of the file.

---

## Production

**C1 — One sample per updated frame.** The private host produces exactly one
snapshot for each frame in which it updates the session, and none for a frame it
skips. Producing is polling: the host reads current device state and never
consumes an event queue of its own.

**C2 — Edges belong to the producer.** The published `pressed` and `released`
masks are derived by the host against the mask of **its own** previous published
sample. No reader — engine, framework, game, or test — is required to retain a
previous sample to answer whether something was pressed. The foundation's own
previous-value store is not used, because it is stepped by a loop whose cadence
differs from the host's whenever a frame is skipped.

**C3 — Held, pressed, released are consistent by construction.** For any sample:
`pressed` is the bits that were not held before and are held now; `released` is
the bits that were held before and are not held now; a button pressed and
released inside one interval appears in both and in neither `down` nor the next
sample's `released`.

**C4 — The sequence never repeats and never skips.** `sampleSequence` starts at
zero and advances by exactly one per published sample, in every build
configuration, including samples that are deliberately zeroed. Two samples with
the same sequence are the same sample.

**C5 — Units and space are fixed.** Pointer position and pointer delta are in
drawable-surface pixels with a top-left origin, x increasing right and y
increasing down, identically on both platforms. A position outside the surface is
reported as measured and never clamped. `scrollDelta` is a per-frame direction —
`+1`, `0`, or `−1` — not a distance.

**C6 — A delta requires a comparable predecessor.** `pointerDeltaX` and
`pointerDeltaY` are the difference against the previous sample's position, and
are zero whenever there is no previous position to compare with: the first sample,
the first sample after an interruption, and the first sample of a new touch.

> **The new-touch case cannot fire under the pinned foundation, and that is a
> recorded gap rather than a narrowing of the clause.** The rule is implemented
> and tested — a reading with no pointer drops the comparable predecessor — but
> `ForgeInputSource::Poll` sets `hasPointer` unconditionally, because the
> foundation's binding interface exposes no touch-down or pointer-present signal
> to derive it from. It is **coupled to the `MOUSE_1` gap**: touch does not feed
> the primary button either, so the sample game's pointer look is gated off on
> the phone and nothing consumes the wrong delta today. Closing `MOUSE_1`
> without closing this one turns the coupling into a visible defect — a lift at
> one corner and a new touch at the other would produce one frame whose delta is
> the distance between them. See
> [research Appendix A.7](../research.md#a7-t049--the-touch-fed-signals-confirmed-against-the-pinned-foundation)
> and [closure.md](../closure.md).

---

## Interruption

**C7 — An interruption releases everything.** Losing the drawable surface, being
backgrounded, or losing focus causes the host to publish a sample reporting
nothing held, a release edge for everything that was held, and zero deltas. A game
that latched state on a press can unlatch on that edge.

The three triggers do not arrive the same way, and the clause is satisfied for
each. Surface loss and backgrounding arrive at `IApp::Unload`. Focus loss arrives
only as a per-frame flag — the foundation schedules no reload for it and its
Windows input layer never clears its own value array — so the host reads that
flag in `IApp::Update` and makes the sample of **every** frame focus is absent an
interruption rather than a poll. Publishing one release and then resuming the poll
would satisfy the wording and defeat the clause: the player's key-up goes to
whatever they alt-tabbed to, so the next poll reports the key held again.

**C8 — A resume adopts a baseline.** The first sample after an interruption
reports what is genuinely held, emits **no** press edges, and carries zero deltas.
A button the player never released does not appear to have been pressed again.
Ordinary derivation resumes on the following sample.

**C9 — A skipped frame leaves no backlog.** Frames the host does not update do not
accumulate edges. When updating resumes, the game receives current state, never a
replay of what happened while nothing was watching.

---

## Commitment

**C10 — The session commits by value.** During `FramePhase::Input`, and before any
game update for that frame, the engine session copies the supplied snapshot into
storage it owns. Every reader in that frame is given the copy. After the copy,
nothing the caller does to its own value is observable by any reader in that
frame.

**C11 — Lifetime and affinity of the committed sample.** The committed snapshot is
**owned by the session** for the session's whole life and **borrowed** by every
reader. A borrowed reference is valid for the frame that committed it and must
never be retained past that frame; the value is copyable and a reader that needs
it longer must copy it. Production, commitment, and consumption all happen on the
frame thread; the input path has no thread affinity of its own and no
synchronization.

**C12 — Input exists whether or not a World does.** The committed sample is
readable during any frame, including one in which no World is playing, and it
requires nothing from a World to interpret. Before the first commitment it is the
default snapshot — nothing held, no edges, zero deltas, sequence zero — never
uninitialized memory.

**C15 — A repeated sample is not a new one.** When a frame runs on a sample the
producer did not refresh, readers observe that sample's values unchanged and its
sequence unchanged. Nothing presents a repeat as newer than it is, and no reader
is required to distinguish the two by inspecting values (FR-010).

---

## Boundaries

**C13 — Containment.** Every foundation input call lives inside
`Engine/Source/Programs/Launcher/Private/FoundationHost`. Only the foundation's
interface headers are used; the header carrying the device enumerators is not
included, and device inputs are named by string. No foundation type, device
identifier, or platform enumeration appears in any public JetEngine contract, and
the public snapshot's shape is unchanged by this feature.

**C14 — Interpretation belongs above the engine.** The engine delivers the sample
and interprets none of it. Which input means "move", what a drag does to a
viewpoint, and how fast either happens are game decisions. The engine adds no
action, binding, mapping, or configuration mechanism, and the sample game contains
no platform branch.

---

## What a reviewer checks

| Clause | Checked by |
|---|---|
| C1 | The host wiring task, and the absence of a sample on a frame the host skips |
| C2, C3 | The assembler suite in `FoundationHostTests`, headless |
| C4 | The same suite, across published, zeroed, and interrupted samples |
| C5, C6 | The same suite for the rules; the device legs for the platform halves |
| C7, C8, C9 | The same suite, driving interrupt and resume directly, including the focus cases that drive `InputFocusTracker` alongside the assembler |
| C10, C11, C12, C15 | The commitment suite in `JetEngineRuntimeTests`, plus the phase-order assertion |
| C13 | `Tests/Architecture/verify-foundation-boundary.ps1`, and a read of the include list |
| C14 | The Sandbox suite, and the absence of any engine-side mapping |
