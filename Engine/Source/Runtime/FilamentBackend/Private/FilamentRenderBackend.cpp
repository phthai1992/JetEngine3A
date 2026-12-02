#include "FilamentRenderBackend.h"

#include "FilamentDevice.h"
#include "FilamentDiagnostics.h"
#include "FilamentResourceManager.h"
#include "FilamentSceneSync.h"

namespace JetEngine::FilamentBackend {
namespace {

class FilamentRenderBackendImpl final : public RenderBackend::IRenderBackend {
public:
    FilamentRenderBackendImpl(std::uint64_t deviceEpoch, bool headlessNoop)
        : device_(deviceEpoch, headlessNoop), resources_(device_), sceneSync_(device_, resources_),
          diagnostics_(device_, resources_) {
        device_.SetDrainCallbacks([this]() { resources_.DrainAllRetired(); },
                                  [this]() {
                                      diagnostics_.ClearPendingCapture();
                                      sceneSync_.ClearAllEntities();
                                      resources_.DestroyAllForShutdown();
                                  });
        resources_.SetInvalidationCallbacks(
            [this](RenderBackend::MeshHandle h) { sceneSync_.InvalidateMesh(h); },
            [this](RenderBackend::MaterialInstanceHandle h) {
                sceneSync_.InvalidateMaterialInstance(h);
            },
            [this](RenderBackend::EnvironmentHandle h) { sceneSync_.InvalidateEnvironment(h); });
        sceneSync_.SetPostRenderHook([this](std::uint32_t w, std::uint32_t h) {
            return diagnostics_.ExecutePendingCapture(w, h);
        });
    }

    ~FilamentRenderBackendImpl() override {
        device_.Shutdown();
    }

    RenderBackend::IRenderDevice& Device() noexcept override {
        return device_;
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return device_;
    }

    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return resources_;
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return resources_;
    }

    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return resources_.Uploads();
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return resources_.Uploads();
    }

    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return sceneSync_;
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return sceneSync_;
    }

    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return diagnostics_;
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return diagnostics_;
    }

private:
    Private::FilamentDevice device_;
    Private::FilamentResourceManager resources_;
    Private::FilamentSceneSync sceneSync_;
    Private::FilamentDiagnostics diagnostics_;
};

} // namespace

std::unique_ptr<RenderBackend::IRenderBackend>
CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop) {
    return std::make_unique<FilamentRenderBackendImpl>(deviceEpoch, headlessNoop);
}

} // namespace JetEngine::FilamentBackend
