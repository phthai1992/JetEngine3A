#pragma once

#include "RuntimeLifecycleTypes.h"

#include <cstdint>

namespace JetEngine::EngineRuntime {

// The eight operations EngineRuntime exposes to a host. Adding a state to
// SessionState or SurfaceState is a data change to the table below plus one
// test extension -- never an edit spread across each operation.
enum class LifecycleOperation : std::uint8_t {
    Initialize,
    RequestOpenWorld,
    LoadRenderSurface,
    Tick,
    RenderFrame,
    UnloadRenderSurface,
    BeginShutdown,
    FinalizeShutdown,
};

namespace Private {

[[nodiscard]] constexpr std::uint8_t SessionMask(SessionState state) noexcept {
    return static_cast<std::uint8_t>(1u << static_cast<std::uint8_t>(state));
}

[[nodiscard]] constexpr std::uint8_t SurfaceMask(SurfaceState state) noexcept {
    return static_cast<std::uint8_t>(1u << static_cast<std::uint8_t>(state));
}

constexpr std::uint8_t AllSessionStates = static_cast<std::uint8_t>(
    SessionMask(SessionState::Constructed) | SessionMask(SessionState::Initialized) |
    SessionMask(SessionState::Running) | SessionMask(SessionState::ShuttingDown) |
    SessionMask(SessionState::Terminated));

constexpr std::uint8_t AllSurfaceStates =
    static_cast<std::uint8_t>(SurfaceMask(SurfaceState::None) | SurfaceMask(SurfaceState::Bound) |
                              SurfaceMask(SurfaceState::Loaded));

struct TransitionRule final {
    std::uint8_t allowedSessions;
    std::uint8_t allowedSurfaces;
};

[[nodiscard]] constexpr TransitionRule RuleFor(LifecycleOperation operation) noexcept {
    switch (operation) {
    case LifecycleOperation::Initialize:
        return TransitionRule{SessionMask(SessionState::Constructed), AllSurfaceStates};
    case LifecycleOperation::RequestOpenWorld:
        return TransitionRule{static_cast<std::uint8_t>(SessionMask(SessionState::Initialized) |
                                                        SessionMask(SessionState::Running)),
                              AllSurfaceStates};
    case LifecycleOperation::LoadRenderSurface:
        return TransitionRule{static_cast<std::uint8_t>(SessionMask(SessionState::Initialized) |
                                                        SessionMask(SessionState::Running)),
                              static_cast<std::uint8_t>(SurfaceMask(SurfaceState::None) |
                                                        SurfaceMask(SurfaceState::Bound))};
    case LifecycleOperation::Tick:
        return TransitionRule{SessionMask(SessionState::Running), AllSurfaceStates};
    case LifecycleOperation::RenderFrame:
        return TransitionRule{SessionMask(SessionState::Running),
                              SurfaceMask(SurfaceState::Loaded)};
    case LifecycleOperation::UnloadRenderSurface:
        return TransitionRule{
            static_cast<std::uint8_t>(AllSessionStates & ~SessionMask(SessionState::Terminated)),
            SurfaceMask(SurfaceState::Loaded)};
    case LifecycleOperation::BeginShutdown:
        return TransitionRule{
            static_cast<std::uint8_t>(AllSessionStates & ~SessionMask(SessionState::Terminated)),
            AllSurfaceStates};
    case LifecycleOperation::FinalizeShutdown:
        return TransitionRule{AllSessionStates, AllSurfaceStates};
    }
    return TransitionRule{0, 0};
}

} // namespace Private

// Rejection rule: an operation whose preconditions fail must return a named
// invalid-transition failure and mutate nothing observable. Callers evaluate
// this once, before any state mutation.
[[nodiscard]] constexpr bool IsTransitionAllowed(LifecycleOperation operation, SessionState session,
                                                 SurfaceState surface) noexcept {
    const Private::TransitionRule rule = Private::RuleFor(operation);
    return (rule.allowedSessions & Private::SessionMask(session)) != 0 &&
           (rule.allowedSurfaces & Private::SurfaceMask(surface)) != 0;
}

[[nodiscard]] constexpr const char* LifecycleOperationName(LifecycleOperation operation) noexcept {
    switch (operation) {
    case LifecycleOperation::Initialize:
        return "Initialize";
    case LifecycleOperation::RequestOpenWorld:
        return "RequestOpenWorld";
    case LifecycleOperation::LoadRenderSurface:
        return "LoadRenderSurface";
    case LifecycleOperation::Tick:
        return "Tick";
    case LifecycleOperation::RenderFrame:
        return "RenderFrame";
    case LifecycleOperation::UnloadRenderSurface:
        return "UnloadRenderSurface";
    case LifecycleOperation::BeginShutdown:
        return "BeginShutdown";
    case LifecycleOperation::FinalizeShutdown:
        return "FinalizeShutdown";
    }
    return "Unknown";
}

} // namespace JetEngine::EngineRuntime
