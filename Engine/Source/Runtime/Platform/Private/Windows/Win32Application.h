#pragma once

#include "IPlatformApplication.h"
#include "Win32NativeInput.h"
#include "Win32Window.h"

namespace JetEngine::Platform::Private {

class Win32Application final : public IPlatformApplication {
public:
    explicit Win32Application(PlatformWindowDesc desc);
    ~Win32Application() override;

    Win32Application(const Win32Application&) = delete;
    Win32Application& operator=(const Win32Application&) = delete;

    [[nodiscard]] int Run(IPlatformAppHooks& hooks) override;
    [[nodiscard]] PlatformKind Kind() const noexcept override {
        return PlatformKind::Windows;
    }
    void RequestSurfaceReload(PlatformReloadKind kind) noexcept override;
    void RequestReset() noexcept override;
    void RequestQuit() noexcept override;
    [[nodiscard]] const IPlatformWindow& Window() const noexcept override {
        return window_;
    }
    [[nodiscard]] DeviceEventBatch PollInput() noexcept override;
    void QueueInputRebaseline() noexcept override;
    void SetInputTrace(NativeInputBuffer::Trace trace) noexcept override;
    [[nodiscard]] bool IsInputClosed() const noexcept override;
    [[nodiscard]] std::uint64_t LastNativeInputSequence() const noexcept override;
    [[nodiscard]] std::uint64_t InputLossCount() const noexcept override;

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    PlatformWindowDesc desc_{};
    Win32Window window_{};
    Win32NativeInput input_{};
    IPlatformAppHooks* hooks_ = nullptr;
    std::uint32_t loadedWidth_ = 0;
    std::uint32_t loadedHeight_ = 0;
    bool initialized_ = false;
    bool hasEverLoadedSurface_ = false;
    bool surfaceLoaded_ = false;
    bool quitRequested_ = false;
    bool resetRequested_ = false;
    bool hasPendingReload_ = false;
    PlatformReloadKind pendingReload_ = PlatformReloadKind::Resize;
    Application::ReloadReason deferredLoadReason_ = Application::ReloadReason::InitialLoad;
};

} // namespace JetEngine::Platform::Private
