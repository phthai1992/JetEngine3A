#include "PlayInputBindings.h"
#include <algorithm>
#include <cmath>

namespace JetEngine::GameFramework {

bool PlayInputBindings::CopyName(std::string_view src, FixedName& out) noexcept {
    if (src.empty() || src.size() > kMaxNameLength)
        return false;
    FixedName next{};
    for (std::size_t i = 0; i < src.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        if (c < 0x20u || c > 0x7Eu)
            return false;
        next.bytes[i] = src[i];
    }
    next.bytes[src.size()] = '\0';
    next.length = static_cast<std::uint8_t>(src.size());
    out = next;
    return true;
}

Core::RuntimeResult PlayInputBindings::BindAction(std::string_view name,
                                                  Application::InputButton button) noexcept {
    FixedName key{};
    if (!CopyName(name, key)) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Play.InputBindings", "Invalid action binding name.");
    }
    for (std::uint8_t i = 0; i < actionCount_; ++i) {
        if (actions_[i].name.View() == key.View()) {
            for (std::uint8_t b = 0; b < actions_[i].buttonCount; ++b) {
                if (actions_[i].buttons[b] == button)
                    return Core::RuntimeResult::Success();
            }
            if (actions_[i].buttonCount >= kMaxButtonsPerAction) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                                    "Play.InputBindings",
                                                    "Action binding button limit exceeded.");
            }
            actions_[i].buttons[actions_[i].buttonCount++] = button;
            return Core::RuntimeResult::Success();
        }
    }
    if (actionCount_ >= kMaxActionBindings) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Play.InputBindings",
                                            "Action binding capacity exceeded.");
    }
    ActionBinding& entry = actions_[actionCount_++];
    entry.name = key;
    entry.buttons[0] = button;
    entry.buttonCount = 1;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlayInputBindings::BindAxis(std::string_view name,
                                                Application::InputButton positive,
                                                Application::InputButton negative,
                                                float scale) noexcept {
    FixedName key{};
    if (!CopyName(name, key) || !std::isfinite(scale)) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Play.InputBindings", "Invalid axis binding.");
    }
    for (std::uint8_t i = 0; i < axisCount_; ++i) {
        if (axes_[i].name.View() == key.View() && axes_[i].positive == positive &&
            axes_[i].negative == negative) {
            axes_[i].scale = scale;
            return Core::RuntimeResult::Success();
        }
    }
    if (axisCount_ >= kMaxAxisBindings) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Play.InputBindings",
                                            "Axis binding capacity exceeded.");
    }
    AxisBinding& entry = axes_[axisCount_++];
    entry.name = key;
    entry.positive = positive;
    entry.negative = negative;
    entry.scale = scale;
    return Core::RuntimeResult::Success();
}

bool PlayInputBindings::ActionDown(std::string_view name, const PlayInputView& input,
                                   bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!input.ReadSnapshot(snapshot) || (requireFocus && !snapshot.focused))
        return false;
    for (std::uint8_t i = 0; i < actionCount_; ++i) {
        if (actions_[i].name.View() == name) {
            for (std::uint8_t b = 0; b < actions_[i].buttonCount; ++b) {
                if (snapshot.IsDown(actions_[i].buttons[b]))
                    return true;
            }
            return false;
        }
    }
    return false;
}

bool PlayInputBindings::ActionPressed(std::string_view name, const PlayInputView& input,
                                      bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!input.ReadSnapshot(snapshot) || (requireFocus && !snapshot.focused))
        return false;
    for (std::uint8_t i = 0; i < actionCount_; ++i) {
        if (actions_[i].name.View() == name) {
            for (std::uint8_t b = 0; b < actions_[i].buttonCount; ++b) {
                if (snapshot.WasPressed(actions_[i].buttons[b]))
                    return true;
            }
            return false;
        }
    }
    return false;
}

bool PlayInputBindings::ActionReleased(std::string_view name, const PlayInputView& input,
                                       bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!input.ReadSnapshot(snapshot) || (requireFocus && !snapshot.focused))
        return false;
    for (std::uint8_t i = 0; i < actionCount_; ++i) {
        if (actions_[i].name.View() == name) {
            for (std::uint8_t b = 0; b < actions_[i].buttonCount; ++b) {
                if (snapshot.WasReleased(actions_[i].buttons[b]))
                    return true;
            }
            return false;
        }
    }
    return false;
}

float PlayInputBindings::EvaluateAxis(std::string_view name,
                                      const Application::InputSnapshot& snapshot) const noexcept {
    float total = 0.0f;
    for (std::uint8_t i = 0; i < axisCount_; ++i) {
        if (axes_[i].name.View() == name) {
            float value = 0.0f;
            if (snapshot.IsDown(axes_[i].positive))
                value += 1.0f;
            if (snapshot.IsDown(axes_[i].negative))
                value -= 1.0f;
            total += value * axes_[i].scale;
        }
    }
    return std::clamp(total, -1.0f, 1.0f);
}

float PlayInputBindings::Axis(std::string_view name, const PlayInputView& input,
                              bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!input.ReadSnapshot(snapshot) || (requireFocus && !snapshot.focused))
        return 0.0f;
    return EvaluateAxis(name, snapshot);
}

Math::Vec2 PlayInputBindings::Axis2D(std::string_view xAxisName, std::string_view yAxisName,
                                     const PlayInputView& input, bool normalizeDiagonal,
                                     bool requireFocus) const noexcept {
    Application::InputSnapshot snapshot{};
    if (!input.ReadSnapshot(snapshot) || (requireFocus && !snapshot.focused))
        return Math::Vec2{0.0f, 0.0f};
    Math::Vec2 v{EvaluateAxis(xAxisName, snapshot), EvaluateAxis(yAxisName, snapshot)};
    if (normalizeDiagonal) {
        const float lenSq = v.LengthSquared();
        if (lenSq > 1.0f) {
            const float inv = 1.0f / std::sqrt(lenSq);
            v.x *= inv;
            v.y *= inv;
        }
    }
    return v;
}

} // namespace JetEngine::GameFramework
