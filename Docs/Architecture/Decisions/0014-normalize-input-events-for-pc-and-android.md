# 0014: Normalize input events for PC and Android

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner, Application contract owner, Launcher/FoundationHost owner, Foundation integration owner, Windows/Android build and verification owners
- Scope: Application public input values, private FoundationHost input producer, EngineRuntime input commitment, Sandbox consumer, foundation pin and validation
- Supersedes: None while Proposed; upon acceptance, replaces the polling-only producer and fixed snapshot-shape restrictions of feature 009, preserving its immutable session commitment and gameplay ownership rules
- Superseded by: 0019 only for native input acquisition and the foundation revision gate; event/commitment/consumer semantics remain authoritative

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.

## Context

PC and Android are both primary platforms. The existing producer publishes held-state polls through `IInput.h`; it cannot preserve transitions completed between polls, expose contact identities, or distinguish a missing pointer from its previous position. Focus loss can leave upstream key state stale, and the host currently marks `hasPointer` true unconditionally.

There is a correction to the evidence in review R04 and closure 009: the clean pinned foundation revision `7443530ef7e888771f307de74b7872becfd64450`, `AndroidInput.cpp:477`, uses `if (touchscreen || mouse)`. Its DOWN/UP branch writes `MOUSE_1` for a primary or zero button state. The claim that this branch is mouse-only is inaccurate. This does not establish device behavior; it does establish that a missing `MOUSE_1` translation cannot be assumed as the implementation task. Contact presence, transition loss and cancellation semantics remain unsupported by the current JetEngine public path.

The current `Common_3/OS/Interfaces/IInput.h` exposes current/previous values, bindings, gamepad operations and character input, not an event batch or contact-state API. Upstream `TouchEvent` and callback storage live in private `OS/Input/InputCommon.h`; `TouchInput.h` coalesces moves, and Android currently maps CANCEL to `TOUCH_ENDED`. Those private facilities are not an approved JetEngine include surface and do not satisfy the new contract.

## Decision drivers

- Preserve real keyboard, mouse and touch transitions on both platforms, including a down/up pair between ticks.
- Make contact lifetime, cancellation, ordering and overflow observable and testable.
- Keep native types and foundation identifiers inside the existing private FoundationHost boundary.
- Preserve allocation-free bounded collection, immutable session commitment and game-owned control interpretation.
- Require evidence from the real producer and Android hardware, not only a pure assembler test.

## Considered options

1. Keep held-state polls and infer touch from mouse values. Rejected: cannot recover missing transitions, independent contacts, cancellation or pointer absence.
2. Include upstream private touch structures or own Android/Win32 event interception in JetEngine. Rejected: expands foundation containment and duplicates lifecycle ownership.
3. Extend the foundation's public input interface, translate into engine-owned event batches, and derive committed snapshots. Selected, subject to the explicit integration gate below.

## Decision

### Ownership and dependencies

`Application` owns engine-only `InputEvent`, `InputEventBatch`, contact values and the evolved `InputSnapshot` contract. It depends only on approved foundational contracts. `Launcher/Private/FoundationHost` is the sole foundation-facing producer and copies each upstream event into engine values immediately; no native pointer, identifier or foundation type escapes it.

`EngineRuntime` copies the batch and derived snapshot into session-owned storage during `FramePhase::Input`, before game update. Games borrow the committed values for that tick or copy them explicitly. Application never depends on Launcher, EngineRuntime, World, Framework or Projects. Sandbox consumes engine values and decides whether a mouse drag or a touch contact changes its viewpoint; Engine does not define actions or gameplay mappings.

### Foundation integration gate

Acceptance of this ADR does not assert that the current pin can implement the contract. Before production integration, the Foundation owner must select and review an upstream or separately maintained foundation revision exposing ordered input events and a trustworthy activation baseline through **`OS/Interfaces/IInput.h` only**. The API must cover Windows keyboard/mouse and Android touch/key/mouse, distinguish contact CANCEL from UP, report overflow, and reset/reconcile state on focus transitions.

A capability proof must compile and execute against that exact revision and record its commit, source provenance, license, PC/Android native results and event traces. The new pin must pass the existing math gateway/convention and lifecycle regressions. Until this proof passes, input integration tasks are blocked; a synthetic producer is only test infrastructure.

No JetEngine-authored implementation is placed inside the pinned submodule. A foundation contribution is developed upstream or in its own maintained repository and consumed through a reviewed pin update. This ADR does not authorize private `TouchInput.h`/`InputCommon.h` includes, native platform interception, a custom Activity, JNI runtime ownership or mutation of generated Android packaging.

The selected design preserves the existing private host boundary and public engine-only contracts, so it proposes no Constitution amendment. If the selected revision requires another foundation include location, a new public foundation type or another host ownership boundary, revise this ADR and obtain the required Constitution/ADR approval before using that alternative.

### Event and contact semantics

- Every event carries an input-epoch identity, monotonically increasing event sequence, monotonic timestamp, engine device kind and a typed payload. Timestamp units are integer microseconds in a host-established monotonic domain; source clocks are converted once, never interpreted as wall time. Equal timestamps are ordered by event sequence.
- Payloads include digital Down/Up, mouse absolute motion, wheel movement, contact Down/Move/Up/Cancel and interruption. Existing fourteen digital controls remain supported; native scancodes and touch IDs are translated, not exposed as platform enums.
- Contact identity is an engine-issued activation serial within an input epoch, separate from the upstream pointer index. It is stable from Down through Up/Cancel and is never reused inside that epoch. Pointer-index reordering does not change identity. A new contact starts with zero delta even if its initial position differs from the previous contact's last position.
- Contact positions use drawable-surface pixels with top-left origin; coordinate changes caused by a surface-generation change invalidate delta baselines. Mouse position and contact positions remain separate channels. Touch does not need to pretend to be `MouseLeft`.
- The initial contract supports ten simultaneous contacts. An eleventh is an explicit input discontinuity, not silent truncation. Unsupported device channels report capability absence, not fabricated zero-valued events.
- The producer records observation time separately when source time is unavailable. Such a source may preserve ordering but cannot claim sub-event timing precision; the capability proof must identify this limitation before acceptance evidence is signed off.

### Bounded batches and overflow

The initial batch capacity is 256 events. Both foundation transport and JetEngine translation must report capacity loss. Events retain source order; moves are not silently coalesced across button/contact transitions. Capacity is a versioned engine constant, not an ABI promise to external plugins.

On any transport overflow, timestamp regression or contact-capacity violation, discard the incomplete batch, increment the input epoch, synthesize cancellation/release for every previously committed active control/contact, zero deltas and emit a discontinuity diagnostic. Never retain a partial transition stream that can leave controls held. Resume only from a complete trustworthy current-state baseline; without one, remain neutral until new observed transitions establish state. Test-mode overflow makes the input acceptance leg fail even though runtime recovery remains defined.

### Commitment and cadence

One actual runtime tick commits one immutable batch/snapshot. The snapshot derives final held state plus all observed press/release edges during that interval; a Down/Up pair sets both edges and leaves held clear. Reusing a committed snapshot does not fabricate a new sample sequence. Input sequence and simulation tick are distinct identifiers.

The host drains source data regularly even when no drawable frame is produced. While unfocused or backgrounded it discards gameplay input rather than replaying a backlog. A skipped render frame alone does not discard input if simulation still ticks. Events collected for a later simulation tick retain ordering; they are not interpreted as extra game updates.

Focus loss, backgrounding, surface loss and session reset mark an interruption and invalidate active contacts and pointer delta history. The next real Input phase commits pending releases/cancels and a neutral or trustworthy baseline without artificial presses. Do not drive an extra gameplay `Tick` merely to deliver interruption input from an unload callback. Shutdown closes the input epoch and discards pending events before game/session destruction.

Focus regain uses a source baseline obtained after the foundation has reset/reconciled platform state. A stale held poll from before focus loss is not a valid baseline. A truly held key can be adopted as held without a new press; a key released while unfocused must remain released. New source transitions after activation resume normal edge generation.

Simulation pause does not stop input commitment: the game can observe UI/unpause input with zero scaled simulation delta. Loss of focus/surface follows interruption rules instead. Any future fixed-timestep driver must consume events by an explicit tick boundary and must not repeat press edges across catch-up ticks.

Events and callbacks from an old input epoch or session generation are rejected. Sequence/timestamp overflow ends the epoch before reuse. A callback subscription belongs to the private host's input session; unregister/drain it before destroying callback storage, and never invoke game code from an upstream input callback.

## Rationale

A complete event stream can derive a held-state snapshot; held-state polls cannot reconstruct a complete event stream. Maintaining the session copy preserves feature 009's strongest invariant while providing the contact and timing data both primary platforms need. A reviewed public-interface foundation extension reuses its existing platform event ownership without opening private include boundaries.

## Consequences

### Positive

- Short transitions, independent touch contacts and interruption recovery have production-visible semantics.
- One pure normalizer and one commitment contract can run identical scenarios on MSVC and NDK Clang.
- Input discontinuity is explicit instead of becoming a stuck control or a full-screen pointer delta.

### Negative

- `InputSnapshot` evolves and its fixed-shape compile guards and all consumers must migrate together.
- A reviewed foundation revision is a real prerequisite; the current `IInput.h` cannot satisfy the decision.
- Bounded batches can discard input under overload; this is reported and recovered explicitly.
- No gamepad action mapping, IME composition API, persisted replay format or arbitrary device system is introduced here.

### Follow-up work

- [ ] Record affected-owner acceptance before implementing the new public input contract or changing the foundation pin.
- [ ] Complete the capability proof and reviewed pin update; preserve the exact Core math gateway and all non-math containment rules.
- [ ] Migrate the pure assembler, host subscription/drain lifetime, session commitment, Sandbox contact consumer and public-contract guards together.
- [ ] Add Android-native execution of the assembler/commitment suites; the three feature-009 suites are presently Windows-only.
- [ ] Correct the stale mouse-only source claim in review/closure documentation without claiming unobserved device acceptance.

## Validation

Compile Application public headers and consumers with MSVC and NDK Clang in Debug/Release; Windows also retains Automation. Run the same recorded engine-event scenarios headless on PC and native ARM64: collapsed key and mouse edges, two independent contacts, contact-ID reuse, lift/new-contact zero delta, Cancel-all, ordering, overflow, stale epochs, paused ticks, skipped rendering and focus/surface interruption.

Separately prove the production producer emits those events: desktop focus/key-up and short-click tests; Android API-31+ ARM64 Vulkan physical-device down/move/up/cancel, two-contact interaction, tap-between-ticks, Home/resume and confirmed native surface recreation. Correlate source event, translated event, committed sequence and consumer effect. Pure assembler success, build-only success or emulator translation cannot replace these legs. Missing hardware is Deferred and non-passing.

Require no native/foundation type in public input headers; no private foundation include; no allocation on the bounded collection/normalization path after initialization; no pending callback after host destruction; and no regression in Windows lifecycle, Android package, math convention or surface-resume gates. Validate the actual fixture/mutation negative control reaches the production input path.

## Revisit conditions

Revisit capacity from measured event bursts, expanded device/input requirements, different source threading, or fixed-timestep/replay consumers. If no maintained foundation revision supplies the proof, reopen the integration choice; do not approximate the missing signals with stale polls or silently broaden containment.

Rollback reverts the producer, public contract, all consumers and the foundation pin as one versioned change after draining subscriptions. The legacy path remains explicitly marked as lacking the new contact/event guarantees; rollback cannot retain a claim that first-class Android input acceptance passed. No persisted input format exists to migrate.

## References

- [Constitution](../../../.specify/memory/constitution.md), principles I, II, IV, V and VI
- [Runtime layers](../09-runtime-layers.md), Application contracts and private host ownership
- [Feature 009 closure](../../../specs/009-input-path/closure.md), production event, focus and pointer gaps
- [Architecture review R04 and R05](../Reviews/2026-10-31-aaa-architecture-review.md)
- [Pinned public IInput interface](../../../Engine/Foundation/TheForge/Common_3/OS/Interfaces/IInput.h)
- [Pinned Android producer](../../../Engine/Foundation/TheForge/Common_3/OS/Android/AndroidInput.cpp), touchscreen-or-mouse branch and touch cancellation translation
- [Private upstream touch processing](../../../Engine/Foundation/TheForge/Common_3/OS/Input/TouchInput.h), source evidence only, never an allowed JetEngine include
- [Current engine snapshot](../../../Engine/Source/Runtime/Application/Public/InputSnapshot.h)
