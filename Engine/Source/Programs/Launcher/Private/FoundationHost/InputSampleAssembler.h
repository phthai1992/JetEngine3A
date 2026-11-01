#pragma once

#include "InputSnapshot.h"
#include "OrderedInputAssembler.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::Launcher::Private {
// Production uses DeviceEventBatch and OrderedInputAssembler. DeviceReading
// and its overloads remain only for predecessor pure-test comparisons; no
// foundation poll feeds them in the production host.
struct DeviceReading final {
    Application::InputButtonMask held{0};
    Application::InputButtonMask transient{0};
    float pointerX{0.0F};
    float pointerY{0.0F};
    bool hasPointer{false};
    bool wheelUp{false};
    bool wheelDown{false};
};
[[nodiscard]] inline Application::InputButtonMask MakeHeldMask(const float* values,
                                                               std::size_t count) noexcept {
    if (values == nullptr) { return Application::InputButtonMask{0}; }
    constexpr std::size_t kMaxButtons = static_cast<std::size_t>(Application::InputButton::Count);
    const std::size_t limit = count < kMaxButtons ? count : kMaxButtons;
    Application::InputButtonMask mask{0};
    for (std::size_t index = 0; index < limit; ++index) {
        if (values[index] != 0.0F) { mask |= (Application::InputButtonMask{1} << index); }
    }
    return mask;
}
class InputSampleAssembler final {
public:
    InputSampleAssembler() = default;
    explicit InputSampleAssembler(InputAssemblyLimits limits) : ordered_(limits) {}
    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceEventBatch& reading) noexcept {
        return ordered_.Assemble(reading, sequence_);
    }
    void QueueInterruption() noexcept { ordered_.QueueInterruption(); }
    void CloseInputEpoch() noexcept { ordered_.CloseEpoch(); previousHeld_=0; hasPreviousPointer_=false; phase_=Phase::Baseline; }
    [[nodiscard]] bool IsClosed() const noexcept { return ordered_.IsClosed(); }

    InputSampleAssembler(const InputSampleAssembler&) = delete;
    InputSampleAssembler& operator=(const InputSampleAssembler&) = delete;
    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceReading& reading) noexcept;
    [[nodiscard]] Application::InputSnapshot Interrupt() noexcept;
    [[nodiscard]] std::uint64_t NextSequence() const noexcept { return sequence_; }
    [[nodiscard]] bool IsBaselinePending() const noexcept { return phase_ == Phase::Baseline; }

private:
    enum class Phase : std::uint8_t { Baseline, Normal };
    Application::InputButtonMask previousHeld_{0};
    float previousPointerX_{0.0F};
    float previousPointerY_{0.0F};
    bool hasPreviousPointer_{false};
    std::uint64_t sequence_{0};
    Phase phase_{Phase::Baseline};
    OrderedInputAssembler ordered_{};
};

inline Application::InputSnapshot InputSampleAssembler::Assemble(
    const DeviceReading& reading) noexcept {
    Application::InputSnapshot sample{};
    sample.down = reading.held;
    if (phase_ == Phase::Baseline) {
        phase_ = Phase::Normal;
    } else {
        const Application::InputButtonMask transient = reading.transient & ~reading.held;
        sample.pressed = (reading.held | transient) & ~previousHeld_;
        sample.released = (previousHeld_ | transient) & ~reading.held;
    }
    if (reading.hasPointer) {
        sample.pointerX = reading.pointerX;
        sample.pointerY = reading.pointerY;
        if (hasPreviousPointer_) {
            sample.pointerDeltaX = reading.pointerX - previousPointerX_;
            sample.pointerDeltaY = reading.pointerY - previousPointerY_;
        }
        previousPointerX_ = reading.pointerX;
        previousPointerY_ = reading.pointerY;
        hasPreviousPointer_ = true;
    } else {
        sample.pointerX = previousPointerX_;
        sample.pointerY = previousPointerY_;
        hasPreviousPointer_ = false;
    }
    sample.scrollDelta = (reading.wheelUp ? 1.0F : 0.0F) - (reading.wheelDown ? 1.0F : 0.0F);
    previousHeld_ = reading.held;
    sample.sampleSequence = sequence_;
    ++sequence_;
    return sample;
}

inline Application::InputSnapshot InputSampleAssembler::Interrupt() noexcept {
    Application::InputSnapshot sample{};
    sample.down = 0;
    sample.pressed = 0;
    sample.released = previousHeld_;
    sample.pointerX = previousPointerX_;
    sample.pointerY = previousPointerY_;
    sample.sampleSequence = sequence_;
    ++sequence_;

    previousHeld_ = 0;
    hasPreviousPointer_ = false;
    phase_ = Phase::Baseline;
    return sample;
}

} // namespace JetEngine::Launcher::Private
