#pragma once

#include "RenderBackendTypes.h"
#include "RuntimeResult.h"

namespace JetEngine::RenderBackend {

// Narrow ISP interface for resource telemetry, automation captures, and
// backend resource-lifetime/upload diagnostic probes.
class IRenderDiagnostics {
public:
    virtual ~IRenderDiagnostics() = default;

    virtual Core::RuntimeResult QueryResourceStats(RenderResourceStats& outStats) const = 0;

    // Requests an automation screenshot capture. Returns Unsupported when
    // automation capture is disabled or unavailable on the active backend.
    virtual Core::RuntimeResult RequestScreenshot(const char* captureName) = 0;

    // Diagnostic probes validating deferred fence retirement and upload budget
    // invariants without exposing backend-specific free functions.
    virtual Core::RuntimeResult ValidateResourceLifetime() = 0;
    virtual Core::RuntimeResult ValidateUploads() = 0;

protected:
    IRenderDiagnostics() = default;
    IRenderDiagnostics(const IRenderDiagnostics&) = default;
    IRenderDiagnostics& operator=(const IRenderDiagnostics&) = default;
};

} // namespace JetEngine::RenderBackend
