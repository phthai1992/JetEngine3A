#pragma once

#include "IPlatformWindow.h"
#include "PlatformInput.h"
#include "PlatformLifecyclePolicy.h"
#include "PlatformWindowDesc.h"
#include "ReloadReason.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::Platform {

class IPlatformApplication;

/// Main-thread lifecycle hooks implemented by the composition root (Launcher).
class IPlatformAppHooks {
public:
    virtual ~IPlatformAppHooks() = default;

    [[nodiscard]] virtual Core::RuntimeResult OnInitialize(IPlatformApplication& app) = 0;
    [[nodiscard]] virtual Core::RuntimeResult OnLoadSurface(Application::ReloadReason reason,
                                                            const IPlatformWindow& window) = 0;
    virtual void OnUnloadSurface(Application::ReloadReason reason) = 0;
    virtual void OnUpdate(float deltaSeconds) = 0;
    virtual void OnDraw() = 0;
    virtual void OnExit() = 0;
    virtual void OnFocusChanged(bool focused) noexcept {
        (void)focused;
    }
    virtual void OnInterrupted() noexcept {
    }
};

/// OS-owned native application loop and host control surface.
class IPlatformApplication {
public:
    virtual ~IPlatformApplication() = default;

    [[nodiscard]] virtual int Run(IPlatformAppHooks& hooks) = 0;
    [[nodiscard]] virtual PlatformKind Kind() const noexcept = 0;
    [[nodiscard]] virtual void* NativeAssetContext() const noexcept {
        return nullptr;
    }
    virtual void RequestSurfaceReload(PlatformReloadKind kind) noexcept = 0;
    virtual void RequestReset() noexcept = 0;
    virtual void RequestQuit() noexcept = 0;
    [[nodiscard]] virtual const IPlatformWindow& Window() const noexcept = 0;
    [[nodiscard]] virtual DeviceEventBatch PollInput() noexcept = 0;
    virtual void QueueInputRebaseline() noexcept = 0;
    virtual void SetInputTrace(NativeInputBuffer::Trace trace) noexcept = 0;
    [[nodiscard]] virtual bool IsInputClosed() const noexcept = 0;
    [[nodiscard]] virtual std::uint64_t LastNativeInputSequence() const noexcept = 0;
    [[nodiscard]] virtual std::uint64_t InputLossCount() const noexcept = 0;
};

/// Implemented by the single production composition root (Launcher) on Android
/// so Platform's android_main can launch it without Platform depending on Launcher.
[[nodiscard]] Core::Owned<IPlatformAppHooks> CreateLauncherPlatformHooks();

/// Creates the Win32 native application host. Available on Windows builds.
[[nodiscard]] Core::Owned<IPlatformApplication>
CreateWin32Application(const PlatformWindowDesc& desc);

/// Creates the Android NDK native application host. Available on Android builds.
/// `nativeAndroidApp` is an opaque borrowed native application state pointer.
[[nodiscard]] Core::Owned<IPlatformApplication> CreateAndroidApplication(void* nativeAndroidApp);

} // namespace JetEngine::Platform
