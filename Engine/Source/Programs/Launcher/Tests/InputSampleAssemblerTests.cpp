// Headless suite for the private host's input assembler.
//
// Every case here runs with no device, no window, and no graphics device: the
// assembler is a pure value transform over its own retained state, which is
// what puts the rules stories 2, 3, and 4 are judged on inside an automated
// suite at all (spec FR-027, SC-008, research R8).
#include "TestFramework.h"

#include "InputSampleAssembler.h"

#include <cstddef>

namespace {

using namespace JetEngine;
using Application::InputButton;
using Application::InputButtonMask;
using Application::ToInputButtonMask;
using Launcher::Private::DeviceReading;
using Launcher::Private::InputSampleAssembler;
using Launcher::Private::MakeHeldMask;

constexpr std::size_t kButtonCount = static_cast<std::size_t>(InputButton::Count);

// A polled-value array with every declared button released.
struct PolledValues final {
    float values[kButtonCount] = {};

    PolledValues& Set(InputButton button, float value) {
        values[static_cast<std::size_t>(button)] = value;
        return *this;
    }

    [[nodiscard]] InputButtonMask Mask() const { return MakeHeldMask(values, kButtonCount); }
};

DeviceReading Held(InputButtonMask held) {
    DeviceReading reading{};
    reading.held = held;
    return reading;
}

// A reading whose pointer is at a stated surface position.
DeviceReading At(float x, float y) {
    DeviceReading reading{};
    reading.pointerX = x;
    reading.pointerY = y;
    reading.hasPointer = true;
    return reading;
}

// A reading with no pointer at all -- a phone with nothing touching the
// screen. The position fields are deliberately non-zero garbage so a test can
// tell "carried the previous position forward" from "happened to read zero".
DeviceReading NoPointer() {
    DeviceReading reading{};
    reading.pointerX = 999.0F;
    reading.pointerY = -999.0F;
    reading.hasPointer = false;
    return reading;
}

// ---------------------------------------------------------------------------
// T011 -- the held mask (research R6)
// ---------------------------------------------------------------------------

JET_TEST("MakeHeldMask treats any non-zero polled value as held, exactly once") {
    // 0 is the only value that means released. Everything else -- including
    // the 2.0 a doubly-registered binding produces, a fractional analog
    // reading, and a negative multiplier -- means held, and means held ONCE.
    // This is the case that fails if someone tidies the comparison back to
    // `== 1.0f`.
    JET_CHECK(PolledValues().Set(InputButton::W, 0.0F).Mask() == 0);
    JET_CHECK(PolledValues().Set(InputButton::W, 1.0F).Mask() ==
              ToInputButtonMask(InputButton::W));
    JET_CHECK(PolledValues().Set(InputButton::W, 2.0F).Mask() ==
              ToInputButtonMask(InputButton::W));
    JET_CHECK(PolledValues().Set(InputButton::W, 0.5F).Mask() ==
              ToInputButtonMask(InputButton::W));
    JET_CHECK(PolledValues().Set(InputButton::W, -1.0F).Mask() ==
              ToInputButtonMask(InputButton::W));
}

JET_TEST("MakeHeldMask sets one bit per button and leaves the rest clear") {
    const InputButtonMask mask = PolledValues()
                                     .Set(InputButton::Escape, 1.0F)
                                     .Set(InputButton::D, 2.0F)
                                     .Set(InputButton::MouseMiddle, 0.25F)
                                     .Mask();
    JET_CHECK(mask == (ToInputButtonMask(InputButton::Escape) | ToInputButtonMask(InputButton::D) |
                       ToInputButtonMask(InputButton::MouseMiddle)));

    // Every declared button maps to its own distinct bit, and nothing sets a
    // bit outside the declared range.
    InputButtonMask seen{0};
    for (std::size_t index = 0; index < kButtonCount; ++index) {
        const auto button = static_cast<InputButton>(index);
        const InputButtonMask single = PolledValues().Set(button, 1.0F).Mask();
        JET_CHECK(single == ToInputButtonMask(button));
        JET_CHECK((seen & single) == 0);
        seen |= single;
    }
    JET_CHECK(seen == ((InputButtonMask{1} << kButtonCount) - 1));
}

JET_TEST("MakeHeldMask is defined for an empty, null, or over-long reading") {
    JET_CHECK(MakeHeldMask(nullptr, 8) == 0);
    const float none[1] = {0.0F};
    JET_CHECK(MakeHeldMask(none, 0) == 0);

    // A caller that supplies more values than there are declared buttons must
    // not shift a bit off the end of the mask.
    float overLong[kButtonCount + 4] = {};
    for (float& value : overLong) { value = 1.0F; }
    JET_CHECK(MakeHeldMask(overLong, kButtonCount + 4) ==
              ((InputButtonMask{1} << kButtonCount) - 1));
}

// ---------------------------------------------------------------------------
// T012 -- the sample sequence (FR-006, contract C4)
// ---------------------------------------------------------------------------

JET_TEST("The sample sequence starts at zero and advances by exactly one") {
    InputSampleAssembler assembler;
    JET_CHECK(assembler.NextSequence() == 0);

    for (std::uint64_t expected = 0; expected < 8; ++expected) {
        const auto sample = assembler.Assemble(Held(ToInputButtonMask(InputButton::Space)));
        JET_CHECK(sample.sampleSequence == expected);
        JET_CHECK(assembler.NextSequence() == expected + 1);
    }
}

JET_TEST("The sample sequence advances for a zeroed sample") {
    InputSampleAssembler assembler;
    JET_CHECK(assembler.Assemble(DeviceReading{}).sampleSequence == 0);
    JET_CHECK(assembler.Assemble(DeviceReading{}).sampleSequence == 1);
    JET_CHECK(assembler.Assemble(DeviceReading{}).sampleSequence == 2);
}

JET_TEST("The sample sequence advances for two identical consecutive readings") {
    InputSampleAssembler assembler;
    const DeviceReading reading = Held(ToInputButtonMask(InputButton::MouseLeft));

    const auto first = assembler.Assemble(reading);
    const auto second = assembler.Assemble(reading);

    // Same picture of the device, different samples. A reader can tell a new
    // sample from a repeat without inspecting a single value.
    JET_CHECK(first.down == second.down);
    JET_CHECK(second.sampleSequence == first.sampleSequence + 1);
}

// ---------------------------------------------------------------------------
// T013 -- what an assembled sample reports about held buttons
// ---------------------------------------------------------------------------

JET_TEST("An assembled sample reports exactly the reading's held mask") {
    InputSampleAssembler assembler;

    const InputButtonMask pair =
        ToInputButtonMask(InputButton::W) | ToInputButtonMask(InputButton::MouseRight);
    JET_CHECK(assembler.Assemble(Held(pair)).down == pair);
    JET_CHECK(assembler.Assemble(DeviceReading{}).down == 0);
    JET_CHECK(assembler.Assemble(Held(ToInputButtonMask(InputButton::Down))).down ==
              ToInputButtonMask(InputButton::Down));
}

JET_TEST("A held button is reported held on every one of 100 consecutive samples") {
    // SC-001. A single sample does not meet the threshold.
    InputSampleAssembler assembler;
    const DeviceReading reading = Held(ToInputButtonMask(InputButton::A));

    std::size_t heldCount = 0;
    for (std::size_t frame = 0; frame < 100; ++frame) {
        const auto sample = assembler.Assemble(reading);
        if (sample.IsDown(InputButton::A)) { ++heldCount; }
    }
    JET_CHECK(heldCount == 100);
}

// ---------------------------------------------------------------------------
// T015 -- the pointer position and the derived delta (FR-005, contract C6)
// ---------------------------------------------------------------------------

JET_TEST("The pointer delta is the difference between consecutive positions") {
    InputSampleAssembler assembler;
    (void)assembler.Assemble(At(100.0F, 200.0F));

    const auto moved = assembler.Assemble(At(112.5F, 190.0F));
    JET_CHECK(moved.pointerX == 112.5F);
    JET_CHECK(moved.pointerY == 190.0F);
    JET_CHECK(moved.pointerDeltaX == 12.5F);
    JET_CHECK(moved.pointerDeltaY == -10.0F);

    // Signs follow the surface convention on both axes: x right, y down.
    const auto back = assembler.Assemble(At(100.0F, 200.0F));
    JET_CHECK(back.pointerDeltaX == -12.5F);
    JET_CHECK(back.pointerDeltaY == 10.0F);

    // A pointer that does not move reports a zero delta while still reporting
    // its position.
    const auto still = assembler.Assemble(At(100.0F, 200.0F));
    JET_CHECK(still.pointerX == 100.0F);
    JET_CHECK(still.pointerDeltaX == 0.0F);
    JET_CHECK(still.pointerDeltaY == 0.0F);
}

JET_TEST("The first sample's pointer delta is exactly zero") {
    // There is no comparable predecessor, so the delta is zero rather than the
    // distance from the origin -- the defect that makes a look control jump on
    // the first frame.
    InputSampleAssembler assembler;
    const auto first = assembler.Assemble(At(640.0F, 360.0F));
    JET_CHECK(first.pointerX == 640.0F);
    JET_CHECK(first.pointerY == 360.0F);
    JET_CHECK(first.pointerDeltaX == 0.0F);
    JET_CHECK(first.pointerDeltaY == 0.0F);
}

JET_TEST("A sample with no pointer keeps the previous position and reports no delta") {
    InputSampleAssembler assembler;
    (void)assembler.Assemble(At(50.0F, 60.0F));
    (void)assembler.Assemble(At(70.0F, 80.0F));

    const auto lifted = assembler.Assemble(NoPointer());
    // The last known position, not the reading's garbage and not zero: the
    // contract requires a defined value, and "where it last was" is the only
    // defined value available.
    JET_CHECK(lifted.pointerX == 70.0F);
    JET_CHECK(lifted.pointerY == 80.0F);
    JET_CHECK(lifted.pointerDeltaX == 0.0F);
    JET_CHECK(lifted.pointerDeltaY == 0.0F);
}

JET_TEST("The first sample of a new touch reports a zero delta") {
    // C6: a delta requires a comparable predecessor, and the position from
    // before a lift is not one. Without this a finger lifted at one corner and
    // put down at the other produces a full-screen false movement on its first
    // frame.
    InputSampleAssembler assembler;
    (void)assembler.Assemble(At(10.0F, 10.0F));
    (void)assembler.Assemble(NoPointer());

    const auto newTouch = assembler.Assemble(At(900.0F, 500.0F));
    JET_CHECK(newTouch.pointerX == 900.0F);
    JET_CHECK(newTouch.pointerY == 500.0F);
    JET_CHECK(newTouch.pointerDeltaX == 0.0F);
    JET_CHECK(newTouch.pointerDeltaY == 0.0F);

    // Ordinary derivation resumes on the sample after that.
    const auto dragged = assembler.Assemble(At(910.0F, 495.0F));
    JET_CHECK(dragged.pointerDeltaX == 10.0F);
    JET_CHECK(dragged.pointerDeltaY == -5.0F);
}

JET_TEST("A pointer position outside the surface is reported as measured") {
    // Never clamped: clamping would invent a position the player is not
    // pointing at and would destroy the fact that the pointer left the window
    // (research R5, contract C5).
    InputSampleAssembler assembler;
    (void)assembler.Assemble(At(0.0F, 0.0F));
    const auto outside = assembler.Assemble(At(-40.0F, 1500.0F));
    JET_CHECK(outside.pointerX == -40.0F);
    JET_CHECK(outside.pointerY == 1500.0F);
    JET_CHECK(outside.pointerDeltaX == -40.0F);
    JET_CHECK(outside.pointerDeltaY == 1500.0F);
}

// ---------------------------------------------------------------------------
// T017a -- scroll is a per-frame direction, not a magnitude (FR-016, C5)
// ---------------------------------------------------------------------------

JET_TEST("scrollDelta reports a per-frame wheel direction of +1, -1, or 0") {
    InputSampleAssembler assembler;

    DeviceReading up{};
    up.wheelUp = true;
    JET_CHECK(assembler.Assemble(up).scrollDelta == 1.0F);

    DeviceReading down{};
    down.wheelDown = true;
    JET_CHECK(assembler.Assemble(down).scrollDelta == -1.0F);

    JET_CHECK(assembler.Assemble(DeviceReading{}).scrollDelta == 0.0F);

    // Both flags in one frame cancel. The foundation reports wheel up and
    // wheel down as two independent per-frame flags, so "both" is reachable
    // and needs a defined answer rather than an accident of evaluation order.
    DeviceReading both{};
    both.wheelUp = true;
    both.wheelDown = true;
    JET_CHECK(assembler.Assemble(both).scrollDelta == 0.0F);
}

JET_TEST("scrollDelta does not accumulate across frames") {
    // A direction, not a distance: three consecutive wheel-up frames report
    // +1 each, never +1, +2, +3.
    InputSampleAssembler assembler;
    DeviceReading up{};
    up.wheelUp = true;
    JET_CHECK(assembler.Assemble(up).scrollDelta == 1.0F);
    JET_CHECK(assembler.Assemble(up).scrollDelta == 1.0F);
    JET_CHECK(assembler.Assemble(up).scrollDelta == 1.0F);
    JET_CHECK(assembler.Assemble(DeviceReading{}).scrollDelta == 0.0F);
}
// ---------------------------------------------------------------------------
// T026-T029 -- press and release edges (US2: FR-002, FR-003, FR-004,
// contract C2, C3)
// ---------------------------------------------------------------------------

// A reading whose button went down and came back up entirely inside one
// sampling interval: not held at poll time, but observed active during the
// interval. See DeviceReading::transient for what can and cannot produce one.
DeviceReading Transient(InputButtonMask buttons) {
    DeviceReading reading{};
    reading.transient = buttons;
    return reading;
}

JET_TEST("Up, down, down, down, up, up yields exactly one press and exactly one release") {
    // The independent test for user story 2, written as the assembler sees it.
    InputSampleAssembler assembler;
    const InputButtonMask space = ToInputButtonMask(InputButton::Space);
    const DeviceReading up{};
    const DeviceReading down = Held(space);

    const DeviceReading script[] = {up, down, down, down, up, up};
    bool pressedAt[6] = {};
    bool releasedAt[6] = {};
    bool heldAt[6] = {};
    for (std::size_t frame = 0; frame < 6; ++frame) {
        const auto sample = assembler.Assemble(script[frame]);
        pressedAt[frame] = sample.WasPressed(InputButton::Space);
        releasedAt[frame] = sample.WasReleased(InputButton::Space);
        heldAt[frame] = sample.IsDown(InputButton::Space);
    }

    // Exactly one press, on the first sample that saw it down.
    JET_CHECK(!pressedAt[0]);
    JET_CHECK(pressedAt[1]);
    JET_CHECK(!pressedAt[2]);
    JET_CHECK(!pressedAt[3]);
    JET_CHECK(!pressedAt[4]);
    JET_CHECK(!pressedAt[5]);

    // Exactly one release, on the first sample that saw it up again -- never
    // on the sample that saw it down for the last time.
    JET_CHECK(!releasedAt[0]);
    JET_CHECK(!releasedAt[1]);
    JET_CHECK(!releasedAt[2]);
    JET_CHECK(!releasedAt[3]);
    JET_CHECK(releasedAt[4]);
    JET_CHECK(!releasedAt[5]);

    // Held on the three middle samples and on none of the others. FR-003 asks
    // for held on every frame it is held, not only on the edges.
    JET_CHECK(!heldAt[0]);
    JET_CHECK(heldAt[1]);
    JET_CHECK(heldAt[2]);
    JET_CHECK(heldAt[3]);
    JET_CHECK(!heldAt[4]);
    JET_CHECK(!heldAt[5]);
}

JET_TEST("A button pressed and released inside one interval reports both edges and is not held") {
    // FR-004. This is also the case that fails the moment edges are derived
    // from the foundation's own previous-value store instead of the
    // assembler's: that store is stepped by the platform loop, so it cannot
    // answer a question about an interval JetEngine defines (research R3).
    InputSampleAssembler assembler;
    const InputButtonMask mouse = ToInputButtonMask(InputButton::MouseLeft);
    (void)assembler.Assemble(DeviceReading{}); // Leave the construction baseline.

    const auto collapsed = assembler.Assemble(Transient(mouse));
    JET_CHECK(collapsed.WasPressed(InputButton::MouseLeft));
    JET_CHECK(collapsed.WasReleased(InputButton::MouseLeft));
    JET_CHECK(!collapsed.IsDown(InputButton::MouseLeft));

    // And it leaves nothing behind: the next ordinary sample reports neither
    // edge, because the collapsed pair was already accounted for.
    const auto after = assembler.Assemble(DeviceReading{});
    JET_CHECK(!after.WasPressed(InputButton::MouseLeft));
    JET_CHECK(!after.WasReleased(InputButton::MouseLeft));
    JET_CHECK(!after.IsDown(InputButton::MouseLeft));
}

JET_TEST("A collapsed press on a button already held reports no second press") {
    // The transient bit must not fabricate an edge for a button the previous
    // sample already reported held.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::D);
    (void)assembler.Assemble(DeviceReading{});
    const auto pressed = assembler.Assemble(Held(key));
    JET_CHECK(pressed.WasPressed(InputButton::D));

    DeviceReading heldAndTransient = Held(key);
    heldAndTransient.transient = key; // Contradictory reading; must not misreport.
    const auto again = assembler.Assemble(heldAndTransient);
    JET_CHECK(!again.WasPressed(InputButton::D));
    JET_CHECK(!again.WasReleased(InputButton::D));
    JET_CHECK(again.IsDown(InputButton::D));
}

JET_TEST("100 press-and-release cycles produce zero missing and zero duplicate edges") {
    // SC-002. A single cycle meets neither threshold, so the count is the
    // whole point of the case.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::W);
    // Leave the construction baseline first, so all 100 cycles are ordinary
    // derivation rather than 99 plus one baseline adoption.
    (void)assembler.Assemble(DeviceReading{});

    std::size_t presses = 0;
    std::size_t releases = 0;
    std::size_t heldSamples = 0;
    for (std::size_t cycle = 0; cycle < 100; ++cycle) {
        // Down for two samples, then up for two: long enough that a duplicate
        // edge on the second sample of either half would be counted.
        const auto down1 = assembler.Assemble(Held(key));
        const auto down2 = assembler.Assemble(Held(key));
        const auto up1 = assembler.Assemble(DeviceReading{});
        const auto up2 = assembler.Assemble(DeviceReading{});
        for (const auto& sample : {down1, down2, up1, up2}) {
            if (sample.WasPressed(InputButton::W)) { ++presses; }
            if (sample.WasReleased(InputButton::W)) { ++releases; }
            if (sample.IsDown(InputButton::W)) { ++heldSamples; }
        }
    }
    JET_CHECK(presses == 100);
    JET_CHECK(releases == 100);
    JET_CHECK(heldSamples == 200);
}

JET_TEST("A button held across 100 consecutive samples presses once and never releases") {
    // SC-001 stated as an edge property rather than only as a held property:
    // one press at the start, no release anywhere, held throughout.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::A);
    (void)assembler.Assemble(DeviceReading{});

    std::size_t presses = 0;
    std::size_t releases = 0;
    std::size_t heldSamples = 0;
    for (std::size_t frame = 0; frame < 100; ++frame) {
        const auto sample = assembler.Assemble(Held(key));
        if (sample.WasPressed(InputButton::A)) { ++presses; }
        if (sample.WasReleased(InputButton::A)) { ++releases; }
        if (sample.IsDown(InputButton::A)) { ++heldSamples; }
    }
    JET_CHECK(presses == 1);
    JET_CHECK(releases == 0);
    JET_CHECK(heldSamples == 100);
}

JET_TEST("No bit is ever in both released and down, across every sample a full run produces") {
    // Contract C3, checked over the union of the shapes the cases above drive:
    // ordinary press and release, a collapsed pair, a long hold, and zeroed
    // samples. A bit reported released while also reported held would make a
    // consumer's "unlatch on release" and "act while held" disagree inside one
    // frame.
    InputSampleAssembler assembler;
    const InputButtonMask w = ToInputButtonMask(InputButton::W);
    const InputButtonMask mouse = ToInputButtonMask(InputButton::MouseLeft);

    DeviceReading heldAndTransient = Held(w);
    heldAndTransient.transient = mouse;

    const DeviceReading script[] = {
        DeviceReading{},  Held(w),         Held(w), DeviceReading{},
        Transient(mouse), Held(w | mouse), Held(w), heldAndTransient,
        DeviceReading{},  DeviceReading{},
    };
    for (const DeviceReading& reading : script) {
        const auto sample = assembler.Assemble(reading);
        JET_CHECK((sample.released & sample.down) == 0);
        // The other half of the same invariant: a bit reported pressed is
        // reported held too, unless the press and release collapsed into this
        // one sample.
        JET_CHECK((sample.pressed & ~(sample.down | sample.released)) == 0);
    }
}

} // namespace
