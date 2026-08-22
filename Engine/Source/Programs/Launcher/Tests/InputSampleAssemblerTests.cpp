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

} // namespace
