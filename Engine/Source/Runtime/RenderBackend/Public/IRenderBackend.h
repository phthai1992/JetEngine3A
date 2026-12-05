#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0009, 0031, 0034

#include "IRenderDevice.h"
#include "IRenderDiagnostics.h"
#include "IRenderResourceService.h"
#include "IRenderUploadService.h"
#include "ISceneSubmitter.h"

namespace JetEngine::RenderBackend {

// Composite facade owned by Launcher or test fixtures via std::unique_ptr and
// injected by reference into EngineRuntime and SceneRenderer. Consumers bind
// strictly to the narrow ISP slice they use.
class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;

    [[nodiscard]] virtual IRenderDevice& Device() noexcept = 0;
    [[nodiscard]] virtual const IRenderDevice& Device() const noexcept = 0;

    [[nodiscard]] virtual IRenderResourceService& Resources() noexcept = 0;
    [[nodiscard]] virtual const IRenderResourceService& Resources() const noexcept = 0;

    [[nodiscard]] virtual IRenderUploadService& Uploads() noexcept = 0;
    [[nodiscard]] virtual const IRenderUploadService& Uploads() const noexcept = 0;

    [[nodiscard]] virtual ISceneSubmitter& Submitter() noexcept = 0;
    [[nodiscard]] virtual const ISceneSubmitter& Submitter() const noexcept = 0;

    [[nodiscard]] virtual IRenderDiagnostics& Diagnostics() noexcept = 0;
    [[nodiscard]] virtual const IRenderDiagnostics& Diagnostics() const noexcept = 0;

protected:
    IRenderBackend() = default;
    IRenderBackend(const IRenderBackend&) = default;
    IRenderBackend& operator=(const IRenderBackend&) = default;
};

} // namespace JetEngine::RenderBackend
