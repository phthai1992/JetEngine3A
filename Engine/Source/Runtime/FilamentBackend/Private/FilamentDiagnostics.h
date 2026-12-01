#pragma once

#include "FilamentDevice.h"
#include "FilamentResourceManager.h"
#include "IRenderDiagnostics.h"

#include <cstdint>
#include <string>

namespace JetEngine::FilamentBackend::Private {

class FilamentDiagnostics final : public RenderBackend::IRenderDiagnostics {
public:
    FilamentDiagnostics(FilamentDevice& device, FilamentResourceManager& resources) noexcept;
    ~FilamentDiagnostics() override = default;

    FilamentDiagnostics(const FilamentDiagnostics&) = delete;
    FilamentDiagnostics& operator=(const FilamentDiagnostics&) = delete;

    // IRenderDiagnostics
    Core::RuntimeResult
    QueryResourceStats(RenderBackend::RenderResourceStats& outStats) const override;
    Core::RuntimeResult RequestScreenshot(const char* captureName) override;
    Core::RuntimeResult ValidateResourceLifetime() override;
    Core::RuntimeResult ValidateUploads() override;

    // Executed from FilamentSceneSync between renderer->render(view) and
    // renderer->endFrame() when a screenshot capture is pending.
    bool ExecutePendingCapture(std::uint32_t width, std::uint32_t height);
    void ClearPendingCapture() noexcept {
        pendingCaptureName_.clear();
    }

private:
    FilamentDevice& device_;
    FilamentResourceManager& resources_;
    std::string pendingCaptureName_;
};

} // namespace JetEngine::FilamentBackend::Private
