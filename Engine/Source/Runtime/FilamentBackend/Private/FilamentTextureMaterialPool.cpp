#include "FilamentTextureMaterialPool.h"

#include "FilamentMathBridge.h"

#include <backend/PixelBufferDescriptor.h>
#include <filament/TextureSampler.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <utility>

namespace JetEngine::FilamentBackend::Private {
namespace {

filament::Texture* Create1x1Texture(filament::Engine* engine, bool srgb,
                                    const std::array<std::uint8_t, 4>& rgba) noexcept {
    const auto fmt = srgb ? filament::Texture::InternalFormat::SRGB8_A8
                          : filament::Texture::InternalFormat::RGBA8;
    filament::Texture* tex = filament::Texture::Builder()
                                 .width(1)
                                 .height(1)
                                 .levels(1)
                                 .sampler(filament::Texture::Sampler::SAMPLER_2D)
                                 .format(fmt)
                                 .build(*engine);
    if (!tex) {
        return nullptr;
    }
    auto* copy = new (std::nothrow) std::uint8_t[4];
    if (!copy) {
        engine->destroy(tex);
        return nullptr;
    }
    std::memcpy(copy, rgba.data(), 4);
    filament::Texture::PixelBufferDescriptor pbd(
        copy, 4, filament::Texture::Format::RGBA, filament::Texture::Type::UBYTE,
        +[](void* buf, size_t, void*) { delete[] static_cast<std::uint8_t*>(buf); });
    tex->setImage(*engine, 0, std::move(pbd));
    return tex;
}

filament::TextureSampler ToFilamentSampler(const RenderBackend::SamplerDesc& desc) noexcept {
    const auto minFilter = desc.minFilter == RenderBackend::SamplerFilter::Nearest
                               ? filament::TextureSampler::MinFilter::NEAREST
                               : filament::TextureSampler::MinFilter::LINEAR;
    const auto magFilter = desc.magFilter == RenderBackend::SamplerFilter::Nearest
                               ? filament::TextureSampler::MagFilter::NEAREST
                               : filament::TextureSampler::MagFilter::LINEAR;
    const auto wrapU = desc.addressU == RenderBackend::SamplerAddress::Clamp
                           ? filament::TextureSampler::WrapMode::CLAMP_TO_EDGE
                           : filament::TextureSampler::WrapMode::REPEAT;
    const auto wrapV = desc.addressV == RenderBackend::SamplerAddress::Clamp
                           ? filament::TextureSampler::WrapMode::CLAMP_TO_EDGE
                           : filament::TextureSampler::WrapMode::REPEAT;
    return filament::TextureSampler(minFilter, magFilter, wrapU, wrapV,
                                    filament::TextureSampler::WrapMode::CLAMP_TO_EDGE);
}

} // namespace

bool FilamentTextureMaterialPool::EnsureFallbackTextures(filament::Engine* engine) noexcept {
    if (!engine) {
        return false;
    }
    if (!fallbackWhiteSrgb_) {
        fallbackWhiteSrgb_ = Create1x1Texture(engine, true, {255, 255, 255, 255});
    }
    if (!fallbackWhiteLinear_) {
        fallbackWhiteLinear_ = Create1x1Texture(engine, false, {255, 255, 255, 255});
    }
    if (!fallbackFlatNormal_) {
        fallbackFlatNormal_ = Create1x1Texture(engine, false, {128, 128, 255, 255});
    }
    if (!fallbackBlackSrgb_) {
        fallbackBlackSrgb_ = Create1x1Texture(engine, true, {0, 0, 0, 255});
    }
    return fallbackWhiteSrgb_ && fallbackWhiteLinear_ && fallbackFlatNormal_ && fallbackBlackSrgb_;
}

void FilamentTextureMaterialPool::DestroyFallbackTextures(filament::Engine* engine) noexcept {
    if (engine) {
        if (fallbackWhiteSrgb_)
            engine->destroy(fallbackWhiteSrgb_);
        if (fallbackWhiteLinear_)
            engine->destroy(fallbackWhiteLinear_);
        if (fallbackFlatNormal_)
            engine->destroy(fallbackFlatNormal_);
        if (fallbackBlackSrgb_)
            engine->destroy(fallbackBlackSrgb_);
    }
    fallbackWhiteSrgb_ = nullptr;
    fallbackWhiteLinear_ = nullptr;
    fallbackFlatNormal_ = nullptr;
    fallbackBlackSrgb_ = nullptr;
}

Core::RuntimeResult
FilamentTextureMaterialPool::CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                                  RenderBackend::TextureHandle& outTexture,
                                                  RenderBackend::UploadTicket& outTicket) {
    outTexture = {};
    outTicket = {};
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Device is lost.");
    }
    filament::Engine* engine = device_.Engine();
    if (!engine) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Filament engine is not initialized.");
    }
    if (!desc.IsValid()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Invalid Texture2DDesc.");
    }
    if (scheduler_.ActivePendingUploadCount() >= FilamentUploadScheduler::kMaxPendingUploads) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Pending upload queue is full.");
    }
    const std::uint64_t maxFrameBytes = budget_.MaxPerFrameUploadBytes();
    if (maxFrameBytes == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Per-frame GPU upload allowance is zero.");
    }

    std::uint64_t totalBytes = 0;
    for (std::uint32_t m = 0; m < desc.mipCount; ++m) {
        const std::uint32_t mipW = std::max(desc.width >> m, 1u);
        const std::uint32_t mipH = std::max(desc.height >> m, 1u);
        const std::uint64_t tightRowBytes = static_cast<std::uint64_t>(mipW) * 4u;
        if (desc.mips[m].rowBytes < tightRowBytes ||
            desc.mips[m].byteSize < static_cast<std::uint64_t>(desc.mips[m].rowBytes) * mipH) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "FilamentResourceManager.CreateTexture2DAsync",
                                                 "Texture mip rowBytes/byteSize invalid.");
        }
        if (tightRowBytes > maxFrameBytes) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.FrameUploadBudget",
                                                 "Single texture row exceeds per-frame budget.");
        }
        const std::uint64_t mipBytes = tightRowBytes * mipH;
        if (mipBytes > UINT64_MAX - totalBytes) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.CreateTexture2DAsync",
                                                 "Texture upload byte size overflows uint64.");
        }
        totalBytes += mipBytes;
    }
    retirer_.PollFences();
    if (auto budget = budget_.TryReserve(totalBytes, /*checkFrameBudget=*/false); !budget) {
        return budget;
    }

    std::uint32_t slotIdx = kMaxTextures;
    for (std::uint32_t i = 0; i < kMaxTextures; ++i) {
        if (!textures_[i].active) {
            slotIdx = i;
            break;
        }
    }
    if (slotIdx == kMaxTextures) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Texture slot table full.");
    }

    const auto internalFmt = desc.srgb ? filament::Texture::InternalFormat::SRGB8_A8
                                       : filament::Texture::InternalFormat::RGBA8;
    filament::Texture* texture = filament::Texture::Builder()
                                     .width(desc.width)
                                     .height(desc.height)
                                     .levels(static_cast<uint8_t>(desc.mipCount))
                                     .sampler(filament::Texture::Sampler::SAMPLER_2D)
                                     .format(internalFmt)
                                     .build(*engine);
    if (!texture) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Failed to build Filament Texture.");
    }

    std::shared_ptr<UploadCallbackState> cbState;
    std::deque<UploadStep> steps;
    try {
        scheduler_.ReserveTicketCapacity();
        cbState = std::make_shared<UploadCallbackState>();
        cbState->remainingBuffers.store(0, std::memory_order_relaxed);
        cbState->cpuBytes = 0;
        for (std::uint32_t m = 0; m < desc.mipCount; ++m) {
            const std::uint32_t mipW = std::max(desc.width >> m, 1u);
            const std::uint32_t mipH = std::max(desc.height >> m, 1u);
            const std::uint32_t tightRowBytes = mipW * 4u;
            const std::uint32_t srcRowBytes = desc.mips[m].rowBytes;
            const auto* srcBase = static_cast<const std::uint8_t*>(desc.mips[m].data);
            const std::uint32_t rowsPerStep = static_cast<std::uint32_t>(
                std::max<std::uint64_t>(1u, maxFrameBytes / tightRowBytes));

            for (std::uint32_t y = 0; y < mipH; y += rowsPerStep) {
                const std::uint32_t bandH = std::min(rowsPerStep, mipH - y);
                const std::size_t bandBytes = static_cast<std::size_t>(bandH) * tightRowBytes;
                auto buf = std::make_unique<std::uint8_t[]>(bandBytes);
                if (srcRowBytes == tightRowBytes) {
                    std::memcpy(buf.get(), srcBase + static_cast<std::size_t>(y) * srcRowBytes,
                                bandBytes);
                } else {
                    for (std::uint32_t row = 0; row < bandH; ++row) {
                        std::memcpy(buf.get() + static_cast<std::size_t>(row) * tightRowBytes,
                                    srcBase + static_cast<std::size_t>(y + row) * srcRowBytes,
                                    tightRowBytes);
                    }
                }
                UploadStep step{};
                step.kind = UploadStepKind::Texture2DRegion;
                step.texture = texture;
                step.level = m;
                step.xOffset = 0;
                step.yOffset = y;
                step.width = mipW;
                step.height = bandH;
                step.byteSize = bandBytes;
                step.pixels = std::move(buf);
                steps.push_back(std::move(step));
            }
        }
    } catch (...) {
        steps.clear();
        engine->destroy(texture);
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Failed to allocate texture staging buffers.");
    }

    const std::uint32_t gen = budget_.NextGeneration();
    auto& slot = textures_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.texture = texture;
    slot.gpuBytes = totalBytes;
    slot.resident = false;

    UploadTicketSlot ticketSlot{};
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.pendingCpuBytes = totalBytes;
    ticketSlot.targetKind = UploadTargetKind::Texture2D;
    ticketSlot.resourceIndex = slotIdx;
    ticketSlot.resourceGeneration = gen;
    ticketSlot.callbackState = std::move(cbState);
    ticketSlot.pendingSteps = std::move(steps);
    outTicket = scheduler_.EnqueueTicket(std::move(ticketSlot));

    budget_.AccountUploadStarted(totalBytes, totalBytes, 0);
    scheduler_.PumpPendingUploads();

    outTexture = RenderBackend::TextureHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentTextureMaterialPool::DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept {
    if (!texture.IsValid() || texture.DeviceEpoch() != device_.DeviceEpoch() ||
        texture.Index() >= kMaxTextures) {
        return;
    }
    auto& slot = textures_[texture.Index()];
    if (!slot.active || slot.generation != texture.Generation()) {
        return;
    }

    const std::uint64_t bytes = slot.gpuBytes;
    budget_.AccountResourceRetired(bytes, slot.resident);

    auto pendingUpload = scheduler_.FindOrCancelForDestroy(
        UploadTargetKind::Texture2D, texture.Index(), texture.Generation(), true);

    if (slot.texture) {
        retirer_.EnqueueRetired({RetiredKind::Texture, slot.texture, retirer_.SubmittedSerial(),
                                 bytes, std::move(pendingUpload)});
    }

    slot = {};
    retirer_.PollFences();
}

Core::RuntimeResult FilamentTextureMaterialPool::CreateMaterialTemplate(
    const std::uint8_t* filamatBytes, std::size_t byteSize,
    RenderBackend::MaterialTemplateHandle& outTemplate) {
    outTemplate = {};
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateMaterialTemplate",
                                             "Device is lost.");
    }
    filament::Engine* engine = device_.Engine();
    if (!engine) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentResourceManager.CreateMaterialTemplate",
                                             "Filament engine is not initialized.");
    }
    if (!filamatBytes || byteSize < 16 || std::memcmp(filamatBytes, "SREV_TAM", 8) != 0) {
        return RenderBackend::BackendFailure(
            Core::RuntimeResultCode::DataInvalid, "FilamentResourceManager.CreateMaterialTemplate",
            "Material package bytes are invalid or missing .filamat header.");
    }

    retirer_.PollFences();
    if (auto budget = budget_.TryReserveTemplate(byteSize); !budget) {
        return budget;
    }

    std::uint32_t slotIdx = kMaxTemplates;
    for (std::uint32_t i = 0; i < kMaxTemplates; ++i) {
        if (!templates_[i].active) {
            slotIdx = i;
            break;
        }
    }
    if (slotIdx == kMaxTemplates) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMaterialTemplate",
                                             "MaterialTemplate slot table full.");
    }

    filament::Material* material =
        filament::Material::Builder().package(filamatBytes, byteSize).build(*engine);
    if (!material) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                             "FilamentResourceManager.CreateMaterialTemplate",
                                             "Filament rejected .filamat package.");
    }

    const std::uint32_t gen = budget_.NextGeneration();
    auto& slot = templates_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.material = material;
    slot.gpuBytes = byteSize;

    budget_.AccountResidentDirect(byteSize);

    outTemplate = RenderBackend::MaterialTemplateHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentTextureMaterialPool::DestroyMaterialTemplate(
    RenderBackend::MaterialTemplateHandle matTemplate) noexcept {
    if (!matTemplate.IsValid() || matTemplate.DeviceEpoch() != device_.DeviceEpoch() ||
        matTemplate.Index() >= kMaxTemplates) {
        return;
    }
    auto& slot = templates_[matTemplate.Index()];
    if (!slot.active || slot.generation != matTemplate.Generation()) {
        return;
    }

    const std::uint64_t bytes = slot.gpuBytes;
    budget_.AccountResourceRetired(bytes, /*wasResident=*/true);

    if (slot.material) {
        retirer_.EnqueueRetired(
            {RetiredKind::MaterialTemplate, slot.material, retirer_.SubmittedSerial(), bytes});
    }

    slot = {};
    retirer_.PollFences();
}

Core::RuntimeResult FilamentTextureMaterialPool::CreateMaterialInstance(
    RenderBackend::MaterialTemplateHandle matTemplate,
    const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
    const RenderBackend::MaterialInstanceOptions& options,
    RenderBackend::MaterialInstanceHandle& outInstance) {
    outInstance = {};
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "Device is lost.");
    }
    if (!device_.Engine()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "Filament engine is not initialized.");
    }
    if (!matTemplate.IsValid() || matTemplate.DeviceEpoch() != device_.DeviceEpoch() ||
        matTemplate.Index() >= kMaxTemplates) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "Invalid MaterialTemplateHandle.");
    }
    const auto& tmplSlot = templates_[matTemplate.Index()];
    if (!tmplSlot.active || tmplSlot.generation != matTemplate.Generation() || !tmplSlot.material) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "MaterialTemplateHandle is stale or destroyed.");
    }
    if (paramCount > 0 && !params) {
        return RenderBackend::BackendFailure(
            Core::RuntimeResultCode::InvalidArgument,
            "FilamentResourceManager.CreateMaterialInstance",
            "Null MaterialParamValue pointer with non-zero count.");
    }

    std::uint32_t slotIdx = kMaxInstances;
    for (std::uint32_t i = 0; i < kMaxInstances; ++i) {
        if (!instances_[i].active) {
            slotIdx = i;
            break;
        }
    }
    if (slotIdx == kMaxInstances) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "MaterialInstance slot table full.");
    }

    for (std::size_t i = 0; i < paramCount; ++i) {
        const auto& p = params[i];
        if (!p.name || !p.name[0]) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "FilamentResourceManager.CreateMaterialInstance",
                                                 "Material parameter name is empty.");
        }
        if (p.type == RenderBackend::MaterialParamType::Texture2D) {
            if (!p.texture.IsValid() || p.texture.DeviceEpoch() != device_.DeviceEpoch() ||
                p.texture.Index() >= kMaxTextures) {
                return RenderBackend::BackendFailure(
                    Core::RuntimeResultCode::InvalidArgument,
                    "FilamentResourceManager.CreateMaterialInstance",
                    "Invalid TextureHandle parameter.");
            }
            const auto& texSlot = textures_[p.texture.Index()];
            if (!texSlot.active || texSlot.generation != p.texture.Generation() ||
                !texSlot.texture) {
                return RenderBackend::BackendFailure(
                    Core::RuntimeResultCode::NotFound,
                    "FilamentResourceManager.CreateMaterialInstance",
                    "TextureHandle parameter is stale.");
            }
        }
    }

    filament::MaterialInstance* instance = tmplSlot.material->createInstance();
    if (!instance) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateMaterialInstance",
                                             "Filament failed to create MaterialInstance.");
    }

    if (tmplSlot.material->getBlendingMode() == filament::BlendingMode::MASKED) {
        const float cutoff = std::isfinite(options.alphaCutoff)
                                 ? std::clamp(options.alphaCutoff, 0.0F, 1.0F)
                                 : 0.5F;
        instance->setMaskThreshold(cutoff);
    }
    if (!tmplSlot.material->isDoubleSided()) {
        instance->setDoubleSided(options.doubleSided);
    }

    auto hasCallerParam = [&](const char* name) -> bool {
        for (std::size_t i = 0; i < paramCount; ++i) {
            if (params[i].name && std::strcmp(params[i].name, name) == 0) {
                return true;
            }
        }
        return false;
    };

    const std::array<std::pair<const char*, int>, 5> fallbackSlots{{
        {"baseColorMap", 0},
        {"metallicRoughnessMap", 1},
        {"normalMap", 2},
        {"occlusionMap", 1},
        {"emissiveMap", 3},
    }};
    bool needsFallback = false;
    for (const auto& [name, _] : fallbackSlots) {
        if (tmplSlot.material->hasParameter(name) && !hasCallerParam(name)) {
            needsFallback = true;
            break;
        }
    }
    if (needsFallback) {
        if (!EnsureFallbackTextures(device_.Engine())) {
            device_.Engine()->destroy(instance);
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "FilamentResourceManager.CreateMaterialInstance",
                                                 "Failed to create 1x1 fallback PBR textures.");
        }
        const filament::TextureSampler defaultSampler =
            ToFilamentSampler(RenderBackend::SamplerDesc{});
        for (const auto& [name, kind] : fallbackSlots) {
            if (!tmplSlot.material->hasParameter(name) || hasCallerParam(name)) {
                continue;
            }
            filament::Texture* fb = nullptr;
            switch (kind) {
            case 0:
                fb = fallbackWhiteSrgb_;
                break;
            case 1:
                fb = fallbackWhiteLinear_;
                break;
            case 2:
                fb = fallbackFlatNormal_;
                break;
            case 3:
                fb = fallbackBlackSrgb_;
                break;
            default:
                break;
            }
            if (fb) {
                instance->setParameter(name, fb, defaultSampler);
            }
        }
    }

    for (std::size_t i = 0; i < paramCount; ++i) {
        const auto& p = params[i];
        switch (p.type) {
        case RenderBackend::MaterialParamType::Float:
            instance->setParameter(p.name, p.floatValue);
            break;
        case RenderBackend::MaterialParamType::Vec2:
            instance->setParameter(p.name, ToFilamentFloat2(p.vec2Value));
            break;
        case RenderBackend::MaterialParamType::Vec3:
            instance->setParameter(p.name, ToFilamentFloat3(p.vec3Value));
            break;
        case RenderBackend::MaterialParamType::Vec4:
            instance->setParameter(p.name, ToFilamentFloat4(p.vec4Value));
            break;
        case RenderBackend::MaterialParamType::Mat4:
            instance->setParameter(p.name, ToFilamentMat4f(p.mat4Value));
            break;
        case RenderBackend::MaterialParamType::Texture2D:
            instance->setParameter(p.name, textures_[p.texture.Index()].texture,
                                   ToFilamentSampler(p.sampler));
            break;
        }
    }

    const std::uint32_t gen = budget_.NextGeneration();
    auto& slot = instances_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.instance = instance;
    slot.parentMaterial = tmplSlot.material;
    budget_.AccountActiveResourceAdded();

    outInstance = RenderBackend::MaterialInstanceHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentTextureMaterialPool::DestroyMaterialInstance(
    RenderBackend::MaterialInstanceHandle instance) noexcept {
    if (!instance.IsValid() || instance.DeviceEpoch() != device_.DeviceEpoch() ||
        instance.Index() >= kMaxInstances) {
        return;
    }
    auto& slot = instances_[instance.Index()];
    if (!slot.active || slot.generation != instance.Generation()) {
        return;
    }
    if (onDestroyMaterialInstance_) {
        onDestroyMaterialInstance_(instance);
    }
    budget_.AccountActiveResourceRemoved();
    if (slot.instance) {
        retirer_.EnqueueRetired({RetiredKind::MaterialInstance,
                                 slot.instance,
                                 retirer_.SubmittedSerial(),
                                 0,
                                 {},
                                 slot.parentMaterial});
    }
    slot = {};
    retirer_.PollFences();
}

filament::MaterialInstance* FilamentTextureMaterialPool::ResolveMaterialInstance(
    RenderBackend::MaterialInstanceHandle handle) const noexcept {
    if (!handle.IsValid() || handle.DeviceEpoch() != device_.DeviceEpoch() ||
        handle.Index() >= kMaxInstances) {
        return nullptr;
    }
    const auto& slot = instances_[handle.Index()];
    if (!slot.active || slot.generation != handle.Generation()) {
        return nullptr;
    }
    return slot.instance;
}

bool FilamentTextureMaterialPool::MarkTextureResident(std::uint32_t index,
                                                      std::uint32_t generation) noexcept {
    if (index >= kMaxTextures || !textures_[index].active ||
        textures_[index].generation != generation) {
        return false;
    }
    textures_[index].resident = true;
    return true;
}

bool FilamentTextureMaterialPool::HasLiveInstancesForMaterial(
    const void* materialPtr) const noexcept {
    if (!materialPtr)
        return false;
    for (const auto& slot : instances_) {
        if (slot.active && slot.parentMaterial == materialPtr) {
            return true;
        }
    }
    return false;
}

void FilamentTextureMaterialPool::DestroyInstancesForShutdown(filament::Engine* engine) noexcept {
    for (auto& slot : instances_) {
        if (engine && slot.active && slot.instance) {
            engine->destroy(slot.instance);
        }
        slot = {};
    }
}

void FilamentTextureMaterialPool::DestroyTexturesTemplatesFallbacksForShutdown(
    filament::Engine* engine) noexcept {
    for (auto& slot : textures_) {
        if (engine && slot.active && slot.texture) {
            engine->destroy(slot.texture);
        }
        slot = {};
    }
    for (auto& slot : templates_) {
        if (engine && slot.active && slot.material) {
            engine->destroy(slot.material);
        }
        slot = {};
    }
    DestroyFallbackTextures(engine);
}

void FilamentTextureMaterialPool::ApplyMaterialParams(filament::MaterialInstance* instance,
                                                      const RenderBackend::MaterialParamValue* params,
                                                      std::uint32_t count) noexcept {
    if (!instance || !params || count == 0) return;
    const filament::Material* material = instance->getMaterial();
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& param = params[i];
        if (!param.name || param.name[0] == '\0') continue;
        if (!material->hasParameter(param.name)) continue;

        switch (param.type) {
            case RenderBackend::MaterialParamType::Float:
                instance->setParameter(param.name, param.floatValue);
                break;
            case RenderBackend::MaterialParamType::Vec2:
                instance->setParameter(param.name,
                                       filament::math::float2{param.vec2Value.x, param.vec2Value.y});
                break;
            case RenderBackend::MaterialParamType::Vec3:
                instance->setParameter(
                    param.name,
                    filament::math::float3{param.vec3Value.x, param.vec3Value.y, param.vec3Value.z});
                break;
            case RenderBackend::MaterialParamType::Vec4:
                instance->setParameter(
                    param.name,
                    filament::math::float4{param.vec4Value.x, param.vec4Value.y, param.vec4Value.z,
                                           param.vec4Value.w});
                break;
            case RenderBackend::MaterialParamType::Mat4: {
                filament::math::mat4f m;
                std::memcpy(&m, &param.mat4Value, sizeof(m));
                instance->setParameter(param.name, m);
                break;
            }
            case RenderBackend::MaterialParamType::Texture2D:
                break;
        }
    }
}

} // namespace JetEngine::FilamentBackend::Private
