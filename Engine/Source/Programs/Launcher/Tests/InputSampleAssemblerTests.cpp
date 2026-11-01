// Headless suite for the private host's input assembler and its focus tracker.
//
// Every case here runs with no device, no window, and no graphics device: the
// assembler is a pure value transform over its own retained state, which is
// what puts the rules stories 2, 3, and 4 are judged on inside an automated
// suite at all (spec FR-027, SC-008, research R8). The focus cases at the end
// are the same argument applied to contract C7's third trigger: what the host
// decides about focus is a pure decision over one flag, so it is measured here
// rather than only read.
#include "TestFramework.h"

#include "InputFocusTracker.h"
#include "InputSampleAssembler.h"

#include <cstddef>
#include <cstdint>

namespace {
using JetEngine::Launcher::Private::DeviceEventBatch;
using JetEngine::Application::InputEventKind;

DeviceEventBatch EventBaseline(std::uint64_t epoch = 1) {
    DeviceEventBatch batch{}; batch.sourceEpoch = epoch;
    batch.focused = true; batch.baselineTrustworthy = true;
    return batch;
}
void AddDeviceEvent(DeviceEventBatch& batch, InputEventKind kind, std::uint64_t sequence,
                    JetEngine::Application::InputButton button = JetEngine::Application::InputButton::Count,
                    std::uint64_t contact = 0, float x = 0, float y = 0) {
    auto& event = batch.values[batch.count++]; event.kind = kind; event.sequence = sequence;
    event.observedMicroseconds = sequence * 100; event.button = button;
    event.contactKey = contact; event.x = x; event.y = y;
}
}

JET_TEST("Ordered source preserves collapsed button edges and their actual order") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ButtonUp, 2, JetEngine::Application::InputButton::W);
    const auto sample = assembler.Assemble(batch);
    JET_CHECK(sample.WasPressed(JetEngine::Application::InputButton::W));
    JET_CHECK(sample.WasReleased(JetEngine::Application::InputButton::W));
    JET_CHECK(!sample.IsDown(JetEngine::Application::InputButton::W));
    JET_CHECK(sample.events.count == 2);
    JET_CHECK(sample.events.values[0].kind == InputEventKind::ButtonDown);
    JET_CHECK(sample.events.values[1].kind == InputEventKind::ButtonUp);
}

JET_TEST("Ordered touch is independent of mouse and each activation has its own delta") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 1, JetEngine::Application::InputButton::Count, 11, 10, 20);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 2, JetEngine::Application::InputButton::Count, 22, 100, 200);
    AddDeviceEvent(batch, InputEventKind::ContactMove, 3, JetEngine::Application::InputButton::Count, 11, 14, 17);
    const auto sample = assembler.Assemble(batch);
    JET_CHECK(sample.contactCount == 2);
    JET_CHECK(sample.contacts[0].deltaX == 4 && sample.contacts[0].deltaY == -3);
    JET_CHECK(sample.contacts[1].deltaX == 0 && sample.contacts[1].deltaY == 0);
    JET_CHECK(!sample.IsDown(JetEngine::Application::InputButton::MouseLeft));
    JET_CHECK(sample.pointerDeltaX == 0 && sample.pointerDeltaY == 0);
    JET_CHECK(sample.contacts[0].id != sample.contacts[1].id);
}

JET_TEST("Ordered lift and reused source contact start a new zero-delta activation") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 1, JetEngine::Application::InputButton::Count, 7, 10, 20);
    const auto first = assembler.Assemble(batch);
    batch.count = 0;
    AddDeviceEvent(batch, InputEventKind::ContactUp, 2, JetEngine::Application::InputButton::Count, 7, 11, 20);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 3, JetEngine::Application::InputButton::Count, 7, 900, 800);
    const auto second = assembler.Assemble(batch);
    JET_CHECK(second.contactCount == 1 && second.contacts[0].id != first.contacts[0].id);
    JET_CHECK(second.contacts[0].deltaX == 0 && second.contacts[0].deltaY == 0);
}

JET_TEST("Ordered interruption is pending until the next real sample and cancels active state") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 2, JetEngine::Application::InputButton::Count, 7, 10, 20);
    const auto first = assembler.Assemble(batch);
    const auto sequence = assembler.NextSequence(); assembler.QueueInterruption();
    JET_CHECK(assembler.NextSequence() == sequence);
    batch.count = 0; batch.focused = false;
    const auto cancelled = assembler.Assemble(batch);
    JET_CHECK(cancelled.inputEpoch > first.inputEpoch && cancelled.discontinuity);
    JET_CHECK(cancelled.WasReleased(JetEngine::Application::InputButton::W));
    JET_CHECK(cancelled.down == 0 && cancelled.contactCount == 0);
    JET_CHECK(cancelled.events.count == 2);
    const auto neutral = assembler.Assemble(batch);
    JET_CHECK(neutral.events.count == 0 && neutral.released == 0);
}

JET_TEST("Ordered overflow discards partial events and adopts only a fresh source baseline") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    const auto first = assembler.Assemble(batch);
    batch.count = JetEngine::Application::kInputEventCapacity + 1;
    const auto lost = assembler.Assemble(batch);
    JET_CHECK(lost.discontinuity && lost.down == 0 && lost.inputEpoch > first.inputEpoch);
    JET_CHECK(lost.events.count == 1 && lost.WasReleased(JetEngine::Application::InputButton::W));
    batch = EventBaseline(2); batch.baselineHeld = JetEngine::Application::ToInputButtonMask(JetEngine::Application::InputButton::W);
    const auto baseline = assembler.Assemble(batch);
    JET_CHECK(baseline.IsDown(JetEngine::Application::InputButton::W) && baseline.pressed == 0);
}

JET_TEST("Ordered stale epochs are ignored and timestamp regression cancels committed state") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(2); (void)assembler.Assemble(batch);
    auto stale = EventBaseline(1); AddDeviceEvent(stale, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    JET_CHECK(assembler.Assemble(stale).down == 0);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    (void)assembler.Assemble(batch); batch.count = 0;
    AddDeviceEvent(batch, InputEventKind::ButtonUp, 2, JetEngine::Application::InputButton::W);
    batch.values[0].observedMicroseconds = 99;
    const auto rejected = assembler.Assemble(batch);
    JET_CHECK(rejected.discontinuity && rejected.down == 0);
    JET_CHECK(rejected.WasReleased(JetEngine::Application::InputButton::W));
}

JET_TEST("Ordered contact capacity violation cancels the entire incomplete batch") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    for (std::uint64_t i = 1; i <= 11; ++i) AddDeviceEvent(batch, InputEventKind::ContactDown, i,
        JetEngine::Application::InputButton::Count, i, 10, 20);
    const auto rejected = assembler.Assemble(batch);
    JET_CHECK(rejected.discontinuity && rejected.contactCount == 0 && rejected.events.count == 0);
}

JET_TEST("Ordered Down Up Down retains both edges with final held state") {
    JetEngine::Launcher::Private::InputSampleAssembler assembler;
    auto batch = EventBaseline(); (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ButtonUp, 2, JetEngine::Application::InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 3, JetEngine::Application::InputButton::W);
    const auto sample = assembler.Assemble(batch);
    JET_CHECK(sample.IsDown(JetEngine::Application::InputButton::W));
    JET_CHECK(sample.WasPressed(JetEngine::Application::InputButton::W));
    JET_CHECK(sample.WasReleased(JetEngine::Application::InputButton::W));
    JET_CHECK(sample.events.count == 3);
}

JET_TEST("Ordered counters close before reuse rather than wrapping samples epochs or identities") {
    using JetEngine::Launcher::Private::InputAssemblyLimits;
    auto batch = EventBaseline();
    InputAssemblyLimits limits{}; limits.samples = 2;
    JetEngine::Launcher::Private::InputSampleAssembler sampleLimited(limits);
    JET_CHECK(sampleLimited.Assemble(batch).sampleSequence == 0);
    JET_CHECK(sampleLimited.Assemble(batch).sampleSequence == 1);
    (void)sampleLimited.Assemble(batch); JET_CHECK(sampleLimited.IsClosed());
    limits = {}; limits.epochs = 1;
    JetEngine::Launcher::Private::InputSampleAssembler epochLimited(limits);
    (void)epochLimited.Assemble(batch); epochLimited.QueueInterruption();
    (void)epochLimited.Assemble(batch); JET_CHECK(epochLimited.IsClosed());
    limits = {}; limits.activations = 1;
    JetEngine::Launcher::Private::InputSampleAssembler contactLimited(limits);
    (void)contactLimited.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 1, JetEngine::Application::InputButton::Count, 1, 0, 0);
    (void)contactLimited.Assemble(batch); batch.count = 0;
    AddDeviceEvent(batch, InputEventKind::ContactUp, 2, JetEngine::Application::InputButton::Count, 1, 0, 0);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 3, JetEngine::Application::InputButton::Count, 2, 0, 0);
    (void)contactLimited.Assemble(batch); JET_CHECK(contactLimited.IsClosed());
    limits = {}; limits.events = 1;
    JetEngine::Launcher::Private::InputSampleAssembler eventLimited(limits);
    batch = EventBaseline(); (void)eventLimited.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, JetEngine::Application::InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ButtonUp, 2, JetEngine::Application::InputButton::W);
    (void)eventLimited.Assemble(batch); JET_CHECK(eventLimited.IsClosed());
}

namespace {

using namespace JetEngine;
using Application::InputButton;
using Application::InputButtonMask;
using Application::ToInputButtonMask;
using Launcher::Private::DeviceReading;
using Launcher::Private::InputFocusTracker;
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
// ---------------------------------------------------------------------------
// T042-T045 -- interruption and resume (US4: FR-012, FR-013, FR-014, FR-015,
// contract C7, C8, C9)
// ---------------------------------------------------------------------------

JET_TEST("An interruption publishes nothing held, a release for everything held, and no deltas") {
    // FR-012, contract C7. A game that latched something on a press can
    // unlatch it on this edge; without the edge the latch would survive an
    // alt-tab with nothing to clear it.
    InputSampleAssembler assembler;
    const InputButtonMask held =
        ToInputButtonMask(InputButton::W) | ToInputButtonMask(InputButton::MouseLeft);

    (void)assembler.Assemble(DeviceReading{});
    DeviceReading moving = At(400.0F, 300.0F);
    moving.held = held;
    (void)assembler.Assemble(moving);
    moving = At(460.0F, 280.0F);
    moving.held = held;
    const auto lastOrdinary = assembler.Assemble(moving);
    JET_CHECK(lastOrdinary.down == held);
    JET_CHECK(lastOrdinary.pointerDeltaX == 60.0F);

    const auto interruption = assembler.Interrupt();
    JET_CHECK(interruption.down == 0);
    JET_CHECK(interruption.released == held);
    JET_CHECK(interruption.pressed == 0);
    // FR-013: the deltas are zeroed rather than reporting whatever distance
    // accumulated while the application was not observing.
    JET_CHECK(interruption.pointerDeltaX == 0.0F);
    JET_CHECK(interruption.pointerDeltaY == 0.0F);
    JET_CHECK(interruption.scrollDelta == 0.0F);
    // The position is carried forward, like any frame with no pointer
    // reported: a defined value rather than a fabricated origin.
    JET_CHECK(interruption.pointerX == 460.0F);
    JET_CHECK(interruption.pointerY == 280.0F);
    // It is a published sample, so it takes the next sequence number and the
    // one after it goes to the next sample. C4 holds across an interruption.
    JET_CHECK(interruption.sampleSequence == 3);
    JET_CHECK(assembler.NextSequence() == 4);
    JET_CHECK(assembler.IsBaselinePending());
}

JET_TEST("An interruption with nothing held still publishes a defined, empty sample") {
    InputSampleAssembler assembler;
    (void)assembler.Assemble(DeviceReading{});

    const auto interruption = assembler.Interrupt();
    JET_CHECK(interruption.down == 0);
    JET_CHECK(interruption.pressed == 0);
    JET_CHECK(interruption.released == 0);
    JET_CHECK(interruption.sampleSequence == 1);
}

JET_TEST("The first sample after a resume reports what is held and emits no press edge") {
    // FR-014, SC-004, contract C8. The player alt-tabbed away holding a key
    // and came back still holding it. `down` reports the truth, because it is
    // the truth; a press edge would be a lie about an event that never
    // happened, and a game that acts on presses would act twice.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::W);

    (void)assembler.Assemble(DeviceReading{});
    (void)assembler.Assemble(Held(key));
    const auto interruption = assembler.Interrupt();
    JET_CHECK(interruption.released == key);

    const auto resumed = assembler.Assemble(Held(key));
    JET_CHECK(resumed.IsDown(InputButton::W));
    JET_CHECK(!resumed.WasPressed(InputButton::W));
    JET_CHECK(!resumed.WasReleased(InputButton::W));
    JET_CHECK(!assembler.IsBaselinePending());

    // Ordinary derivation resumes on the following sample: still held, still
    // no edge; then let go, and exactly one release.
    const auto next = assembler.Assemble(Held(key));
    JET_CHECK(next.IsDown(InputButton::W));
    JET_CHECK(!next.WasPressed(InputButton::W));

    const auto letGo = assembler.Assemble(DeviceReading{});
    JET_CHECK(!letGo.IsDown(InputButton::W));
    JET_CHECK(letGo.WasReleased(InputButton::W));

    // And a genuine press after all that is an ordinary press edge.
    const auto pressedAgain = assembler.Assemble(Held(key));
    JET_CHECK(pressedAgain.WasPressed(InputButton::W));
}

JET_TEST("A button pressed during an interruption produces no press edge on the resume sample") {
    // The other half of the baseline rule: the assembler cannot know when
    // during the gap the button went down, so it reports the state and no
    // event. A game learns it is held through an ordinary press edge on a
    // later frame or not at all.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::Space);

    (void)assembler.Assemble(DeviceReading{});
    (void)assembler.Interrupt();

    const auto resumed = assembler.Assemble(Held(key));
    JET_CHECK(resumed.IsDown(InputButton::Space));
    JET_CHECK(!resumed.WasPressed(InputButton::Space));
    JET_CHECK(!resumed.WasReleased(InputButton::Space));
}

JET_TEST("A gap in which no sample is assembled accumulates no edges when assembling resumes") {
    // FR-015, contract C9. This is the property that follows from
    // previousHeld_ changing only on the publication path: the device can
    // change any number of times while the host is not updating, and the next
    // sample still reports current state rather than a replay.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::D);

    (void)assembler.Assemble(DeviceReading{});
    const auto pressed = assembler.Assemble(Held(key));
    JET_CHECK(pressed.WasPressed(InputButton::D));

    // The gap. The device is doing plenty; the host is not updating, so no
    // sample is assembled and nothing observes any of it.
    const std::uint64_t sequenceBeforeGap = assembler.NextSequence();

    // Assembling resumes, and the button is exactly where it was: held. No
    // edge in either direction, however many times it moved during the gap.
    const auto afterGap = assembler.Assemble(Held(key));
    JET_CHECK(afterGap.IsDown(InputButton::D));
    JET_CHECK(!afterGap.WasPressed(InputButton::D));
    JET_CHECK(!afterGap.WasReleased(InputButton::D));
    // The sequence advanced by exactly one across the gap: skipped frames
    // produce no samples at all, rather than a burst of catch-up samples.
    JET_CHECK(afterGap.sampleSequence == sequenceBeforeGap);
    JET_CHECK(assembler.NextSequence() == sequenceBeforeGap + 1);

    // And if the button is genuinely up when assembling resumes, that is one
    // release edge -- not one per change that happened while nothing watched.
    const auto releasedAfterGap = assembler.Assemble(DeviceReading{});
    JET_CHECK(releasedAfterGap.WasReleased(InputButton::D));
    const auto later = assembler.Assemble(DeviceReading{});
    JET_CHECK(!later.WasReleased(InputButton::D));
}

JET_TEST("The first sample after a resume reports a zero pointer delta however far it moved") {
    // FR-013. The pointer was at one corner when the surface was lost and at
    // the other when it came back. Reporting that distance as a delta would
    // fling a look control across the world on the first frame back, which is
    // the defect this rule exists to prevent.
    InputSampleAssembler assembler;

    (void)assembler.Assemble(At(20.0F, 20.0F));
    (void)assembler.Assemble(At(24.0F, 22.0F));
    (void)assembler.Interrupt();

    const auto resumed = assembler.Assemble(At(1900.0F, 1000.0F));
    JET_CHECK(resumed.pointerX == 1900.0F);
    JET_CHECK(resumed.pointerY == 1000.0F);
    JET_CHECK(resumed.pointerDeltaX == 0.0F);
    JET_CHECK(resumed.pointerDeltaY == 0.0F);

    // The sample after that has a comparable predecessor again, so ordinary
    // derivation resumes.
    const auto moved = assembler.Assemble(At(1910.0F, 995.0F));
    JET_CHECK(moved.pointerDeltaX == 10.0F);
    JET_CHECK(moved.pointerDeltaY == -5.0F);
}

JET_TEST("Repeated interruptions and resumes never fabricate an edge and never lose one") {
    // The volume form of the same two rules: a phone that is backgrounded and
    // foregrounded over and over, with a key held throughout, must report
    // exactly one release per interruption and never a press.
    InputSampleAssembler assembler;
    const InputButtonMask key = ToInputButtonMask(InputButton::MouseLeft);

    (void)assembler.Assemble(DeviceReading{});
    (void)assembler.Assemble(Held(key));

    std::size_t releases = 0;
    std::size_t presses = 0;
    for (std::size_t cycle = 0; cycle < 100; ++cycle) {
        const auto interruption = assembler.Interrupt();
        if (interruption.WasReleased(InputButton::MouseLeft)) { ++releases; }
        if (interruption.WasPressed(InputButton::MouseLeft)) { ++presses; }
        // Resume, still held, then one ordinary frame still held.
        const auto resumed = assembler.Assemble(Held(key));
        const auto steady = assembler.Assemble(Held(key));
        for (const auto& sample : {resumed, steady}) {
            if (sample.WasReleased(InputButton::MouseLeft)) { ++releases; }
            if (sample.WasPressed(InputButton::MouseLeft)) { ++presses; }
            JET_CHECK(sample.IsDown(InputButton::MouseLeft));
        }
    }
    JET_CHECK(releases == 100);
    JET_CHECK(presses == 0);
}


// ---------------------------------------------------------------------------
// Focus -- contract C7's third trigger
// ---------------------------------------------------------------------------

JET_TEST("A tracker starts focused and reports no transition while nothing changes") {
    // The initial value matters: the foundation's own IApp setting defaults to
    // focused, and a tracker that started at "not focused" would publish an
    // interruption on the first frame of every run.
    InputFocusTracker focus;
    JET_CHECK(focus.IsFocused());
    for (std::size_t frame = 0; frame < 10; ++frame) {
        JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Unchanged);
        JET_CHECK(focus.IsFocused());
    }
}

JET_TEST("Focus loss and focus regain are each reported exactly once, on their own frame") {
    // The transition, not the level, is what the host acts on: the foundation
    // reports a level every frame and the interruption must be published once
    // per excursion, not once per frame of it.
    InputFocusTracker focus;
    (void)focus.Observe(true);

    JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Lost);
    JET_CHECK(!focus.IsFocused());
    for (std::size_t frame = 0; frame < 10; ++frame) {
        JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Unchanged);
        JET_CHECK(!focus.IsFocused());
    }

    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Regained);
    JET_CHECK(focus.IsFocused());
    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Unchanged);

    // And a second excursion behaves exactly like the first.
    JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Lost);
    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Regained);
}

JET_TEST("A key held across a focus loss is released once and never held while away") {
    // The alt-tab reproduction, driven through the two types the host composes.
    // Hold W, alt-tab away, release W in the other application. The Windows
    // platform layer routes that key-up to whatever has focus and clears
    // nothing of its own, so the poll would keep reporting W held for the whole
    // excursion -- which is why the host must stop believing the poll rather
    // than merely publishing one release and carrying on.
    InputSampleAssembler assembler;
    InputFocusTracker focus;
    const InputButtonMask w = ToInputButtonMask(InputButton::W);

    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Unchanged);
    (void)assembler.Assemble(Held(w));

    // The frame focus is lost, the frame's sample is the interruption.
    JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Lost);
    const Application::InputSnapshot lost = assembler.Interrupt();
    JET_CHECK(!lost.IsDown(InputButton::W));
    JET_CHECK(lost.WasReleased(InputButton::W));
    JET_CHECK(!lost.WasPressed(InputButton::W));

    // Every further unfocused frame publishes a sample that still reports
    // nothing held and no edge, and the sequence keeps advancing (C4). This is
    // the half a bare "interrupt once and keep polling" fix would miss: the
    // stale poll would report W held again on the very next frame.
    std::uint64_t expected = lost.sampleSequence + 1;
    for (std::size_t frame = 0; frame < 10; ++frame) {
        JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Unchanged);
        const Application::InputSnapshot away = assembler.Interrupt();
        JET_CHECK(away.down == 0);
        JET_CHECK(away.pressed == 0);
        JET_CHECK(away.released == 0);
        JET_CHECK(away.pointerDeltaX == 0.0F);
        JET_CHECK(away.pointerDeltaY == 0.0F);
        JET_CHECK(away.sampleSequence == expected);
        ++expected;
    }

    // Back, with the platform layer still reporting W held. The first sample
    // after the return adopts what it is told and emits NO press edge (C8): a
    // key the player never let go of must not look pressed a second time.
    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Regained);
    const Application::InputSnapshot back = assembler.Assemble(Held(w));
    JET_CHECK(back.IsDown(InputButton::W));
    JET_CHECK(!back.WasPressed(InputButton::W));
    JET_CHECK(back.sampleSequence == expected);

    // And ordinary derivation resumes on the sample after that.
    const Application::InputSnapshot released = assembler.Assemble(DeviceReading{});
    JET_CHECK(!released.IsDown(InputButton::W));
    JET_CHECK(released.WasReleased(InputButton::W));
}

JET_TEST("A pointer moved during an excursion produces no delta on the frame focus returns") {
    // The same rule the surface-loss case already carries, on the focus path:
    // the pointer may have crossed the screen while nothing was watching, and
    // reporting that as one frame's movement would fling a look control across
    // the world (C6, FR-013).
    InputSampleAssembler assembler;
    InputFocusTracker focus;

    (void)assembler.Assemble(At(100.0F, 100.0F));
    (void)assembler.Assemble(At(110.0F, 100.0F));

    JET_CHECK(focus.Observe(false) == InputFocusTracker::Transition::Lost);
    const Application::InputSnapshot lost = assembler.Interrupt();
    JET_CHECK(lost.pointerDeltaX == 0.0F);
    JET_CHECK(lost.pointerDeltaY == 0.0F);
    // The position is carried forward rather than fabricated at the origin.
    JET_CHECK(lost.pointerX == 110.0F);
    JET_CHECK(lost.pointerY == 100.0F);

    JET_CHECK(focus.Observe(true) == InputFocusTracker::Transition::Regained);
    const Application::InputSnapshot back = assembler.Assemble(At(900.0F, 700.0F));
    JET_CHECK(back.pointerX == 900.0F);
    JET_CHECK(back.pointerY == 700.0F);
    JET_CHECK(back.pointerDeltaX == 0.0F);
    JET_CHECK(back.pointerDeltaY == 0.0F);

    // The frame after that derives normally again.
    const Application::InputSnapshot next = assembler.Assemble(At(905.0F, 690.0F));
    JET_CHECK(next.pointerDeltaX == 5.0F);
    JET_CHECK(next.pointerDeltaY == -10.0F);
}

} // namespace
