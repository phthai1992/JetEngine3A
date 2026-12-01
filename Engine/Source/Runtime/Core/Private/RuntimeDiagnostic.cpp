#include "RuntimeDiagnostic.h"
#include <algorithm>
#include <cstring>
#include <limits>
namespace JetEngine::Core {
namespace {
void Increment(std::uint64_t& value) noexcept {
    if (value != UINT64_MAX)
        ++value;
}

}
void DiagnosticRecorder::Record(const char* stage, DiagnosticOutcome outcome,
                                std::uint64_t sessionGeneration, std::uint64_t surfaceGeneration,
                                const char* message, const char* phaseName,
                                std::uint64_t worldGeneration, bool gameAuthored,
                                DiagnosticRetentionClass retentionClass) {
    Increment(recordRevision_);
    if (nextSequence_ == UINT64_MAX) {
        Increment(retention_.criticalDropped);
        return;
    }
    // Producers classify domain lifecycle events; Core knows no World/GPU vocabulary.
    const bool critical =
        outcome == DiagnosticOutcome::Failure ||
        retentionClass == DiagnosticRetentionClass::Critical ||
        (retentionClass == DiagnosticRetentionClass::Automatic && (!phaseName || !*phaseName));
    if (!BuildConfig::RuntimeDiagnostics && !critical && frame_ % 120 != 0)
        return;
    if (critical && criticalCount_ == 1024) {
        Increment(retention_.criticalDropped);
        return;
    }
    if (!critical && ordinaryCount_ == 4096) {
        const auto oldest = std::find_if(events_.begin(), events_.end(),
                                         [](const auto& event) { return !event.critical; });
        events_.erase(oldest);
        --ordinaryCount_;
        Increment(retention_.ordinaryDropped);
    }
    RuntimeDiagnostic event;
    event.sequence = nextSequence_;
    Increment(nextSequence_);
    if (event.stage.Assign(stage ? stage : "Unknown")) {
        Increment(retention_.truncated);
        if (critical)
            Increment(retention_.criticalTruncated);
    }
    if (event.message.Assign(message)) {
        Increment(retention_.truncated);
        if (critical)
            Increment(retention_.criticalTruncated);
    }
    if (event.phaseName.Assign(phaseName)) {
        Increment(retention_.truncated);
        if (critical)
            Increment(retention_.criticalTruncated);
    }
    event.outcome = outcome;
    event.sessionGeneration = sessionGeneration;
    event.surfaceGeneration = surfaceGeneration;
    event.worldGeneration = worldGeneration;
    event.gameAuthored = gameAuthored;
    event.critical = critical;
    events_.push_back(std::move(event));
    if (critical) {
        ++criticalCount_;
        Increment(retention_.criticalAccepted);
    } else {
        ++ordinaryCount_;
        Increment(retention_.ordinaryAccepted);
    }
}
bool DiagnosticRecorder::AcknowledgeExport(std::uint64_t throughSequence) noexcept {
    const auto last = events_.empty() ? 0 : events_.back().sequence;
    if (throughSequence != last || recordRevision_ == UINT64_MAX)
        return false;
    acknowledgedRevision_ = recordRevision_;
    return true;
}
void DiagnosticRecorder::Clear() noexcept {
    if (acknowledgedRevision_ != recordRevision_ || recordRevision_ == UINT64_MAX)
        return;
    events_.clear();
    ordinaryCount_ = criticalCount_ = 0;
    const auto interval = retention_.interval;
    retention_ = {};
    retention_.interval = interval;
    Increment(retention_.interval);
    Increment(recordRevision_);
    acknowledgedRevision_ = 0;
}
static_assert(sizeof(RuntimeDiagnostic) <= 256, "Diagnostic record budget exceeded");
} // namespace JetEngine::Core
