#pragma once

#include "ReloadReason.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::Launcher::Private {

enum class FoundationHostPlatform : std::uint8_t {
    Windows,
    Android,
};

enum class FoundationReloadKind : std::uint8_t {
    All,
    Resize,
    RenderTarget,
};

class FoundationHostLifecyclePolicy final {
public:
    explicit FoundationHostLifecyclePolicy(FoundationHostPlatform platform) noexcept
        : platform_(platform) {}

    [[nodiscard]] Core::RuntimeResult CommitSessionInitialized(std::uint64_t worldId,bool deferred=false) {
        if (initialized_ || (!deferred && worldId == 0)) {
            return Invalid("FoundationHost.SessionInit",
                           "A new session requires no active session; eager startup requires a World id.");
        }
        initialized_ = true;
        hasEverLoadedSurface_ = false;
        drawable_ = false;
        finalExitCommitted_ = false;
        worldId_ = worldId;
        ++sessionGeneration_;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Application::ReloadReason
    ClassifyLoad(FoundationReloadKind kind) const noexcept {
        if (!hasEverLoadedSurface_) { return Application::ReloadReason::InitialLoad; }
        switch (kind) {
        case FoundationReloadKind::Resize: return Application::ReloadReason::Resize;
        case FoundationReloadKind::RenderTarget:
            return Application::ReloadReason::RenderTargetChange;
        case FoundationReloadKind::All:
            return platform_ == FoundationHostPlatform::Android
                       ? Application::ReloadReason::SurfaceRecreated
                       : Application::ReloadReason::InitialLoad;
        }
        return Application::ReloadReason::InitialLoad;
    }

    [[nodiscard]] Application::ReloadReason
    ClassifyUnload(FoundationReloadKind kind) const noexcept {
        switch (kind) {
        case FoundationReloadKind::Resize: return Application::ReloadReason::Resize;
        case FoundationReloadKind::RenderTarget:
            return Application::ReloadReason::RenderTargetChange;
        case FoundationReloadKind::All:
            return platform_ == FoundationHostPlatform::Android
                       ? Application::ReloadReason::SurfaceRecreated
                       : Application::ReloadReason::Shutdown;
        }
        return Application::ReloadReason::Shutdown;
    }

    [[nodiscard]] Core::RuntimeResult CommitSurfaceLoaded() {
        if (!initialized_ || drawable_ || finalExitCommitted_) {
            return Invalid("FoundationHost.SurfaceLoad",
                           "An initialized non-drawable session is required for surface load.");
        }
        ++surfaceGeneration_;
        hasEverLoadedSurface_ = true;
        drawable_ = true;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult BeginSurfaceUnload() {
        if (!initialized_) {
            return Invalid("FoundationHost.SurfaceUnload",
                           "An initialized session is required for surface unload.");
        }
        drawable_ = false;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult CommitFinalExit() {
        if (finalExitCommitted_) { return Core::RuntimeResult::Success(); }
        drawable_ = false;
        initialized_ = false;
        finalExitCommitted_ = true;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] bool CanDraw() const noexcept { return initialized_ && drawable_; }
    [[nodiscard]] bool HasEverLoadedSurface() const noexcept {
        return hasEverLoadedSurface_;
    }
    [[nodiscard]] bool FinalExitCommitted() const noexcept { return finalExitCommitted_; }
    [[nodiscard]] std::uint64_t SessionGeneration() const noexcept {
        return sessionGeneration_;
    }
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept {
        return surfaceGeneration_;
    }
    [[nodiscard]] std::uint64_t WorldId() const noexcept { return worldId_; }
    Core::RuntimeResult ObserveWorldIdentity(std::uint64_t id){
        if(!initialized_||!id)return Invalid("FoundationHost.WorldIdentity","An initialized session and current World are required.");
        worldId_=id;return Core::RuntimeResult::Success();
    }

private:
    static Core::RuntimeResult Invalid(const char* stage, const char* message) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            stage, message);
    }

    FoundationHostPlatform platform_ = FoundationHostPlatform::Windows;
    std::uint64_t sessionGeneration_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
    std::uint64_t worldId_ = 0;
    bool initialized_ = false;
    bool hasEverLoadedSurface_ = false;
    bool drawable_ = false;
    bool finalExitCommitted_ = false;
};

} // namespace JetEngine::Launcher::Private
