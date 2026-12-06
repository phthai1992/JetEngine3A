#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include "RenderHandle.h"
#include "RenderSurfaceTypes.h"
#include "RenderResourceTypes.h"
#include "RenderMaterialTypes.h"
#include "RenderSubmissionTypes.h"

#include "RuntimeResult.h"

namespace JetEngine::RenderBackend {

enum class DeviceHealth : std::uint8_t {
    Unknown,
    Ready,
    Lost,
    Failed,
};

inline Core::RuntimeResult
BackendFailure(Core::RuntimeResultCode code, const char* stage,
               const char* message = "Render backend operation rejected.") {
    return Core::RuntimeResult::Failure(code, stage, message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

} // namespace JetEngine::RenderBackend
