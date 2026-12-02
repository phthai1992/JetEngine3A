#include "FilamentEnvironmentPool.h"

#include <algorithm>
#include <cstring>

namespace JetEngine::FilamentBackend::Private {

Core::RuntimeResult FilamentEnvironmentPool::CreateEnvironmentAsync(
    const RenderBackend::EnvironmentUploadDesc& desc,
    RenderBackend::EnvironmentHandle& outEnvironment, RenderBackend::UploadTicket& outTicket) {
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Device is lost.");
    }
    filament::Engine* engine = device_.Engine();
    if (!engine) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Device is not initialized.");
    }
    if (!desc.IsValid() || desc.format != RenderBackend::CubemapPixelFormat::R11G11B10F) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "EnvironmentUploadDesc failed validation.");
    }
    if (scheduler_.ActivePendingUploadCount() >= FilamentUploadScheduler::kMaxPendingUploads) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Pending upload queue capacity reached.");
    }
    const std::uint64_t maxFrameBytes = budget_.MaxPerFrameUploadBytes();
    if (maxFrameBytes == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Per-frame upload budget is zero.");
    }

    std::uint64_t totalBytes = 0;
    for (std::uint32_t mip = 0; mip < desc.iblMipCount; ++mip) {
        const std::uint32_t dim = std::max<std::uint32_t>(1u, desc.iblSize >> mip);
        const std::uint64_t faceTightRow = std::uint64_t(dim) * 4ULL;
        const std::uint64_t faceBytes = faceTightRow * dim;
        if (faceBytes > maxFrameBytes) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.FrameUploadBudget",
                                                 "IBL cubemap face exceeds per-frame upload cap.");
        }
        for (std::uint32_t face = 0; face < 6u; ++face) {
            const auto& f = desc.iblFaceMips[mip * 6u + face];
            const std::uint32_t srcRow =
                f.rowBytes == 0 ? static_cast<std::uint32_t>(faceTightRow) : f.rowBytes;
            if (!f.data || srcRow < faceTightRow || f.byteSize < std::uint64_t(srcRow) * dim) {
                return RenderBackend::BackendFailure(
                    Core::RuntimeResultCode::DataInvalid,
                    "FilamentResourceManager.CreateEnvironmentAsync",
                    "IBL face mip buffer is smaller than required.");
            }
        }
        totalBytes += faceBytes * 6ULL;
    }

    const std::uint64_t skyTightRow = std::uint64_t(desc.skyboxSize) * 4ULL;
    const std::uint64_t skyFaceBytes = skyTightRow * desc.skyboxSize;
    if (skyFaceBytes > maxFrameBytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Skybox cubemap face exceeds per-frame upload cap.");
    }
    for (std::uint32_t face = 0; face < 6u; ++face) {
        const auto& f = desc.skyboxFaces[face];
        const std::uint32_t srcRow =
            f.rowBytes == 0 ? static_cast<std::uint32_t>(skyTightRow) : f.rowBytes;
        if (!f.data || srcRow < skyTightRow ||
            f.byteSize < std::uint64_t(srcRow) * desc.skyboxSize) {
            return RenderBackend::BackendFailure(
                Core::RuntimeResultCode::DataInvalid,
                "FilamentResourceManager.CreateEnvironmentAsync",
                "Skybox face buffer is smaller than required.");
        }
    }
    totalBytes += skyFaceBytes * 6ULL;

    retirer_.PollFences();
    if (const auto budget = budget_.TryReserve(totalBytes, false); !budget) {
        return budget;
    }

    std::uint32_t slotIndex = kMaxEnvironments;
    for (std::uint32_t i = 0; i < kMaxEnvironments; ++i) {
        if (!environments_[i].active) {
            slotIndex = i;
            break;
        }
    }
    if (slotIndex == kMaxEnvironments) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Environment slot pool exhausted.");
    }

    filament::Texture* iblTex =
        filament::Texture::Builder()
            .width(desc.iblSize)
            .height(desc.iblSize)
            .levels(static_cast<std::uint8_t>(desc.iblMipCount))
            .sampler(filament::Texture::Sampler::SAMPLER_CUBEMAP)
            .format(filament::Texture::InternalFormat::R11F_G11F_B10F)
            .build(*engine);
    filament::Texture* skyTex =
        filament::Texture::Builder()
            .width(desc.skyboxSize)
            .height(desc.skyboxSize)
            .levels(1)
            .sampler(filament::Texture::Sampler::SAMPLER_CUBEMAP)
            .format(filament::Texture::InternalFormat::R11F_G11F_B10F)
            .build(*engine);

    filament::math::float3 sh3[9]{};
    for (std::size_t i = 0; i < 9; ++i) {
        sh3[i] = filament::math::float3{desc.sh3Irradiance[i].x, desc.sh3Irradiance[i].y,
                                        desc.sh3Irradiance[i].z};
    }

    filament::IndirectLight* indirectLight = nullptr;
    filament::Skybox* skybox = nullptr;
    if (iblTex && skyTex) {
        indirectLight = filament::IndirectLight::Builder()
                            .reflections(iblTex)
                            .irradiance(3, sh3)
                            .intensity(desc.defaultIntensityLux)
                            .build(*engine);
        skybox = filament::Skybox::Builder()
                     .environment(skyTex)
                     .intensity(desc.defaultIntensityLux)
                     .build(*engine);
    }

    auto destroyPartials = [&]() noexcept {
        if (indirectLight)
            engine->destroy(indirectLight);
        if (skybox)
            engine->destroy(skybox);
        if (iblTex)
            engine->destroy(iblTex);
        if (skyTex)
            engine->destroy(skyTex);
    };

    if (!iblTex || !skyTex || !indirectLight || !skybox) {
        destroyPartials();
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Failed to create Filament environment objects.");
    }

    std::deque<UploadStep> steps;
    std::uint64_t totalCpuBytes = 0;
    std::shared_ptr<UploadCallbackState> cb;
    try {
        scheduler_.ReserveTicketCapacity();
        cb = std::make_shared<UploadCallbackState>();
        cb->remainingBuffers.store(0, std::memory_order_release);
        cb->cpuBytes = 0;
        auto copyFace = [&](filament::Texture* tex, std::uint32_t mip, std::uint32_t face,
                            std::uint32_t dim, const RenderBackend::CubemapFaceMipData& src) {
            const std::size_t tightRow = std::size_t(dim) * 4u;
            const std::size_t faceBytes = tightRow * dim;
            const std::size_t srcRow = src.rowBytes == 0 ? tightRow : src.rowBytes;
            auto copy = std::make_unique<std::uint8_t[]>(faceBytes);
            const auto* srcBytes = static_cast<const std::uint8_t*>(src.data);
            for (std::uint32_t row = 0; row < dim; ++row) {
                std::memcpy(copy.get() + row * tightRow, srcBytes + row * srcRow, tightRow);
            }
            UploadStep step{};
            step.kind = UploadStepKind::CubemapFaceMip;
            step.texture = tex;
            step.level = mip;
            step.face = face;
            step.width = dim;
            step.height = dim;
            step.byteSize = faceBytes;
            step.pixels = std::move(copy);
            steps.push_back(std::move(step));
            totalCpuBytes += faceBytes;
        };

        for (std::uint32_t mip = 0; mip < desc.iblMipCount; ++mip) {
            const std::uint32_t dim = std::max<std::uint32_t>(1u, desc.iblSize >> mip);
            for (std::uint32_t face = 0; face < 6u; ++face) {
                copyFace(iblTex, mip, face, dim, desc.iblFaceMips[mip * 6u + face]);
            }
        }
        for (std::uint32_t face = 0; face < 6u; ++face) {
            copyFace(skyTex, 0, face, desc.skyboxSize, desc.skyboxFaces[face]);
        }
    } catch (...) {
        destroyPartials();
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Out of memory staging environment cubemap upload.");
    }

    const std::uint32_t generation = budget_.NextGeneration();
    auto& slot = environments_[slotIndex];
    slot = {};
    slot.active = true;
    slot.generation = generation;
    slot.iblTexture = iblTex;
    slot.skyboxTexture = skyTex;
    slot.indirectLight = indirectLight;
    slot.skybox = skybox;
    slot.defaultIntensityLux = desc.defaultIntensityLux;
    slot.gpuBytes = totalBytes;
    slot.resident = false;

    UploadTicketSlot ticketSlot{};
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.pendingCpuBytes = totalCpuBytes;
    ticketSlot.targetKind = UploadTargetKind::Environment;
    ticketSlot.resourceIndex = slotIndex;
    ticketSlot.resourceGeneration = generation;
    ticketSlot.callbackState = std::move(cb);
    ticketSlot.pendingSteps = std::move(steps);
    outTicket = scheduler_.EnqueueTicket(std::move(ticketSlot));

    budget_.AccountUploadStarted(totalBytes, totalCpuBytes, 0);
    scheduler_.PumpPendingUploads();

    outEnvironment = RenderBackend::EnvironmentHandle{slotIndex, generation, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentEnvironmentPool::DestroyEnvironment(
    RenderBackend::EnvironmentHandle environment) noexcept {
    if (!environment.IsValid() || environment.DeviceEpoch() != device_.DeviceEpoch() ||
        environment.Index() >= kMaxEnvironments) {
        return;
    }
    auto& slot = environments_[environment.Index()];
    if (!slot.active || slot.generation != environment.Generation()) {
        return;
    }
    if (onDestroyEnvironment_) {
        onDestroyEnvironment_(environment);
    }

    budget_.AccountResourceRetired(slot.gpuBytes, slot.resident);

    auto pendingCb = scheduler_.FindOrCancelForDestroy(
        UploadTargetKind::Environment, environment.Index(), environment.Generation(), true);

    if (slot.indirectLight) {
        retirer_.EnqueueRetired({RetiredKind::IndirectLight, slot.indirectLight,
                                 retirer_.SubmittedSerial(), 0, {}, nullptr});
    }
    if (slot.skybox) {
        retirer_.EnqueueRetired(
            {RetiredKind::Skybox, slot.skybox, retirer_.SubmittedSerial(), 0, {}, nullptr});
    }
    if (slot.iblTexture) {
        retirer_.EnqueueRetired({RetiredKind::Texture, slot.iblTexture, retirer_.SubmittedSerial(),
                                 slot.gpuBytes, pendingCb, nullptr});
    }
    if (slot.skyboxTexture) {
        retirer_.EnqueueRetired({RetiredKind::Texture, slot.skyboxTexture,
                                 retirer_.SubmittedSerial(), 0, pendingCb, nullptr});
    }

    slot = {};
    retirer_.PollFences();
}

bool FilamentEnvironmentPool::ResolveEnvironment(
    RenderBackend::EnvironmentHandle handle, ResolvedEnvironmentRecord& outRecord) const noexcept {
    if (!handle.IsValid() || handle.DeviceEpoch() != device_.DeviceEpoch() ||
        handle.Index() >= kMaxEnvironments) {
        return false;
    }
    const auto& slot = environments_[handle.Index()];
    if (!slot.active || slot.generation != handle.Generation()) {
        return false;
    }
    outRecord.indirectLight = slot.indirectLight;
    outRecord.skybox = slot.skybox;
    outRecord.defaultIntensityLux = slot.defaultIntensityLux;
    outRecord.resident = slot.resident;
    return true;
}

bool FilamentEnvironmentPool::MarkResident(std::uint32_t index, std::uint32_t generation) noexcept {
    if (index >= kMaxEnvironments || !environments_[index].active ||
        environments_[index].generation != generation) {
        return false;
    }
    environments_[index].resident = true;
    return true;
}

void FilamentEnvironmentPool::DestroyAllForShutdown(filament::Engine* engine) noexcept {
    for (auto& slot : environments_) {
        if (engine && slot.active) {
            if (slot.indirectLight)
                engine->destroy(slot.indirectLight);
            if (slot.skybox)
                engine->destroy(slot.skybox);
            if (slot.iblTexture)
                engine->destroy(slot.iblTexture);
            if (slot.skyboxTexture)
                engine->destroy(slot.skyboxTexture);
        }
        slot = {};
    }
}

} // namespace JetEngine::FilamentBackend::Private
