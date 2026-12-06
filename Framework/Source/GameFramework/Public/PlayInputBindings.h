#pragma once
// @je-contract: Docs/Architecture/Contracts/input.md | @je-adr: 0014, 0019, 0040
#include "PlayInput.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace JetEngine::GameFramework {

// Fixed-capacity, zero-allocation declarative action and axis input mapper.
struct PlayInputBindings final {
    static constexpr std::size_t kMaxActionBindings = 32;
    static constexpr std::size_t kMaxAxisBindings = 16;
    static constexpr std::size_t kMaxNameLength = 32;
    static constexpr std::size_t kMaxButtonsPerAction = 4;

    Core::RuntimeResult BindAction(std::string_view name,
                                   Application::InputButton button) noexcept;
    Core::RuntimeResult BindAxis(std::string_view name, Application::InputButton positive,
                                 Application::InputButton negative, float scale = 1.0f) noexcept;

    [[nodiscard]] bool ActionDown(std::string_view name, const PlayInputView& input,
                                  bool requireFocus = true) const noexcept;
    [[nodiscard]] bool ActionPressed(std::string_view name, const PlayInputView& input,
                                     bool requireFocus = true) const noexcept;
    [[nodiscard]] bool ActionReleased(std::string_view name, const PlayInputView& input,
                                      bool requireFocus = true) const noexcept;
    [[nodiscard]] float Axis(std::string_view name, const PlayInputView& input,
                             bool requireFocus = true) const noexcept;
    [[nodiscard]] Math::Vec2 Axis2D(std::string_view xAxisName, std::string_view yAxisName,
                                    const PlayInputView& input, bool normalizeDiagonal = true,
                                    bool requireFocus = true) const noexcept;

private:
    struct FixedName final {
        std::array<char, kMaxNameLength + 1> bytes{};
        std::uint8_t length = 0;
        [[nodiscard]] std::string_view View() const noexcept {
            return std::string_view(bytes.data(), length);
        }
    };
    struct ActionBinding final {
        FixedName name{};
        std::array<Application::InputButton, kMaxButtonsPerAction> buttons{};
        std::uint8_t buttonCount = 0;
    };
    struct AxisBinding final {
        FixedName name{};
        Application::InputButton positive = Application::InputButton::Escape;
        Application::InputButton negative = Application::InputButton::Escape;
        float scale = 1.0f;
    };

    static bool CopyName(std::string_view src, FixedName& out) noexcept;
    [[nodiscard]] float EvaluateAxis(std::string_view name,
                                     const Application::InputSnapshot& snapshot) const noexcept;

    std::array<ActionBinding, kMaxActionBindings> actions_{};
    std::array<AxisBinding, kMaxAxisBindings> axes_{};
    std::uint8_t actionCount_ = 0;
    std::uint8_t axisCount_ = 0;
};

} // namespace JetEngine::GameFramework
