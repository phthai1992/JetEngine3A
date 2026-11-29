#include "AndroidApplication.h"

#include "PlatformLog.h"

#include <android/looper.h>
#include <android/native_activity.h>
#include <time.h>

#include <memory>

namespace JetEngine::Platform::Private {
namespace {

std::uint64_t MonotonicNanoseconds() noexcept {
    timespec ts{};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0 || ts.tv_sec < 0 || ts.tv_nsec < 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

} // namespace

AndroidApplication::AndroidApplication(android_app* app) noexcept : app_(app) {}

AndroidApplication::~AndroidApplication() {
    input_.Shutdown();
    window_.UnbindWindow();
}

void AndroidApplication::AppCmdCallback(android_app* app, std::int32_t command) {
    if (app == nullptr || app->userData == nullptr) {
        return;
    }
    auto* self = static_cast<AndroidApplication*>(app->userData);
    self->HandleAppCmd(command);
}

bool AndroidApplication::LoadSurface(Application::ReloadReason reason) {
    if (hooks_ == nullptr || surfaceLoaded_ || !window_.HasDrawableExtent()) {
        return false;
    }
    const auto loadResult = hooks_->OnLoadSurface(reason, window_);
    if (!loadResult) {
        JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                          "Platform.Android",
                          "OnLoadSurface failed: %s",
                          loadResult.Message().c_str());
        exitCode_ = 1;
        RequestQuit();
        return false;
    }
    surfaceLoaded_ = true;
    hasEverLoadedSurface_ = true;
    loadedWidth_ = window_.ClientWidth();
    loadedHeight_ = window_.ClientHeight();
    return true;
}

void AndroidApplication::UnloadSurface(Application::ReloadReason reason) {
    if (hooks_ != nullptr && surfaceLoaded_) {
        hooks_->OnUnloadSurface(reason);
    }
    surfaceLoaded_ = false;
    loadedWidth_ = 0;
    loadedHeight_ = 0;
}

void AndroidApplication::TeardownSession() {
    UnloadSurface(Application::ReloadReason::Shutdown);
    if (hooks_ != nullptr && initialized_) {
        hooks_->OnExit();
        initialized_ = false;
    }
}

void AndroidApplication::HandleAppCmd(std::int32_t command) {
    switch (command) {
    case APP_CMD_INIT_WINDOW: {
        window_.BindWindow(app_ != nullptr ? app_->window : nullptr);
        window_.SetMinimized(false);
        if (initialized_ && window_.HasDrawableExtent() && !surfaceLoaded_) {
            const auto reason = hasEverLoadedSurface_
                                    ? Application::ReloadReason::SurfaceRecreated
                                    : Application::ReloadReason::InitialLoad;
            (void)LoadSurface(reason);
        }
        break;
    }
    case APP_CMD_TERM_WINDOW: {
        JET_PLATFORM_LOGF(PlatformLogLevel::Info, "Platform.Android", "term window");
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnInterrupted();
        }
        input_.QueueRebaseline();
        // Synchronously unload the surface before returning from APP_CMD_TERM_WINDOW
        // while ANativeWindow* is still valid. Session and World remain alive.
        UnloadSurface(Application::ReloadReason::SurfaceRecreated);
        window_.UnbindWindow();
        break;
    }
    case APP_CMD_WINDOW_RESIZED:
    case APP_CMD_CONTENT_RECT_CHANGED: {
        input_.QueueRebaseline();
        window_.RefreshExtent();
        if (surfaceLoaded_ && window_.HasDrawableExtent() &&
            (window_.ClientWidth() != loadedWidth_ || window_.ClientHeight() != loadedHeight_)) {
            RequestSurfaceReload(PlatformReloadKind::Resize);
        } else if (initialized_ && !surfaceLoaded_ && window_.HasDrawableExtent()) {
            const auto reason = hasEverLoadedSurface_
                                    ? Application::ReloadReason::SurfaceRecreated
                                    : Application::ReloadReason::InitialLoad;
            (void)LoadSurface(reason);
        }
        break;
    }
    case APP_CMD_RESUME:
        resumed_ = true;
        window_.SetMinimized(false);
        window_.RefreshExtent();
        if (surfaceLoaded_ && window_.HasDrawableExtent() &&
            (window_.ClientWidth() != loadedWidth_ || window_.ClientHeight() != loadedHeight_)) {
            RequestSurfaceReload(PlatformReloadKind::Resize);
        }
        break;
    case APP_CMD_PAUSE:
        resumed_ = false;
        window_.SetMinimized(true);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnInterrupted();
        }
        break;
    case APP_CMD_STOP:
        resumed_ = false;
        window_.SetMinimized(true);
        break;
    case APP_CMD_GAINED_FOCUS:
        focused_ = true;
        window_.SetFocused(true);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnFocusChanged(true);
        }
        break;
    case APP_CMD_LOST_FOCUS:
        focused_ = false;
        window_.SetFocused(false);
        if (hooks_ != nullptr && initialized_) {
            hooks_->OnFocusChanged(false);
            hooks_->OnInterrupted();
        }
        break;
    case APP_CMD_DESTROY:
        quitRequested_ = true;
        input_.Shutdown();
        TeardownSession();
        window_.UnbindWindow();
        break;
    default:
        break;
    }
}

int AndroidApplication::Run(IPlatformAppHooks& hooks) {
    if (app_ == nullptr) {
        JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                          "Platform.Android",
                          "Run called with null native Android app pointer.");
        return 1;
    }

    hooks_ = &hooks;
    exitCode_ = 0;
    initialized_ = false;
    hasEverLoadedSurface_ = false;
    surfaceLoaded_ = false;
    resumed_ = true;
    focused_ = true;
    quitRequested_ = false;
    resetRequested_ = false;
    hasPendingReload_ = false;
    loadedWidth_ = 0;
    loadedHeight_ = 0;

    void* const previousUserData = app_->userData;
    void (*const previousAppCmd)(android_app*, std::int32_t) = app_->onAppCmd;
    std::int32_t (*const previousInputEvent)(android_app*, AInputEvent*) = app_->onInputEvent;

    app_->userData = this;
    app_->onAppCmd = &AppCmdCallback;
    app_->onInputEvent = nullptr;

    if (!input_.Attach(app_)) {
        JET_PLATFORM_LOGF(PlatformLogLevel::Warning,
                          "Platform.Android",
                          "Native input attachment failed; continuing with closed input state.");
    }

    auto restoreCallbacks = [&]() {
        input_.Shutdown();
        window_.UnbindWindow();
        app_->onAppCmd = previousAppCmd;
        app_->onInputEvent = previousInputEvent;
        app_->userData = previousUserData;
        hooks_ = nullptr;
    };

    auto startSession = [&]() -> bool {
        const auto initResult = hooks.OnInitialize(*this);
        if (!initResult) {
            JET_PLATFORM_LOGF(PlatformLogLevel::Error,
                              "Platform.Android",
                              "OnInitialize failed: %s",
                              initResult.Message().c_str());
            return false;
        }
        initialized_ = true;
        if (app_->window != nullptr) {
            window_.BindWindow(app_->window);
            window_.SetMinimized(false);
            if (window_.HasDrawableExtent() && !LoadSurface(Application::ReloadReason::InitialLoad)) {
                TeardownSession();
                return false;
            }
        }
        return true;
    };

    if (!startSession()) {
        restoreCallbacks();
        return 1;
    }

    std::uint64_t previousNs = MonotonicNanoseconds();

    while (!quitRequested_ && !app_->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        const bool hasImmediateWork =
            resetRequested_ || hasPendingReload_ ||
            (!surfaceLoaded_ && window_.HasDrawableExtent()) ||
            (resumed_ && surfaceLoaded_ && window_.HasDrawableExtent());
        int pollTimeout = hasImmediateWork ? 0 : -1;
        while (ALooper_pollOnce(pollTimeout,
                                nullptr,
                                &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            pollTimeout = 0;
            if (source != nullptr) {
                source->process(app_, source);
            }
            if (quitRequested_ || app_->destroyRequested) {
                break;
            }
        }
        if (quitRequested_ || app_->destroyRequested) {
            break;
        }

        if (resetRequested_) {
            resetRequested_ = false;
            hasPendingReload_ = false;
            hasEverLoadedSurface_ = false;
            TeardownSession();
            input_.QueueRebaseline();
            if (!startSession()) {
                exitCode_ = 1;
                break;
            }
            previousNs = MonotonicNanoseconds();
            continue;
        }

        if (hasPendingReload_) {
            const PlatformReloadKind reloadKind = pendingReload_;
            hasPendingReload_ = false;
            Application::ReloadReason reason = Application::ReloadReason::Resize;
            if (reloadKind == PlatformReloadKind::RenderTarget) {
                reason = Application::ReloadReason::RenderTargetChange;
            } else if (reloadKind == PlatformReloadKind::All) {
                reason = hasEverLoadedSurface_ ? Application::ReloadReason::SurfaceRecreated
                                               : Application::ReloadReason::InitialLoad;
            }
            if (surfaceLoaded_) {
                UnloadSurface(reason);
            }
            window_.RefreshExtent();
            if (window_.HasDrawableExtent() && !LoadSurface(reason)) {
                break;
            }
        } else if (!surfaceLoaded_ && window_.HasDrawableExtent()) {
            const auto reason = hasEverLoadedSurface_
                                    ? Application::ReloadReason::SurfaceRecreated
                                    : Application::ReloadReason::InitialLoad;
            if (!LoadSurface(reason)) {
                break;
            }
        }

        const std::uint64_t currentNs = MonotonicNanoseconds();
        const std::uint64_t elapsedNs = currentNs >= previousNs ? (currentNs - previousNs) : 0;
        previousNs = currentNs;
        const float deltaSeconds = static_cast<float>(static_cast<double>(elapsedNs) * 1e-9);

        if (resumed_ && surfaceLoaded_ && window_.HasDrawableExtent()) {
            hooks.OnUpdate(deltaSeconds);
            if (!quitRequested_ && !app_->destroyRequested && surfaceLoaded_ &&
                window_.HasDrawableExtent()) {
                hooks.OnDraw();
            }
        }
    }

    input_.Shutdown();
    TeardownSession();
    restoreCallbacks();
    return exitCode_;
}

void AndroidApplication::RequestSurfaceReload(PlatformReloadKind kind) noexcept {
    hasPendingReload_ = true;
    pendingReload_ = kind;
}

void AndroidApplication::RequestReset() noexcept { resetRequested_ = true; }

void AndroidApplication::RequestQuit() noexcept {
    quitRequested_ = true;
    if (app_ != nullptr && app_->activity != nullptr && !app_->destroyRequested) {
        ANativeActivity_finish(app_->activity);
    }
}

DeviceEventBatch AndroidApplication::PollInput() noexcept { return input_.Poll(); }

void AndroidApplication::QueueInputRebaseline() noexcept { input_.QueueRebaseline(); }

void AndroidApplication::SetInputTrace(NativeInputBuffer::Trace trace) noexcept {
    input_.SetTrace(trace);
}

bool AndroidApplication::IsInputClosed() const noexcept { return input_.IsClosed(); }

std::uint64_t AndroidApplication::LastNativeInputSequence() const noexcept {
    return input_.LastNativeSequence();
}

std::uint64_t AndroidApplication::InputLossCount() const noexcept { return input_.LossCount(); }

} // namespace JetEngine::Platform::Private

namespace JetEngine::Platform {

__attribute__((weak)) Core::Owned<IPlatformAppHooks> CreateLauncherPlatformHooks() {
    return nullptr;
}

Core::Owned<IPlatformApplication> CreateAndroidApplication(void* nativeAndroidApp) {
    return std::make_unique<Private::AndroidApplication>(
        static_cast<android_app*>(nativeAndroidApp));
}

} // namespace JetEngine::Platform

extern "C" void android_main(struct android_app* app) {
    auto hooks = JetEngine::Platform::CreateLauncherPlatformHooks();
    if (!hooks) {
        JET_PLATFORM_LOGF(JetEngine::Platform::PlatformLogLevel::Error,
                          "Platform.Android",
                          "CreateLauncherPlatformHooks returned null; aborting android_main.");
        return;
    }
    auto platformApp = JetEngine::Platform::CreateAndroidApplication(app);
    if (!platformApp) {
        JET_PLATFORM_LOGF(JetEngine::Platform::PlatformLogLevel::Error,
                          "Platform.Android",
                          "CreateAndroidApplication returned null; aborting android_main.");
        return;
    }
    (void)platformApp->Run(*hooks);
}
