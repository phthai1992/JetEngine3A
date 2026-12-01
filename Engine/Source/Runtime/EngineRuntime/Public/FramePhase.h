#pragma once

#include <cstdint>

namespace JetEngine::EngineRuntime {

// Named, ordered frame sequence. Every phase runs every frame unless noted.
// A World is created or destroyed only in WorldTransition; a World-owned object
// is released only in DeferredRelease; Extract and Render are reserved and empty
// and must not modify engine, world, or game state.
enum class FramePhase : std::uint8_t {
    BeginFrame,
    Input,
    WorldTransition,
    Tick,
    DeferredRelease,
    Extract,
    Render,
    Present,
    EndFrame,
};

[[nodiscard]] inline const char* FramePhaseName(FramePhase phase) noexcept {
    switch (phase) {
    case FramePhase::BeginFrame:
        return "BeginFrame";
    case FramePhase::Input:
        return "Input";
    case FramePhase::WorldTransition:
        return "WorldTransition";
    case FramePhase::Tick:
        return "Tick";
    case FramePhase::DeferredRelease:
        return "DeferredRelease";
    case FramePhase::Extract:
        return "Extract";
    case FramePhase::Render:
        return "Render";
    case FramePhase::Present:
        return "Present";
    case FramePhase::EndFrame:
        return "EndFrame";
    }
    return "Unknown";
}

} // namespace JetEngine::EngineRuntime
