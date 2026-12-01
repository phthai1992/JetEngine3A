#pragma once

#include <cstdint>

namespace JetEngine::EngineRuntime {

// Test-only seam carried by engine-owned types. Production launchers use None;
// Automation may select one named startup stage and each EngineRuntime consumes
// it at most once.
enum class RuntimeFailureStage : std::uint8_t {
    None,
    Initialize,
    LoadRenderSurface,
};

class RuntimeFailureInjection final {
public:
    explicit constexpr RuntimeFailureInjection(
        RuntimeFailureStage stage = RuntimeFailureStage::None) noexcept
        : stage_(stage) {
    }

    [[nodiscard]] constexpr RuntimeFailureStage Stage() const noexcept {
        return stage_;
    }

private:
    RuntimeFailureStage stage_;
};

} // namespace JetEngine::EngineRuntime
