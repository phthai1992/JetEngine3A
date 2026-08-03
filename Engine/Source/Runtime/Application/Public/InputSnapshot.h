#pragma once

#include <cstdint>

namespace JetEngine::Application {

/// Engine-owned digital inputs supported by the initial application contract.
/// The private host translates foundation input identifiers to these values.
enum class InputButton : std::uint8_t {
    Escape,
    Enter,
    Space,
    Left,
    Right,
    Up,
    Down,
    W,
    A,
    S,
    D,
    MouseLeft,
    MouseRight,
    MouseMiddle,
    Count
};

using InputButtonMask = std::uint64_t;

static_assert(static_cast<std::uint8_t>(InputButton::Count) <= 64,
              "InputButtonMask must hold every public input button");

[[nodiscard]] constexpr InputButtonMask ToInputButtonMask(InputButton button) noexcept
{
    const auto index = static_cast<std::uint8_t>(button);
    return index < static_cast<std::uint8_t>(InputButton::Count)
        ? (InputButtonMask{1} << index)
        : InputButtonMask{0};
}

/// Immutable-by-contract raw input state for one runtime tick.
///
/// The private host creates this value after processing platform events. It
/// owns the value and lends it as a const reference only for the current Tick
/// call; clients must not retain its address or a reference. All fields are
/// engine-owned scalar values, so copying a snapshot creates an independent
/// value. Creation and consumption occur on the application main thread in v1.
struct InputSnapshot final {
    std::uint64_t sampleSequence{0};
    InputButtonMask down{0};
    InputButtonMask pressed{0};
    InputButtonMask released{0};
    float pointerX{0.0F};
    float pointerY{0.0F};
    float pointerDeltaX{0.0F};
    float pointerDeltaY{0.0F};
    float scrollDelta{0.0F};

    [[nodiscard]] constexpr bool IsDown(InputButton button) const noexcept
    {
        return (down & ToInputButtonMask(button)) != 0;
    }

    [[nodiscard]] constexpr bool WasPressed(InputButton button) const noexcept
    {
        return (pressed & ToInputButtonMask(button)) != 0;
    }

    [[nodiscard]] constexpr bool WasReleased(InputButton button) const noexcept
    {
        return (released & ToInputButtonMask(button)) != 0;
    }
};

} // namespace JetEngine::Application
