#pragma once

#include "IPlatformWindow.h"
#include "PlatformWindowDesc.h"
#include "RuntimeResult.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

namespace JetEngine::Platform::Private {

class Win32Window final : public IPlatformWindow {
public:
    Win32Window() = default;
    ~Win32Window() override {
        Destroy();
    }

    Win32Window(const Win32Window&) = delete;
    Win32Window& operator=(const Win32Window&) = delete;

    [[nodiscard]] Core::RuntimeResult Create(const PlatformWindowDesc& desc, WNDPROC wndProc,
                                             void* userData);
    void Destroy() noexcept;
    void OnNativeDestroyed() noexcept;
    void Show(bool show = true) noexcept;
    void RefreshExtent() noexcept;
    void OnSize(std::uint32_t width, std::uint32_t height, bool minimized) noexcept;
    void SetFocused(bool focused) noexcept {
        focused_ = focused;
    }

    [[nodiscard]] HWND Hwnd() const noexcept {
        return hwnd_;
    }
    [[nodiscard]] std::uintptr_t NativeWindowHandle() const noexcept override {
        return reinterpret_cast<std::uintptr_t>(hwnd_);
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
        return hwnd_ != nullptr && !minimized_ && width_ > 0 && height_ > 0;
    }

private:
    HWND hwnd_ = nullptr;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool focused_ = false;
    bool minimized_ = false;
};

} // namespace JetEngine::Platform::Private
