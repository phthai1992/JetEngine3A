#include "FilamentResourceManager.h"

namespace JetEngine::FilamentBackend::Private {

FilamentResourceManager::FilamentResourceManager(FilamentDevice& device) noexcept
    : device_(device), uploadScheduler_(device_, budget_),
      fenceRetirer_(device_, budget_, uploadScheduler_),
      meshPool_(device_, budget_, uploadScheduler_, fenceRetirer_),
      texMatPool_(device_, budget_, uploadScheduler_, fenceRetirer_),
      envPool_(device_, budget_, uploadScheduler_, fenceRetirer_) {
    uploadScheduler_.SetCallbacks(
        [this]() noexcept { return fenceRetirer_.CompletedSerial(); },
        [this](UploadTargetKind kind, std::uint32_t index, std::uint32_t generation) noexcept {
            switch (kind) {
            case UploadTargetKind::Mesh:
                return meshPool_.MarkResident(index, generation);
            case UploadTargetKind::Texture2D:
                return texMatPool_.MarkTextureResident(index, generation);
            case UploadTargetKind::Environment:
                return envPool_.MarkResident(index, generation);
            }
            return false;
        });
    fenceRetirer_.SetHasLiveInstancesCallback([this](const void* materialPtr) noexcept {
        return texMatPool_.HasLiveInstancesForMaterial(materialPtr);
    });
}

FilamentResourceManager::~FilamentResourceManager() {
    DrainAllRetired();
}

RenderBackend::RenderCapabilities FilamentResourceManager::Capabilities() const noexcept {
    RenderBackend::RenderCapabilities cap{};
    if (!device_.Engine() || device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return cap;
    }
    cap.indexedDraws = true;
    cap.texturesRGBA8 = true;
    cap.samplers = true;
    cap.materialTemplates = true;
    cap.trackedUploads = true;
    cap.maxTextureDimension = 4096;
    cap.maxUploadBytes = budget_.MaxGpuBytes();
    return cap;
}

Core::RuntimeResult
FilamentResourceManager::CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                         RenderBackend::MeshHandle& outMesh,
                                         RenderBackend::UploadTicket& outTicket) {
    return meshPool_.CreateMeshAsync(desc, outMesh, outTicket);
}

void FilamentResourceManager::DestroyMesh(RenderBackend::MeshHandle mesh) noexcept {
    meshPool_.DestroyMesh(mesh);
}

Core::RuntimeResult
FilamentResourceManager::CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                              RenderBackend::TextureHandle& outTexture,
                                              RenderBackend::UploadTicket& outTicket) {
    return texMatPool_.CreateTexture2DAsync(desc, outTexture, outTicket);
}

void FilamentResourceManager::DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept {
    texMatPool_.DestroyTexture2D(texture);
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialTemplate(
    const RenderBackend::ShaderPackageDesc& package,
    RenderBackend::MaterialTemplateHandle& outTemplate) {
    if (package.backendTag != RenderBackend::kShaderBackendFilament) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported, "FilamentResourceManager",
                                             "Filament backend only supports FILA shader packages");
    }
    return texMatPool_.CreateMaterialTemplate(package.bytes, package.byteSize, outTemplate);
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialTemplate(
    const std::uint8_t* legacyBytes, std::size_t byteSize,
    RenderBackend::MaterialTemplateHandle& outTemplate) {
    return CreateMaterialTemplate(RenderBackend::ShaderPackageDesc{RenderBackend::kShaderBackendFilament, legacyBytes, byteSize}, outTemplate);
}

void FilamentResourceManager::DestroyMaterialTemplate(
    RenderBackend::MaterialTemplateHandle matTemplate) noexcept {
    texMatPool_.DestroyMaterialTemplate(matTemplate);
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialInstance(
    RenderBackend::MaterialTemplateHandle matTemplate,
    const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
    RenderBackend::MaterialInstanceHandle& outInstance) {
    return texMatPool_.CreateMaterialInstance(
        matTemplate, params, paramCount, RenderBackend::MaterialInstanceOptions{}, outInstance);
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialInstance(
    RenderBackend::MaterialTemplateHandle matTemplate,
    const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
    const RenderBackend::MaterialInstanceOptions& options,
    RenderBackend::MaterialInstanceHandle& outInstance) {
    return texMatPool_.CreateMaterialInstance(matTemplate, params, paramCount, options,
                                              outInstance);
}

void FilamentResourceManager::DestroyMaterialInstance(
    RenderBackend::MaterialInstanceHandle instance) noexcept {
    texMatPool_.DestroyMaterialInstance(instance);
}

Core::RuntimeResult FilamentResourceManager::CreateEnvironmentAsync(
    const RenderBackend::EnvironmentUploadDesc& desc,
    RenderBackend::EnvironmentHandle& outEnvironment, RenderBackend::UploadTicket& outTicket) {
    return envPool_.CreateEnvironmentAsync(desc, outEnvironment, outTicket);
}

void FilamentResourceManager::DestroyEnvironment(
    RenderBackend::EnvironmentHandle environment) noexcept {
    envPool_.DestroyEnvironment(environment);
}

bool FilamentResourceManager::ResolveMesh(RenderBackend::MeshHandle handle,
                                          ResolvedMeshRecord& outRecord) const noexcept {
    return meshPool_.ResolveMesh(handle, outRecord);
}

filament::MaterialInstance* FilamentResourceManager::ResolveMaterialInstance(
    RenderBackend::MaterialInstanceHandle handle) const noexcept {
    return texMatPool_.ResolveMaterialInstance(handle);
}

bool FilamentResourceManager::ResolveEnvironment(
    RenderBackend::EnvironmentHandle handle, ResolvedEnvironmentRecord& outRecord) const noexcept {
    return envPool_.ResolveEnvironment(handle, outRecord);
}

void FilamentResourceManager::TrackSubmissionFence(std::uint64_t submissionSerial,
                                                   filament::Fence* fence) {
    fenceRetirer_.TrackSubmissionFence(submissionSerial, fence);
}

void FilamentResourceManager::PollFences() noexcept {
    fenceRetirer_.PollFences();
}

void FilamentResourceManager::DrainAllRetired() noexcept {
    fenceRetirer_.DrainAllRetired();
}

void FilamentResourceManager::DestroyAllForShutdown() noexcept {
    filament::Engine* engine = device_.Engine();
    // Exact teardown order:
    // 1. Live MaterialInstances first (clears HasLiveInstancesForMaterial for retired templates).
    // 2. Drain retired GPU resources while live MaterialTemplates/Textures still exist so retired
    //    MaterialInstances / IndirectLights / Skyboxes are never destroyed after their parents.
    // 3. Remaining live environments -> meshes -> textures -> templates -> fallbacks.
    texMatPool_.DestroyInstancesForShutdown(engine);
    fenceRetirer_.DrainAllRetired();
    envPool_.DestroyAllForShutdown(engine);
    meshPool_.DestroyAllForShutdown(engine);
    texMatPool_.DestroyTexturesTemplatesFallbacksForShutdown(engine);
    uploadScheduler_.ClearAllForShutdown();
    budget_.ResetAllCounters();
}

void FilamentResourceManager::FillResourceStats(
    RenderBackend::RenderResourceStats& outStats) const noexcept {
    outStats = {};
    budget_.FillStats(outStats);
    outStats.submittedSerial = fenceRetirer_.SubmittedSerial();
    outStats.completedSerial = fenceRetirer_.CompletedSerial();
    outStats.pendingUploads = uploadScheduler_.PendingTicketCount();
}

void FilamentResourceManager::SetBudgetLimits(std::uint64_t maxGpuBytes,
                                              std::uint64_t maxRetiringBytes,
                                              std::uint64_t maxPerFrameUploadBytes) noexcept {
    budget_.SetBudgetLimits(maxGpuBytes, maxRetiringBytes, maxPerFrameUploadBytes);
}

void FilamentResourceManager::SetInvalidationCallbacks(
    std::function<void(RenderBackend::MeshHandle)> onDestroyMesh,
    std::function<void(RenderBackend::MaterialInstanceHandle)> onDestroyMaterialInstance,
    std::function<void(RenderBackend::EnvironmentHandle)> onDestroyEnvironment) {
    meshPool_.SetOnDestroyCallback(std::move(onDestroyMesh));
    texMatPool_.SetOnDestroyMaterialInstanceCallback(std::move(onDestroyMaterialInstance));
    envPool_.SetOnDestroyCallback(std::move(onDestroyEnvironment));
}

} // namespace JetEngine::FilamentBackend::Private
