#pragma once

#include "AndroidNativeInput.h"
#include "AndroidWindow.h"
#include "IPlatformApplication.h"

#include <android_native_app_glue.h>

#include <cstdint>

namespace JetEngine::Platform::Private {

class AndroidApplication final : public IPlatformApplication {
public:
    explicit AndroidApplication(android_app* app) noexcept;
    ~AndroidApplication() override;

    AndroidApplication(const AndroidApplication&) = delete;
    AndroidApplication& operator=(const AndroidApplication&) = delete;

    [[nodiscard]] int Run(IPlatformAppHooks& hooks) override;
    [[nodiscard]] PlatformKind Kind() const noexcept override {
        return PlatformKind::Android;
    }
    [[nodiscard]] void* NativeAssetContext() const noexcept override {
        return (app_ != nullptr && app_->activity != nullptr) ? app_->activity->assetManager
                                                              : nullptr;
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
    static void AppCmdCallback(android_app* app, std::int32_t command);
    void HandleAppCmd(std::int32_t command);
    bool LoadSurface(Application::ReloadReason reason);
    void UnloadSurface(Application::ReloadReason reason);
    void TeardownSession();

    android_app* app_ = nullptr;
    AndroidWindow window_{};
    AndroidNativeInput input_{};
    IPlatformAppHooks* hooks_ = nullptr;
    std::uint32_t loadedWidth_ = 0;
    std::uint32_t loadedHeight_ = 0;
    int exitCode_ = 0;
    bool initialized_ = false;
    bool hasEverLoadedSurface_ = false;
    bool surfaceLoaded_ = false;
    bool resumed_ = false;
    bool focused_ = false;
    bool quitRequested_ = false;
    bool resetRequested_ = false;
    bool hasPendingReload_ = false;
    PlatformReloadKind pendingReload_ = PlatformReloadKind::Resize;
};

} // namespace JetEngine::Platform::Private
