#pragma once

#include "InputSampleAssembler.h"

#include "InputSnapshot.h"

// The only foundation input header this repository uses, and it is an
// *interface* header: `Common_3/Application/Interfaces/IApp.h` -- already
// included by JetEngineApp.cpp -- itself includes this one, so the interface is
// already in scope in the single file that needs it (research R1).
//
// `Common_3/OS/Input/InputCommon.h`, which carries the concrete device
// enumerators, is deliberately NOT included here and must never be: contract
// C13 requires that no foundation device identifier appear in JetEngine source.
// Every device input below is named by **string** instead, and the foundation
// resolves it through its own name table. `IInput.h` forward-declares
// `InputEnum` as an opaque fixed-underlying-type enum, which is all this file
// needs to hold a resolved binding.
#include "Common_3/OS/Interfaces/IInput.h"

#include <cstddef>

namespace JetEngine::Launcher::Private {

// The authored device-to-engine binding table.
//
// Every upstream name below was READ from `DECL_INPUTS` in the pinned
// foundation on 2026-08-22 and is recorded with its line number in research
// Appendix A.1/A.2. None is inferred. In particular the arrow keys are
// `K_LEFTARROW`, `K_RIGHTARROW`, `K_UPARROW`, and `K_DOWNARROW` -- the keys
// beside them (`K_HOME`, `K_END`, `K_PGUP`, `K_PGDN`) carry no such suffix, so
// the upstream spelling is not even internally uniform and a guess is wrong.
// An unresolvable name asserts only in a debug build and is otherwise a silent
// constant zero, which is why ForgeInputSource records its resolved count.
//
// Every JetEngine name is prefixed `je_`. The foundation pre-registers fifteen
// bindings of its own (`move_x`, `look_x`, `pt_down`, `exit`, ...), and
// `inputAddCustomBindings` **appends** to an existing binding while
// `inputGetValue` **sums** its elements -- so a name collision would silently
// add the foundation's value to ours. The prefix makes that impossible.
// Names must also stay under 32 bytes (`INPUT_ENUM_NAME_LENGTH_MAX`); the
// longest here is 13.
//
// `button ...; pressed` yields the input's current value, which is what a
// held-state poll needs. `released` would yield an edge computed against the
// foundation's own previous-value array, whose cadence is not this host's --
// see the note on InputSampleAssembler::previousHeld_ (research R3).
// **The Android touch leg, confirmed against the pinned foundation (T049,
// research Appendix A.7).** `MOUSE_X`/`MOUSE_Y` below are the signals the
// Android platform layer feeds from touch: `TouchInput.h` writes the primary
// touch position into `gCursorPos` and `AndroidInput.cpp` copies it into those
// two inputs every frame, so the pointer entries are correctly named for the
// phone as well as the desktop. `MOUSE_DX`/`MOUSE_DY` are deliberately absent
// from this table: Android writes them to zero every frame and never sets
// them, so a platform-supplied delta would be a constant zero on hardware and
// nowhere else. The derived delta -- consecutive `MOUSE_X`/`MOUSE_Y`
// differences, taken in InputSampleAssembler -- is what makes the phone work,
// and it is the same rule on both platforms with no branch (FR-017, R4).
//
// `MOUSE_1` is one of two coupled gaps: touch does not feed it upstream (the
// foundation's own `pt_down` has the identical hole), so a finger down moves
// the pointer and leaves MouseLeft clear. The other is the pointer-present
// signal `Poll` cannot derive -- see the note on `reading.hasPointer` below,
// which explains why closing MOUSE_1 alone would introduce a visible defect.
// Both are recorded in Appendix A.7 and closure.md rather than papered over;
// closing either needs a signal the interface does not expose.
inline constexpr const char* kForgeInputBindingTable = R"(
je_btn_escape; button; K_ESCAPE; pressed
je_btn_enter; button; K_ENTER; pressed
je_btn_space; button; K_SPACE; pressed
je_btn_left; button; K_LEFTARROW; pressed
je_btn_right; button; K_RIGHTARROW; pressed
je_btn_up; button; K_UPARROW; pressed
je_btn_down; button; K_DOWNARROW; pressed
je_btn_w; button; K_W; pressed
je_btn_a; button; K_A; pressed
je_btn_s; button; K_S; pressed
je_btn_d; button; K_D; pressed
je_btn_mouse1; button; MOUSE_1; pressed
je_btn_mouse2; button; MOUSE_2; pressed
je_btn_mouse3; button; MOUSE_3; pressed
je_pointer_x; analog; MOUSE_X; 1.0f
je_pointer_y; analog; MOUSE_Y; 1.0f
je_wheel_up; button; MOUSE_WHEEL_UP; pressed
je_wheel_down; button; MOUSE_WHEEL_DOWN; pressed)";

// The binding name for each declared engine button, in `InputButton`
// declaration order. The poll indexes this array by button, so the order is
// load-bearing and the static_assert below is what keeps it honest.
inline constexpr const char* kForgeInputButtonNames[] = {
    "je_btn_escape", // InputButton::Escape
    "je_btn_enter",  // InputButton::Enter
    "je_btn_space",  // InputButton::Space
    "je_btn_left",   // InputButton::Left
    "je_btn_right",  // InputButton::Right
    "je_btn_up",     // InputButton::Up
    "je_btn_down",   // InputButton::Down
    "je_btn_w",      // InputButton::W
    "je_btn_a",      // InputButton::A
    "je_btn_s",      // InputButton::S
    "je_btn_d",      // InputButton::D
    "je_btn_mouse1", // InputButton::MouseLeft
    "je_btn_mouse2", // InputButton::MouseRight
    "je_btn_mouse3", // InputButton::MouseMiddle
};

inline constexpr std::size_t kForgeInputButtonCount =
    static_cast<std::size_t>(Application::InputButton::Count);

static_assert(sizeof(kForgeInputButtonNames) / sizeof(kForgeInputButtonNames[0]) ==
                  kForgeInputButtonCount,
              "Every declared InputButton must name exactly one authored binding");

inline constexpr const char* kForgeInputPointerXName = "je_pointer_x";
inline constexpr const char* kForgeInputPointerYName = "je_pointer_y";
inline constexpr const char* kForgeInputWheelUpName = "je_wheel_up";
inline constexpr const char* kForgeInputWheelDownName = "je_wheel_down";

// The number of names the table is expected to resolve: the fourteen buttons,
// the two pointer axes, and the two wheel flags.
inline constexpr std::size_t kForgeInputBindingCount = kForgeInputButtonCount + 4;

// Registers the authored table with the foundation and polls it into a plain
// DeviceReading. Owned by the long-lived private host object.
//
// **Nothing here is engine-visible.** The only type that leaves this class is
// DeviceReading, which carries no foundation type at all, which is what lets
// every rule this feature is judged on live in the pure assembler beside it
// (research R8, contract C13).
//
// Frame thread only, like everything else on this path (FR-007, contract C11).
class ForgeInputSource final {
public:
    ForgeInputSource() = default;

    ForgeInputSource(const ForgeInputSource&) = delete;
    ForgeInputSource& operator=(const ForgeInputSource&) = delete;

    // Registers the table if it is not already present, then resolves every
    // name. Returns the number of names that resolved; anything short of
    // kForgeInputBindingCount is a defect the caller must make visible.
    //
    // **Registering exactly once, correctly.** `inputAddCustomBindings` is
    // additive -- adding the same name twice appends a second element and the
    // poll sums them, so a held button would read 2.0 (research R6). But the
    // foundation *clears* the whole custom-binding table on every
    // `platformInitInput`, which it runs before `IApp::Init` on first start
    // AND again on the device-reset cycle this host deliberately survives
    // (research Appendix A.4). So neither "add every time" nor "add once per
    // process" is right on its own:
    //
    //   - add every time  -> doubles if ever called twice inside one session;
    //   - add once ever   -> after a reset the host holds enums naming the
    //                        FOUNDATION's own bindings in the slots ours used
    //                        to occupy, so MouseLeft would read `look_x`.
    //
    // Presence is therefore detected rather than remembered: if the first
    // authored name already resolves, the table survives from an earlier call
    // in this same foundation-input generation and is not added again. That is
    // correct on both paths and needs no bookkeeping the host could get wrong.
    std::size_t Register() noexcept {
        if (inputGetCustomBindingEnum(kForgeInputButtonNames[0]) == kUnresolved) {
            inputAddCustomBindings(kForgeInputBindingTable);
        }

        resolvedCount_ = 0;
        for (std::size_t index = 0; index < kForgeInputButtonCount; ++index) {
            buttons_[index] = inputGetCustomBindingEnum(kForgeInputButtonNames[index]);
            if (buttons_[index] != kUnresolved) { ++resolvedCount_; }
        }
        pointerX_ = Resolve(kForgeInputPointerXName);
        pointerY_ = Resolve(kForgeInputPointerYName);
        wheelUp_ = Resolve(kForgeInputWheelUpName);
        wheelDown_ = Resolve(kForgeInputWheelDownName);
        registered_ = true;
        return resolvedCount_;
    }

    [[nodiscard]] std::size_t ResolvedCount() const noexcept { return resolvedCount_; }
    [[nodiscard]] bool IsRegistered() const noexcept { return registered_; }

    // Reads current device state. Polling, never an event queue of its own
    // (contract C1): the platform layer has already pumped its own events by
    // the time IApp::Update runs.
    //
    // An unresolved binding reads a constant zero rather than misbehaving:
    // `inputGetCustomBindingEnum` returns INPUT_NONE for an unknown name and
    // `inputGetValue` maps INPUT_NONE to a slot no platform layer ever writes.
    // Silent, which is exactly why ResolvedCount() is reported at startup.
    [[nodiscard]] DeviceReading Poll() const noexcept {
        float values[kForgeInputButtonCount] = {};
        for (std::size_t index = 0; index < kForgeInputButtonCount; ++index) {
            values[index] = inputGetValue(kPortIndex, buttons_[index]);
        }

        DeviceReading reading{};
        // Non-zero means held. Not `== 1.0f`: see MakeHeldMask.
        reading.held = MakeHeldMask(values, kForgeInputButtonCount);
        reading.pointerX = inputGetValue(kPortIndex, pointerX_);
        reading.pointerY = inputGetValue(kPortIndex, pointerY_);
        // The platform layer reports a cursor position on every frame on both
        // supported platforms -- the desktop cursor on Windows, and the last
        // touch position on Android, which `ProcessTouchEvents` writes into the
        // same MOUSE_X/MOUSE_Y signals. Neither exposes a "nothing is touching
        // the screen" flag through the binding interface (research Appendix
        // A.5), so a poll always has a position to report.
        //
        // The DeviceReading field is not therefore decorative: the host
        // supplies a reading with no pointer whenever it publishes without
        // polling -- automation capture suppression, and the interruption path
        // -- and a future touch-down signal drops straight in.
        //
        // **This unconditional `true` is a recorded gap, and it is the same gap
        // as MOUSE_1.** Contract C6's third case -- a zero delta on the first
        // sample of a new touch -- is implemented and tested in the assembler
        // and cannot fire in production, because nothing here can say the
        // pointer is absent. On Android that matters concretely: `TouchInput.h`
        // writes `gCursorPos` on touch events and never resets it on lift, and
        // `AndroidInput.cpp` copies it into MOUSE_X/MOUSE_Y every frame, so a
        // lift at one corner and a new touch at the other produce one frame
        // whose delta is the distance between them. It is masked today only
        // because touch does not feed MOUSE_1 either, which gates the sample
        // game's pointer look off on the phone. **The two are coupled: closing
        // the MOUSE_1 gap without closing this one turns a hidden defect into a
        // visible one.** Neither can be closed here -- the interface exposes no
        // touch-down and no pointer-present signal, and reaching `TouchInput.h`
        // would open a new foundation include boundary, which FR-022 makes an
        // architecture change. Recorded in research Appendix A.7 and closure.md.
        reading.hasPointer = true;
        reading.wheelUp = inputGetValue(kPortIndex, wheelUp_) != 0.0F;
        reading.wheelDown = inputGetValue(kPortIndex, wheelDown_) != 0.0F;
        return reading;
    }

private:
    // INPUT_NONE, spelled without including the header that names it. The
    // foundation declares INPUT_NONE as the first DECL_INPUTS entry and so as
    // zero; `inputGetCustomBindingEnum` returns it for an unknown name.
    static constexpr InputEnum kUnresolved = static_cast<InputEnum>(0);

    // Every entry in the authored table is a keyboard or mouse input, and
    // `inputGetValue` ignores the port index for anything below the first
    // gamepad button. No gamepad element exists in the table, so no port is
    // ever consulted; zero is a valid index either way.
    static constexpr InputPortIndex kPortIndex = 0;

    InputEnum Resolve(const char* name) noexcept {
        const InputEnum resolved = inputGetCustomBindingEnum(name);
        if (resolved != kUnresolved) { ++resolvedCount_; }
        return resolved;
    }

    InputEnum buttons_[kForgeInputButtonCount] = {};
    InputEnum pointerX_ = kUnresolved;
    InputEnum pointerY_ = kUnresolved;
    InputEnum wheelUp_ = kUnresolved;
    InputEnum wheelDown_ = kUnresolved;
    std::size_t resolvedCount_ = 0;
    bool registered_ = false;
};

} // namespace JetEngine::Launcher::Private
