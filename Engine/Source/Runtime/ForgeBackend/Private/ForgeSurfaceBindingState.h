#pragma once

#include "BuildConfig.h"
#include "RuntimeResult.h"

#include <cstdint>
#if JETENGINE_ENABLE_THREAD_VALIDATION
#include <thread>
#endif

namespace JetEngine::ForgeBackend::Private {

enum class ForgeSurfaceBindingPhase : std::uint8_t {
    Unbound,
    Bound,
    SurfaceLoaded,
};

class ForgeSurfaceBindingState final {
public:
    [[nodiscard]] Core::RuntimeResult Bind(std::uintptr_t windowValue,
                                           bool deviceInitialized) {
        if (auto thread = ValidateOwnerThread("ForgeSurface.Bind"); !thread) { return thread; }
        if (windowValue == 0) {
            return Failure(Core::RuntimeResultCode::InvalidArgument, "ForgeSurface.Bind",
                           "A non-zero application window is required.");
        }
        if (!deviceInitialized) {
            return Failure(Core::RuntimeResultCode::InvalidTransition, "ForgeSurface.Bind",
                           "The Forge graphics device must be initialized before binding.");
        }
        if (phase_ != ForgeSurfaceBindingPhase::Unbound) {
            return Failure(Core::RuntimeResultCode::InvalidTransition, "ForgeSurface.Bind",
                           "The application window is already bound or surface-loaded.");
        }
        windowValue_ = windowValue;
        phase_ = ForgeSurfaceBindingPhase::Bound;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult PrepareSurfaceLoad() const {
        if (auto thread = ValidateOwnerThread("ForgeSurface.Load"); !thread) { return thread; }
        return phase_ == ForgeSurfaceBindingPhase::Bound
                   ? Core::RuntimeResult::Success()
                   : Failure(Core::RuntimeResultCode::SurfaceUnavailable, "ForgeSurface.Load",
                             "A current application window must be bound before surface load.");
    }

    [[nodiscard]] Core::RuntimeResult CommitSurfaceLoad() {
        if (auto ready = PrepareSurfaceLoad(); !ready) { return ready; }
        phase_ = ForgeSurfaceBindingPhase::SurfaceLoaded;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult CommitSurfaceUnload() {
        if (auto thread = ValidateOwnerThread("ForgeSurface.Unload"); !thread) { return thread; }
        if (phase_ != ForgeSurfaceBindingPhase::SurfaceLoaded) {
            return Failure(Core::RuntimeResultCode::InvalidTransition, "ForgeSurface.Unload",
                           "A loaded surface is required before committing surface unload.");
        }
        phase_ = ForgeSurfaceBindingPhase::Bound;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult Clear() {
        if (auto thread = ValidateOwnerThread("ForgeSurface.Clear"); !thread) { return thread; }
        if (phase_ == ForgeSurfaceBindingPhase::SurfaceLoaded) {
            return Failure(Core::RuntimeResultCode::InvalidTransition, "ForgeSurface.Clear",
                           "Surface resources must be unloaded before clearing the window.");
        }
        if (phase_ == ForgeSurfaceBindingPhase::Unbound) {
            return Core::RuntimeResult::Success();
        }
        windowValue_ = 0;
        phase_ = ForgeSurfaceBindingPhase::Unbound;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] Core::RuntimeResult ValidateOwnerThread(const char* stage) const {
#if JETENGINE_ENABLE_THREAD_VALIDATION
        if (std::this_thread::get_id() != ownerThread_) {
            return Failure(Core::RuntimeResultCode::ThreadViolation, stage,
                           "Surface binding must execute on the graphics owner thread.");
        }
#else
        (void)stage;
#endif
        return Core::RuntimeResult::Success();
    }

    void ResetAfterDependentResourcesAreGone() noexcept {
        windowValue_ = 0;
        phase_ = ForgeSurfaceBindingPhase::Unbound;
    }

    [[nodiscard]] ForgeSurfaceBindingPhase Phase() const noexcept { return phase_; }
    [[nodiscard]] std::uintptr_t WindowValue() const noexcept { return windowValue_; }

private:
    static Core::RuntimeResult Failure(Core::RuntimeResultCode code, const char* stage,
                                       const char* message) {
        return Core::RuntimeResult::Failure(code, stage ? stage : "ForgeSurface.Unknown",
                                            message ? message : "Surface binding failed.");
    }

    std::uintptr_t windowValue_ = 0;
    ForgeSurfaceBindingPhase phase_ = ForgeSurfaceBindingPhase::Unbound;
#if JETENGINE_ENABLE_THREAD_VALIDATION
    std::thread::id ownerThread_ = std::this_thread::get_id();
#endif
};

} // namespace JetEngine::ForgeBackend::Private
