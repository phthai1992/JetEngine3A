#pragma once

#include "Math.h"

namespace JetEngine::ArchitectureFixtures {
struct RawMathLeak final {
    ::vec3 rawUpstreamValue;
    ::Point3 unsupportedUpstreamValue;
};
} // namespace JetEngine::ArchitectureFixtures
