#include "Win32Application.h"

#include "PlatformLog.h"

#include <utility>

namespace JetEngine::Platform::Private {

Win32Application::Win32Application(PlatformWindowDesc desc) : desc_(std::move(desc)) {}

Win32Application::~Win32Application() {
    input_.Shutdown();
    window_.Destroy();
}

LRESULT CALLBACK Win32Application::WindowProc(HWND hwnd,
                                              UINT message,
                                              WPARAM wParam,
                                              LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<Win32Application*>(createStruct->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    auto* self = reinterpret_cast<Win32Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self != nullptr) {
        return self->HandleMessage(hwnd, message, wParam, lParam);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT Win32Application::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_SIZE: {
        const bool minimized = (wParam == SIZE_MINIMIZED);
        const auto width = static_cast<std::uint32_t>(LOWORD(lParam));
        const auto height = static_cast<std::uint32_t>(HIWORD(lParam));
        window_.OnSize(width, height, minimized);
        if (!minimized && width > 0 && height > 0 && surfaceLoaded_ &&
            (width != loadedWidth_ || height != loadedHeight_)) {
            RequestSurfaceReload(PlatformReloadKind::Resize);
        }
        return 0;
    }
    case WM_ACTIVATEAPP: {
        const bool active = (wParam != 0);
        window_.SetFocused(active);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnFocusChanged(active);
            if (!active) {
                hooks_->OnInterrupted();
            }
        }
        return 0;
    }
    case WM_SETFOCUS:
        window_.SetFocused(true);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnFocusChanged(true);
        }
        return 0;
    case WM_KILLFOCUS:
        window_.SetFocused(false);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnFocusChanged(false);
            hooks_->OnInterrupted();
        }
        return 0;
    case WM_CLOSE:
        quitRequested_ = true;
        return 0;
    case WM_DESTROY:
        // If destroyed externally, synchronously unload surface while HWND is still valid.
        if (hooks_ != nullptr && surfaceLoaded_) {
            hooks_->OnUnloadSurface(Application::ReloadReason::Shutdown);
            surfaceLoaded_ = false;
            loadedWidth_ = 0;
            loadedHeight_ = 0;
        }
        quitRequested_ = true;
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        window_.OnNativeDestroyed();
        return DefWindowProcW(hwnd, message, wParam, lParam);
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

int Win32Application::Run(IPlatformAppHooks& hooks) {
    hooks_ = &hooks;
    initialized_ = false;
    hasEverLoadedSurface_ = false;
    quitRequested_ = false;
    resetRequested_ = false;
    hasPendingReload_ = false;
    surfaceLoaded_ = false;
    loadedWidth_ = 0;
    loadedHeight_ = 0;
    deferredLoadReason_ = Application::ReloadReason::InitialLoad;

    const auto createResult = window_.Create(desc_, &WindowProc, this);
    if (!createResult) {
        JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                          "Platform.Win32",
                          "Window creation failed: %s",
                          createResult.Message().c_str());
        hooks_ = nullptr;
        return 1;
    }

    if (!input_.Attach(window_.Hwnd())) {
        JET_PLATFORM_LOGF(PlatformLogLevel::Warning,
                          "Platform.Win32",
                          "Native input attachment failed; continuing with closed input state.");
    }

    window_.Show(true);

    int exitCode = 0;

    auto mapReloadReason = [&](PlatformReloadKind kind) noexcept -> Application::ReloadReason {
        switch (kind) {
        case PlatformReloadKind::RenderTarget:
            return Application::ReloadReason::RenderTargetChange;
        case PlatformReloadKind::All:
            return hasEverLoadedSurface_ ? Application::ReloadReason::SurfaceRecreated
                                         : Application::ReloadReason::InitialLoad;
        case PlatformReloadKind::Resize:
        default:
            return Application::ReloadReason::Resize;
        }
    };

    auto teardownSession = [&]() {
        if (surfaceLoaded_) {
            hooks.OnUnloadSurface(Application::ReloadReason::Shutdown);
            surfaceLoaded_ = false;
            loadedWidth_ = 0;
            loadedHeight_ = 0;
        }
        if (initialized_) {
            initialized_ = false;
            hooks.OnExit();
        }
        hasEverLoadedSurface_ = false;
        deferredLoadReason_ = Application::ReloadReason::InitialLoad;
    };

    auto startSession = [&]() -> bool {
        const auto initResult = hooks.OnInitialize(*this);
        if (!initResult) {
            JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                              "Platform.Win32",
                              "OnInitialize failed: %s",
                              initResult.Message().c_str());
            return false;
        }
        initialized_ = true;
        window_.RefreshExtent();
        if (window_.HasDrawableExtent()) {
            const auto loadResult =
                hooks.OnLoadSurface(Application::ReloadReason::InitialLoad, window_);
            if (!loadResult) {
                JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                                  "Platform.Win32",
                                  "OnLoadSurface(InitialLoad) failed: %s",
                                  loadResult.Message().c_str());
                teardownSession();
                return false;
            }
            surfaceLoaded_ = true;
            hasEverLoadedSurface_ = true;
            loadedWidth_ = window_.ClientWidth();
            loadedHeight_ = window_.ClientHeight();
        }
        return true;
    };

    if (!startSession()) {
        input_.Shutdown();
        hooks_ = nullptr;
        window_.Destroy();
        return 1;
    }

    LARGE_INTEGER frequency{};
    LARGE_INTEGER previousCounter{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&previousCounter);
    const double invFrequency =
        frequency.QuadPart > 0 ? (1.0 / static_cast<double>(frequency.QuadPart)) : 0.0;

    while (!quitRequested_) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quitRequested_ = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quitRequested_) {
            break;
        }

        if (resetRequested_) {
            resetRequested_ = false;
            hasPendingReload_ = false;
            teardownSession();
            input_.QueueRebaseline();
            if (!startSession()) {
                exitCode = 1;
                break;
            }
            QueryPerformanceCounter(&previousCounter);
            continue;
        }

        if (hasPendingReload_) {
            const PlatformReloadKind reloadKind = pendingReload_;
            hasPendingReload_ = false;
            const Application::ReloadReason reason = mapReloadReason(reloadKind);
            if (surfaceLoaded_) {
                hooks.OnUnloadSurface(reason);
                surfaceLoaded_ = false;
                loadedWidth_ = 0;
                loadedHeight_ = 0;
            }
            deferredLoadReason_ =
                hasEverLoadedSurface_ ? reason : Application::ReloadReason::InitialLoad;
            window_.RefreshExtent();
            if (window_.HasDrawableExtent()) {
                const auto reloadResult = hooks.OnLoadSurface(deferredLoadReason_, window_);
                if (!reloadResult) {
                    JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                                      "Platform.Win32",
                                      "Surface reload failed: %s",
                                      reloadResult.Message().c_str());
                    exitCode = 1;
                    break;
                }
                surfaceLoaded_ = true;
                hasEverLoadedSurface_ = true;
                loadedWidth_ = window_.ClientWidth();
                loadedHeight_ = window_.ClientHeight();
            }
        } else if (!surfaceLoaded_ && window_.HasDrawableExtent()) {
            const Application::ReloadReason reason =
                hasEverLoadedSurface_ ? deferredLoadReason_
                                      : Application::ReloadReason::InitialLoad;
            const auto loadResult = hooks.OnLoadSurface(reason, window_);
            if (!loadResult) {
                JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                                  "Platform.Win32",
                                  "Deferred OnLoadSurface failed: %s",
                                  loadResult.Message().c_str());
                exitCode = 1;
                break;
            }
            surfaceLoaded_ = true;
            hasEverLoadedSurface_ = true;
            loadedWidth_ = window_.ClientWidth();
            loadedHeight_ = window_.ClientHeight();
        }

        LARGE_INTEGER currentCounter{};
        QueryPerformanceCounter(&currentCounter);
        const LONGLONG elapsedTicks = currentCounter.QuadPart >= previousCounter.QuadPart
                                          ? (currentCounter.QuadPart - previousCounter.QuadPart)
                                          : 0;
        previousCounter = currentCounter;
        const float deltaSeconds = static_cast<float>(static_cast<double>(elapsedTicks) * invFrequency);

        hooks.OnUpdate(deltaSeconds);
        if (!quitRequested_ && surfaceLoaded_ && window_.HasDrawableExtent()) {
            hooks.OnDraw();
        }
    }

    input_.Shutdown();
    teardownSession();
    hooks_ = nullptr;
    window_.Destroy();
    return exitCode;
}

void Win32Application::RequestSurfaceReload(PlatformReloadKind kind) noexcept {
    hasPendingReload_ = true;
    pendingReload_ = kind;
}

void Win32Application::RequestReset() noexcept { resetRequested_ = true; }

void Win32Application::RequestQuit() noexcept { quitRequested_ = true; }

DeviceEventBatch Win32Application::PollInput() noexcept { return input_.Poll(); }

void Win32Application::QueueInputRebaseline() noexcept { input_.QueueRebaseline(); }

void Win32Application::SetInputTrace(NativeInputBuffer::Trace trace) noexcept {
    input_.SetTrace(trace);
}

bool Win32Application::IsInputClosed() const noexcept { return input_.IsClosed(); }

std::uint64_t Win32Application::LastNativeInputSequence() const noexcept {
    return input_.LastNativeSequence();
}

std::uint64_t Win32Application::InputLossCount() const noexcept { return input_.LossCount(); }

} // namespace JetEngine::Platform::Private

namespace JetEngine::Platform {

Core::Owned<IPlatformApplication> CreateWin32Application(const PlatformWindowDesc& desc) {
    return std::make_unique<Private::Win32Application>(desc);
}

} // namespace JetEngine::Platform
