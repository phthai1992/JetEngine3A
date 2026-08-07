#pragma once

#include <cstdint>

namespace JetEngine::EngineRuntime {

// Session readiness. Says nothing about the presentation surface: a Running
// session may have no drawable surface at all. Transitions are owned by
// EngineRuntime and occur only on the application main thread.
enum class SessionState : std::uint8_t {
    Constructed,
    Initialized,
    Running,
    ShuttingDown,
    Terminated,
};

// Presentation-surface readiness. Independent of SessionState; no operation may
// infer one axis from the other.
enum class SurfaceState : std::uint8_t {
    None,   // no window bound
    Bound,  // window bound, no GPU surface resources
    Loaded, // drawable
};

[[nodiscard]] constexpr bool CanTick(SessionState session) noexcept {
    return session == SessionState::Running;
}

[[nodiscard]] constexpr bool CanRender(SessionState session, SurfaceState surface) noexcept {
    return CanTick(session) && surface == SurfaceState::Loaded;
}

// A generation identifies one complete engine session. It changes after a full
// host reset, but remains stable across resize, render-target reloads, and
// World transitions.
using RuntimeSessionGeneration = std::uint64_t;

} // namespace JetEngine::EngineRuntime
