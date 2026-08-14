#pragma once

#include <cstdint>

namespace JetEngine::World {

struct SessionRules final {
    // The active game mode decides how the session scores; that decision
    // belongs above this layer.
    std::uint32_t ruleSetId = 0;
};

} // namespace JetEngine::World
