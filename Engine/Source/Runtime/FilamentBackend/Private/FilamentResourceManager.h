#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "FilamentEnvironmentPool.h"
#include "FilamentFenceRetirer.h"
#include "FilamentMeshPool.h"
#include "FilamentTextureMaterialPool.h"
#include "FilamentUploadScheduler.h"
#include "IRenderResourceService.h"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace JetEngine::FilamentBackend::Private {

class FilamentResourceManager final : public RenderBackend::IRenderResourceService {
public:
    explicit FilamentResourceManager(FilamentDevice& device) noexcept;
    ~FilamentResourceManager() override;

    FilamentResourceManager(const FilamentResourceManager&) = delete;
    FilamentResourceManager& operator=(const FilamentResourceManager&) = delete;

    // IRenderResourceService
    [[nodiscard]] std::uint64_t DeviceEpoch() const noexcept override {
        return device_.DeviceEpoch();
    }
    [[nodiscard]] RenderBackend::RenderCapabilities Capabilities() const noexcept override;

    Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                        RenderBackend::MeshHandle& outMesh,
                                        RenderBackend::UploadTicket& outTicket) override;
    void DestroyMesh(RenderBackend::MeshHandle mesh) noexcept override;

    Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                             RenderBackend::TextureHandle& outTexture,
                                             RenderBackend::UploadTicket& outTicket) override;
    void DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept override;

    using RenderBackend::IRenderResourceService::CreateMaterialTemplate;

    Core::RuntimeResult
    CreateMaterialTemplate(const RenderBackend::ShaderPackageDesc& package,
                           RenderBackend::MaterialTemplateHandle& outTemplate) override;
    Core::RuntimeResult
    CreateMaterialTemplate(const std::uint8_t* legacyBytes, std::size_t byteSize,
                           RenderBackend::MaterialTemplateHandle& outTemplate) override;
    void
    DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle matTemplate) noexcept override;

    Core::RuntimeResult
    CreateMaterialInstance(RenderBackend::MaterialTemplateHandle matTemplate,
                           const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
                           RenderBackend::MaterialInstanceHandle& outInstance) override;
    Core::RuntimeResult
    CreateMaterialInstance(RenderBackend::MaterialTemplateHandle matTemplate,
                           const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
                           const RenderBackend::MaterialInstanceOptions& options,
                           RenderBackend::MaterialInstanceHandle& outInstance) override;
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle instance) noexcept override;

    Core::RuntimeResult CreateEnvironmentAsync(const RenderBackend::EnvironmentUploadDesc& desc,
                                               RenderBackend::EnvironmentHandle& outEnvironment,
                                               RenderBackend::UploadTicket& outTicket) override;
    void DestroyEnvironment(RenderBackend::EnvironmentHandle environment) noexcept override;

    // Upload service slice (exposed as IRenderBackend::Uploads())
    [[nodiscard]] FilamentUploadScheduler& Uploads() noexcept {
        return uploadScheduler_;
    }
    [[nodiscard]] const FilamentUploadScheduler& Uploads() const noexcept {
        return uploadScheduler_;
    }

    // Internal hooks for FilamentSceneSync, FilamentDevice, FilamentDiagnostics.
    [[nodiscard]] bool ResolveMesh(RenderBackend::MeshHandle handle,
                                   ResolvedMeshRecord& outRecord) const noexcept;
    [[nodiscard]] filament::MaterialInstance*
    ResolveMaterialInstance(RenderBackend::MaterialInstanceHandle handle) const noexcept;
    [[nodiscard]] bool ResolveEnvironment(RenderBackend::EnvironmentHandle handle,
                                          ResolvedEnvironmentRecord& outRecord) const noexcept;

    void BeginFrameBudget() noexcept {
        uploadScheduler_.BeginFrameBudget();
    }
    void TrackSubmissionFence(std::uint64_t submissionSerial, filament::Fence* fence);
    void PollFences() noexcept;
    void DrainAllRetired() noexcept;
    void DestroyAllForShutdown() noexcept;

    void FillResourceStats(RenderBackend::RenderResourceStats& outStats) const noexcept;
    void SetBudgetLimits(std::uint64_t maxGpuBytes, std::uint64_t maxRetiringBytes,
                         std::uint64_t maxPerFrameUploadBytes) noexcept;
    void SetInvalidationCallbacks(
        std::function<void(RenderBackend::MeshHandle)> onDestroyMesh,
        std::function<void(RenderBackend::MaterialInstanceHandle)> onDestroyMaterialInstance,
        std::function<void(RenderBackend::EnvironmentHandle)> onDestroyEnvironment = {});

private:
    FilamentDevice& device_;
    FilamentBudgetGuard budget_;
    FilamentUploadScheduler uploadScheduler_;
    FilamentFenceRetirer fenceRetirer_;
    FilamentMeshPool meshPool_;
    FilamentTextureMaterialPool texMatPool_;
    FilamentEnvironmentPool envPool_;
};

} // namespace JetEngine::FilamentBackend::Private
