#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::Application {
// Physical controls only. Interpretation belongs to the game.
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
static_assert(static_cast<std::uint8_t>(InputButton::Count) <= 64);
[[nodiscard]] constexpr InputButtonMask ToInputButtonMask(InputButton button) noexcept {
    return static_cast<std::uint8_t>(button) < static_cast<std::uint8_t>(InputButton::Count)
               ? InputButtonMask{1} << static_cast<std::uint8_t>(button)
               : 0;
}
inline constexpr std::size_t kInputEventCapacity = 256;
inline constexpr std::size_t kInputContactCapacity = 10;
struct InputCapabilities final {
    bool keyboard = false, mouse = false, touch = false;
    bool sourceTimestamps = false, reconciledFocusBaseline = false;
};
struct InputContactId final {
    std::uint64_t epoch = 0, activation = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return epoch && activation;
    }
    friend constexpr bool operator==(InputContactId a, InputContactId b) noexcept {
        return a.epoch == b.epoch && a.activation == b.activation;
    }
    friend constexpr bool operator!=(InputContactId a, InputContactId b) noexcept {
        return !(a == b);
    }
};
enum class InputEventKind : std::uint8_t {
    ButtonDown,
    ButtonUp,
    PointerMove,
    Wheel,
    ContactDown,
    ContactMove,
    ContactUp,
    ContactCancel
};
struct InputEvent final {
    std::uint64_t sequence = 0;
    std::uint64_t observedMicroseconds = 0;
    // Zero means unavailable. Observation time never claims source precision.
    std::uint64_t sourceMicroseconds = 0;
    InputContactId contact{};
    float x = 0, y = 0, deltaX = 0, deltaY = 0, scrollDelta = 0;
    InputEventKind kind = InputEventKind::PointerMove;
    InputButton button = InputButton::Count;
    bool synthetic = false;
};
struct InputEventBatch final {
    std::array<InputEvent, kInputEventCapacity> values{};
    std::uint32_t count = 0;
};
struct InputContactSnapshot final {
    InputContactId id{};
    float x = 0, y = 0, deltaX = 0, deltaY = 0;
};
} // namespace JetEngine::Application
