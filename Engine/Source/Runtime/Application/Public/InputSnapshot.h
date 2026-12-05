#pragma once
// @je-contract: Docs/Architecture/Contracts/input.md | @je-adr: 0014, 0019, 0040
#include "InputEvents.h"

namespace JetEngine::Application {
// Session-owned immutable copy for one real runtime tick. Readers borrow it
// only for that tick or copy the value. Input and simulation sequences differ;
// repeating a supplied value preserves its sequence. Paused simulation can
// still commit input. No platform identifier, pointer or native type is stored.
//
// Edges are the union of observed transitions. Down/Up sets both edge masks
// with down clear; Down/Up/Down can also leave down set. Synthetic releases and
// contact cancellation mark interruption, not an extra gameplay update.
//
// Mouse position uses drawable pixels (top-left, x right, y down). Touch
// contacts are independent of mouse. contacts contains final active lifetimes;
// the ordered batch retains ended contacts and all transitions in this tick.
// Deltas compare only within one activation/epoch. New contact, focus/surface
// interruption and an untrusted baseline never invent movement or presses.
struct InputSnapshot final {
    std::uint64_t sampleSequence = 0;
    InputButtonMask down = 0, pressed = 0, released = 0;
    float pointerX = 0, pointerY = 0, pointerDeltaX = 0, pointerDeltaY = 0, scrollDelta = 0;
    std::uint64_t inputEpoch = 0;
    std::uint32_t contactCount = 0;
    bool discontinuity = false, pointerPresent = false, focused = false;
    InputCapabilities capabilities{};
    std::array<InputContactSnapshot, kInputContactCapacity> contacts{};
    InputEventBatch events{};
    [[nodiscard]] constexpr bool IsDown(InputButton button) const noexcept {
        return (down & ToInputButtonMask(button)) != 0;
    }
    [[nodiscard]] constexpr bool WasPressed(InputButton button) const noexcept {
        return (pressed & ToInputButtonMask(button)) != 0;
    }
    [[nodiscard]] constexpr bool WasReleased(InputButton button) const noexcept {
        return (released & ToInputButtonMask(button)) != 0;
    }
};
} // namespace JetEngine::Application
