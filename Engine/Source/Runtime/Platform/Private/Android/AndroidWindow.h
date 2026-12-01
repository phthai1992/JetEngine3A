#pragma once

#include "IPlatformWindow.h"

#include <android/native_window.h>

#include <cstdint>

namespace JetEngine::Platform::Private {

// Non-owning wrapper around ANativeWindow* valid strictly within the
// APP_CMD_INIT_WINDOW..APP_CMD_TERM_WINDOW interval (never calls ANativeWindow_acquire).
class AndroidWindow final : public IPlatformWindow {
public:
    AndroidWindow() = default;
    ~AndroidWindow() override = default;

    AndroidWindow(const AndroidWindow&) = delete;
    AndroidWindow& operator=(const AndroidWindow&) = delete;

    void BindWindow(ANativeWindow* window) noexcept;
    void UnbindWindow() noexcept;
    void RefreshExtent() noexcept;
    void SetFocused(bool focused) noexcept {
        focused_ = focused;
    }
    void SetMinimized(bool minimized) noexcept {
        minimized_ = minimized;
    }

    [[nodiscard]] ANativeWindow* NativeWindow() const noexcept {
        return window_;
    }
    [[nodiscard]] std::uintptr_t NativeWindowHandle() const noexcept override {
        return reinterpret_cast<std::uintptr_t>(window_);
    }
    [[nodiscard]] std::uint32_t ClientWidth() const noexcept override {
        return width_;
    }
    [[nodiscard]] std::uint32_t ClientHeight() const noexcept override {
        return height_;
    }
    [[nodiscard]] bool IsFocused() const noexcept override {
        return focused_;
    }
    [[nodiscard]] bool IsMinimized() const noexcept override {
        return minimized_;
    }
    [[nodiscard]] bool HasDrawableExtent() const noexcept override {
        return window_ != nullptr && !minimized_ && width_ > 0 && height_ > 0;
    }

private:
    ANativeWindow* window_ = nullptr;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool focused_ = false;
    bool minimized_ = false;
};

} // namespace JetEngine::Platform::Private
