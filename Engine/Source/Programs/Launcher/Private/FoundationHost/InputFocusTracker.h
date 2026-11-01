#pragma once

#include <cstdint>

namespace JetEngine::Launcher::Private {
// Host focus gate supplements the native source epoch. Losing focus queues
// interruption; it never invokes a gameplay tick from a lifecycle callback.
class InputFocusTracker final {
public:
    enum class Transition : std::uint8_t { Unchanged, Lost, Regained };

    InputFocusTracker() = default;

    InputFocusTracker(const InputFocusTracker&) = delete;
    InputFocusTracker& operator=(const InputFocusTracker&) = delete;
    [[nodiscard]] Transition Observe(bool focused) noexcept {
        const bool previous = focused_;
        focused_ = focused;
        if (previous == focused) { return Transition::Unchanged; }
        return focused ? Transition::Regained : Transition::Lost;
    }
    [[nodiscard]] bool IsFocused() const noexcept { return focused_; }

private:
    bool focused_ = true;
};

} // namespace JetEngine::Launcher::Private
