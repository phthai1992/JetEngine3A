#pragma once

#include "BuildConfig.h"

#include <cstdint>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <string>
#include <vector>
#endif

namespace JetEngine::Core {

enum class DiagnosticOutcome { Success, Skipped, Failure };

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
struct RuntimeDiagnostic final {
    std::uint64_t sequence = 0;
    std::string stage;
    DiagnosticOutcome outcome = DiagnosticOutcome::Success;
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    // Caller-supplied phase name so Core gains no dependency on the module
    // that owns the FramePhase vocabulary; empty when the event is not
    // attributed to a specific frame phase.
    const char* phaseName = "";
    std::uint64_t worldGeneration = 0;
    std::string message;
    // True when a game authored this event rather than the engine. A game
    // owns state the engine host cannot observe -- an entity identity belongs
    // to the game that created it -- so its events are reported separately
    // instead of being mistaken for engine lifecycle stages.
    bool gameAuthored = false;
};

class DiagnosticRecorder final {
public:
    void Record(const char* stage, DiagnosticOutcome outcome = DiagnosticOutcome::Success,
                std::uint64_t sessionGeneration = 0, std::uint64_t surfaceGeneration = 0,
                const char* message = nullptr, const char* phaseName = "",
                std::uint64_t worldGeneration = 0, bool gameAuthored = false);
    void Clear() noexcept;
    [[nodiscard]] const std::vector<RuntimeDiagnostic>& Events() const noexcept { return events_; }

private:
    std::uint64_t nextSequence_ = 1;
    std::vector<RuntimeDiagnostic> events_;
};
#endif

} // namespace JetEngine::Core
