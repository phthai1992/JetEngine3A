#pragma once

#include <cstdint>

namespace JetEngine::Application {

// Engine-owned, produced once per frame by EngineRuntime and lent to the World
// tick and the game update for the duration of that callback only. tickIndex and
// frameIndex are independent counters: a skipped presentation must not stall
// tickIndex, and a paused session must not stall frameIndex.
struct FrameTime final {
    double deltaSeconds = 0.0;      // after pause and dilation; 0.0 while paused
    double realDeltaSeconds = 0.0;  // unscaled, always advances
    double worldTimeSeconds = 0.0;  // accumulated deltaSeconds since world BeginPlay
    std::uint64_t tickIndex = 0;    // advances once per accepted gameplay update
    std::uint64_t frameIndex = 0;   // advances once per submitted frame
    bool paused = false;
};

} // namespace JetEngine::Application
