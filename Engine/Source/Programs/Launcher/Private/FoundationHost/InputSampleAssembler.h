#pragma once

#include "InputSnapshot.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::Launcher::Private {

// One frame's raw device reading, produced by the poll and consumed by the
// assembler in the same statement. Never stored.
//
// It deliberately carries **no foundation type**: no InputEnum, no port index,
// no device handle -- only a mask, four floats, and three flags. That is what
// lets InputSampleAssembler be a pure value transform, and therefore what puts
// every rule this feature is judged on -- edges, delta, sequence, interruption
// -- inside a headless test with no device and no window attached
// (data-model section 1, research R8).
//
// It carries no edges, no deltas, and no sequence. Those belong to the
// assembler, because only the assembler knows what came before.
struct DeviceReading final {
    // One bit per Application::InputButton, set when the device reported that
    // button non-zero this frame. See MakeHeldMask.
    Application::InputButtonMask held{0};
    // Buttons the poll observed active at some point during this interval that
    // are **not** held at poll time -- a press and release that collapsed
    // inside one sampling interval. FR-004 requires such a button to report
    // both edges in one sample while `down` stays clear, and `held` alone
    // cannot express that: it says only what is true at the instant of the
    // poll.
    //
    // **The desktop and phone polls both leave this zero, and that is
    // recorded rather than hidden.** The foundation exposes only
    // `inputGetValue` (state now) and `inputGetLastValue` (state at the
    // previous *platform* update, whose cadence is not this host's -- research
    // R3), so neither can answer "did this go down and come back up between my
    // last two samples". The rule lives here because it is a rule of the
    // contract, it is what a sub-frame or event-fed poll would populate, and
    // it costs one OR per frame. Bits also set in `held` are ignored, so a
    // contradictory reading cannot misreport.
    Application::InputButtonMask transient{0};
    // Pointer position in drawable-surface pixels, origin top-left, x right
    // and y down (research R5, contract C5). Reported as measured; a position
    // outside the surface is never clamped.
    float pointerX{0.0F};
    float pointerY{0.0F};
    // Whether a pointer position was reported at all this frame. False on a
    // phone with nothing touching the screen.
    bool hasPointer{false};
    // The two per-frame wheel flags the foundation reports. Scroll is a
    // direction, not a magnitude (research R12, contract C5).
    bool wheelUp{false};
    bool wheelDown{false};
};

// Packs `count` polled values into a held mask: bit i is set when values[i] is
// non-zero.
//
// **Non-zero, never `== 1.0f`.** The foundation's binding registration is
// additive and its poll sums a binding's elements, so a binding registered
// twice reads 2.0 for one held button. Comparing against 1.0 would report that
// button as *not held* -- the worst of the three possible outcomes. This is the
// half of the double-registration mitigation a test can reach; the other half
// is registering exactly once per session init (research R6, and research
// Appendix A.4 for why "once per process" is the wrong guard).
//
// A null `values` yields an empty mask. Values past the declared button count
// are ignored rather than shifted off the end of the mask.
[[nodiscard]] inline Application::InputButtonMask MakeHeldMask(const float* values,
                                                               std::size_t count) noexcept {
    if (values == nullptr) { return Application::InputButtonMask{0}; }
    constexpr std::size_t kMaxButtons = static_cast<std::size_t>(Application::InputButton::Count);
    const std::size_t limit = count < kMaxButtons ? count : kMaxButtons;
    Application::InputButtonMask mask{0};
    for (std::size_t index = 0; index < limit; ++index) {
        if (values[index] != 0.0F) { mask |= (Application::InputButtonMask{1} << index); }
    }
    return mask;
}

// Turns a device reading into the engine-owned snapshot, deriving everything
// the reading does not carry from its own retained state.
//
// **Ownership and affinity.** One of these is owned by the long-lived private
// host object, so it survives the device-reset Exit->Init cycle the host
// deliberately survives -- which is what makes "the previous mask" mean the
// previous mask *JetEngine published*, not the previous frame some other loop
// saw. It is **not thread-safe** and has no thread affinity of its own: it is
// plain state with no synchronization, driven exclusively from the frame
// thread, exactly as FR-007 and contract C11 require. Nothing in it may be
// touched from a second thread.
//
// **The previous mask is the assembler's own, and deliberately not the
// foundation's.** Do not "simplify" this into inputGetLastValue: see the note
// on previousHeld_ below.
class InputSampleAssembler final {
public:
    InputSampleAssembler() = default;

    InputSampleAssembler(const InputSampleAssembler&) = delete;
    InputSampleAssembler& operator=(const InputSampleAssembler&) = delete;

    // Publishes one sample. Advances the sequence on every call, including a
    // call whose reading is entirely zero and a call identical to the last one
    // (FR-006, contract C4).
    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceReading& reading) noexcept;

    // Publishes the interruption sample and re-baselines. Called when the
    // drawable surface is lost, the application is backgrounded, or focus is
    // lost -- every point at which JetEngine stops being able to observe what
    // the player is doing (FR-012, contract C7).
    //
    // The published sample reports **nothing held**, a **release edge for
    // everything that was held**, and **zero deltas**. A game that latched
    // something on a press unlatches it on that edge; without it, the latch
    // would survive an alt-tab with nothing left to clear it. The deltas are
    // zero rather than the distance accumulated while nothing was watching
    // (FR-013), and the position is carried forward, exactly as for any frame
    // that reports no pointer -- a defined value rather than a fabricated
    // origin.
    //
    // It is a published sample and takes the next sequence number, so C4 holds
    // across an interruption as it does everywhere else.
    //
    // Afterwards the next sample adopts a baseline: see Phase::Baseline.
    [[nodiscard]] Application::InputSnapshot Interrupt() noexcept;

    // The sequence the *next* published sample will carry.
    [[nodiscard]] std::uint64_t NextSequence() const noexcept { return sequence_; }

    // Whether the next sample adopts a baseline instead of deriving press
    // edges. True after construction and after any interruption.
    [[nodiscard]] bool IsBaselinePending() const noexcept { return phase_ == Phase::Baseline; }

private:
    // Whether the next sample adopts a baseline instead of deriving edges
    // (data-model section 2).
    //
    // `Baseline` is the state after construction and after every interruption:
    // the assembler knows what the device says *now* and nothing about how it
    // got there. The one sample it publishes in that state reports what is
    // genuinely held -- because that is the truth -- and emits **no** edges,
    // because an edge is a claim about an event, and no event was observed. A
    // player who alt-tabbed away holding a key and came back still holding it
    // must not see that key press a second time (FR-014, contract C8).
    // Ordinary derivation resumes on the sample after that.
    enum class Phase : std::uint8_t { Baseline, Normal };

    // The held mask of the last sample **this assembler produced** -- not the
    // last frame the platform layer saw. The two cadences diverge exactly when
    // it matters: the host skips Update whenever there is nothing drawable
    // while the platform loop keeps stepping its own previous-value array
    // underneath. Deriving against this mask is what makes a skipped frame
    // produce no backlog and a resume fabricate no press (research R3).
    //
    // **Do not "simplify" this into inputGetLastValue or inputGetValueReset.**
    // Those read the foundation's own previous-value array, and the objection
    // is not style, it is cadence. That array is stepped once per platform
    // update; this mask is stepped once per sample JetEngine *published*. The
    // two agree only while the host updates on every platform update, and they
    // diverge exactly where this feature is judged: the host returns early
    // from Update whenever there is nothing drawable, so across a surface
    // loss, a backgrounding, or any skipped frame the foundation's array has
    // moved on and this one has not. Deriving from the foundation's array
    // there would deliver a backlog of edges for frames no reader existed for
    // (FR-015), and would fabricate a press on resume for a key the player
    // never let go of (FR-014). It would also put both rules beyond any
    // headless test, because reaching them would need a real device.
    //
    // It changes **only when a sample is published**.
    Application::InputButtonMask previousHeld_{0};
    // The pointer position of the last sample that had one, and whether a
    // delta can be computed against it at all. False after construction and
    // after any interruption, so a sample with no comparable predecessor
    // reports a zero delta (FR-005, contract C6).
    float previousPointerX_{0.0F};
    float previousPointerY_{0.0F};
    bool hasPreviousPointer_{false};
    // Count of samples published. The first published sample carries 0.
    std::uint64_t sequence_{0};
    Phase phase_{Phase::Baseline};
};

inline Application::InputSnapshot InputSampleAssembler::Assemble(
    const DeviceReading& reading) noexcept {
    Application::InputSnapshot sample{};
    sample.down = reading.held;

    // Edges, derived here and nowhere else, so no reader -- engine, framework,
    // game, or test -- ever has to retain last frame's mask to answer "was
    // this pressed" (FR-002, contract C2).
    //
    // A button that went down and came back up inside this one interval is in
    // `transient` and not in `held`: it is reported by BOTH masks and by
    // neither `down` nor the next sample's `released` (FR-004). The two lines
    // below are symmetric, and the collapsed case falls out of that symmetry
    // rather than out of a branch. `transient & ~held` keeps a contradictory
    // reading -- a bit in both -- from fabricating an edge.
    //
    // A baseline sample emits neither. It adopts the current device state
    // without claiming any event produced it, which is the whole of the resume
    // rule (contract C8). The state itself is still reported: `down` is
    // assigned above, unconditionally, because what is held is a fact and not
    // an event.
    if (phase_ == Phase::Baseline) {
        phase_ = Phase::Normal;
    } else {
        const Application::InputButtonMask transient = reading.transient & ~reading.held;
        sample.pressed = (reading.held | transient) & ~previousHeld_;
        sample.released = (previousHeld_ | transient) & ~reading.held;
    }

    // The delta is DERIVED from consecutive positions, never taken from any
    // platform-supplied delta. The foundation's raw pointer delta is populated
    // on the desktop and is written to zero every frame and never set on
    // Android (research R4, confirmed against the pinned source in research
    // Appendix A.5), so taking it would give a phone that cannot look around
    // -- a defect only hardware would surface. Deriving from position is also
    // the only form expressed in the surface pixels FR-018 fixes: the raw
    // delta is in device counts, which are not pixels.
    if (reading.hasPointer) {
        sample.pointerX = reading.pointerX;
        sample.pointerY = reading.pointerY;
        if (hasPreviousPointer_) {
            sample.pointerDeltaX = reading.pointerX - previousPointerX_;
            sample.pointerDeltaY = reading.pointerY - previousPointerY_;
        }
        previousPointerX_ = reading.pointerX;
        previousPointerY_ = reading.pointerY;
        hasPreviousPointer_ = true;
    } else {
        // No pointer this frame. Report the last known position -- a defined
        // value rather than garbage or a fabricated origin -- and no delta.
        sample.pointerX = previousPointerX_;
        sample.pointerY = previousPointerY_;
        // Drop the comparable predecessor. A finger lifted at one corner and
        // put down at the other must not produce a full-screen delta on the
        // new touch's first frame; contract C6 names that case explicitly.
        hasPreviousPointer_ = false;
    }
    // Scroll is a per-frame DIRECTION, not a magnitude, because the foundation
    // reports the wheel as two independent per-frame flags rather than a
    // distance (research R12, contract C5). Both flags in one frame cancel to
    // zero, which is a stated answer rather than an accident of ordering. A
    // consumer that needs a magnitude reopens the contract.
    sample.scrollDelta = (reading.wheelUp ? 1.0F : 0.0F) - (reading.wheelDown ? 1.0F : 0.0F);

    // Updated ONLY here, on the publication path, and to what is genuinely
    // held rather than to what was observed: a collapsed press is over, so it
    // must not look held to the next sample.
    //
    // Because this is the only writer, a frame the host does not update leaves
    // it exactly as it was -- which is the whole of FR-015. Edges are a
    // function of what JetEngine actually published, so a gap in which the
    // device changed produces current state on the next sample and never a
    // replay of what happened while nothing was watching (contract C9).
    previousHeld_ = reading.held;

    // Assigned before the increment, so the first published sample carries 0.
    // The increment is unconditional: a zeroed reading and a reading identical
    // to the last one both produce a genuinely new sample, and a reader must
    // be able to say so without comparing a single value (FR-006, contract C4).
    sample.sampleSequence = sequence_;
    ++sequence_;
    return sample;
}

inline Application::InputSnapshot InputSampleAssembler::Interrupt() noexcept {
    Application::InputSnapshot sample{};
    // Nothing is held any more, and everything that was held is released.
    // Both halves matter: `down` alone would leave a game that acts on edges
    // holding a latch forever, and `released` alone would leave one that acts
    // on state driving into a wall (contract C7).
    sample.down = 0;
    sample.pressed = 0;
    sample.released = previousHeld_;
    // Deltas are zero, never the distance covered while nothing was watching
    // (FR-013). The position is carried forward for the same reason a frame
    // with no pointer carries it forward: it is the only defined answer.
    sample.pointerX = previousPointerX_;
    sample.pointerY = previousPointerY_;
    sample.sampleSequence = sequence_;
    ++sequence_;

    previousHeld_ = 0;
    // No comparable predecessor survives an interruption. The pointer may have
    // travelled the width of the screen while the surface was gone, and
    // reporting that as one frame's movement would fling a look control across
    // the world on the first frame back.
    hasPreviousPointer_ = false;
    phase_ = Phase::Baseline;
    return sample;
}

} // namespace JetEngine::Launcher::Private
