#pragma once

#include <cstdint>

namespace JetEngine::World {

// Roadmap 003.17 would put an active-camera record here; ADR-0007 and ADR-0008
// both forbid it, so it needs a superseding decision first.
struct WorldState final {
    std::uint32_t activeCameraIndex = 0;
};

} // namespace JetEngine::World
