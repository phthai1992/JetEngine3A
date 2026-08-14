#include "RuntimeDiagnostic.h"

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <utility>

namespace JetEngine::Core {

void DiagnosticRecorder::Record(const char* stage, DiagnosticOutcome outcome,
                                std::uint64_t sessionGeneration, std::uint64_t surfaceGeneration,
                                const char* message, const char* phaseName,
                                std::uint64_t worldGeneration, bool gameAuthored) {
    events_.push_back(RuntimeDiagnostic{nextSequence_++, stage ? stage : "Unknown", outcome,
                                        sessionGeneration, surfaceGeneration,
                                        phaseName ? phaseName : "", worldGeneration,
                                        message ? message : "", gameAuthored});
}

void DiagnosticRecorder::Clear() noexcept {
    events_.clear();
    nextSequence_ = 1;
}

} // namespace JetEngine::Core
#endif
