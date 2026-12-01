#pragma once

#include <cstdint>

namespace JetEngine::Launcher::Private {

enum class AutomationFailureStage : std::uint8_t { None, Initialize, LoadSurface };

class AutomationOptions final {
public:
    constexpr AutomationOptions(bool enabled = false, bool captureTriangle = false,
                                AutomationFailureStage failure = AutomationFailureStage::None,
                                bool injectDeviceReset = false) noexcept
        : enabled_(enabled), captureTriangle_(captureTriangle), failure_(failure),
          injectDeviceReset_(injectDeviceReset) {
    }
    [[nodiscard]] constexpr bool Enabled() const noexcept {
        return enabled_;
    }
    [[nodiscard]] constexpr bool CaptureTriangle() const noexcept {
        return captureTriangle_;
    }
    [[nodiscard]] constexpr AutomationFailureStage FailureStage() const noexcept {
        return failure_;
    }
    [[nodiscard]] constexpr bool InjectDeviceReset() const noexcept {
        return injectDeviceReset_;
    }

private:
    bool enabled_;
    bool captureTriangle_;
    AutomationFailureStage failure_;
    bool injectDeviceReset_;
};

// Owned by LauncherApp and intentionally survives a session reset cycle.
struct AutomationRunState final {
    std::uint32_t completedFrames = 0;
    std::uint32_t scriptProgress = 0;
    bool screenshotRequested = false;
    bool deviceResetInjected = false;
    bool postResetFrameObserved = false;
};

} // namespace JetEngine::Launcher::Private
