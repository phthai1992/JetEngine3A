#include "FilamentResourceManager.h"

#include "FilamentMathBridge.h"

#include <backend/BufferDescriptor.h>
#include <backend/PixelBufferDescriptor.h>
#include <filament/TextureSampler.h>

#include <algorithm>
#include <cstring>
#include <new>

namespace JetEngine::FilamentBackend::Private {
namespace {

struct StagingBufferEnvelope final {
    std::uint8_t* data = nullptr;
    std::shared_ptr<FilamentResourceManager::UploadCallbackState> state;
};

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

FilamentResourceManager::FilamentResourceManager(FilamentDevice& device) noexcept
    : device_(device) {
    retiredResources_.reserve(256);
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
    cap.maxUploadBytes = maxGpuBytes_;
    return cap;
}

void FilamentResourceManager::SetBudgetLimits(std::uint64_t maxGpuBytes,
                                              std::uint64_t maxRetiringBytes,
                                              std::uint64_t maxPerFrameUploadBytes) noexcept {
    maxGpuBytes_ = maxGpuBytes;
    maxRetiringBytes_ = maxRetiringBytes;
    maxPerFrameUploadBytes_ = maxPerFrameUploadBytes;
}

void FilamentResourceManager::RecomputeAllocated() noexcept {
    allocatedBytes_ = uploadingBytes_ + residentBytes_ + retiringBytes_;
    if (allocatedBytes_ > peakAllocatedBytes_) {
        peakAllocatedBytes_ = allocatedBytes_;
    }
    if (retiringBytes_ > peakRetiringBytes_) {
        peakRetiringBytes_ = retiringBytes_;
    }
}

Core::RuntimeResult FilamentResourceManager::ReserveGpuBudget(std::uint64_t bytes) noexcept {
    PollFences();
    if (bytes > maxGpuBytes_ || allocatedBytes_ > maxGpuBytes_ - bytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.Budget",
                                             "GPU asset allocation pool capacity exceeded.");
    }
    if (retiringBytes_ > maxRetiringBytes_) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.RetiringBudget",
                                             "GPU retiring subset budget pressure exceeded.");
    }
    if (bytes > maxPerFrameUploadBytes_ ||
        uploadBytesThisFrame_ > maxPerFrameUploadBytes_ - bytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Per-frame GPU upload allowance exceeded.");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult
FilamentResourceManager::CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                         RenderBackend::MeshHandle& outMesh,
                                         RenderBackend::UploadTicket& outTicket) {
    outMesh = {};
    outTicket = {};
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Device is lost.");
    }
    filament::Engine* engine = device_.Engine();
    if (!engine) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Filament engine is not initialized.");
    }
    if (!desc.IsValid()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Invalid MeshUploadDesc.");
    }

    const auto vBytes = static_cast<std::uint64_t>(desc.vertexBytes);
    const auto iBytes = static_cast<std::uint64_t>(desc.indexBytes);
    if (vBytes > UINT64_MAX - iBytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Mesh upload byte size overflows uint64.");
    }
    const std::uint64_t totalBytes = vBytes + iBytes;
    if (auto budget = ReserveGpuBudget(totalBytes); !budget) {
        return budget;
    }

    std::uint32_t slotIdx = kMaxMeshes;
    for (std::uint32_t i = 0; i < kMaxMeshes; ++i) {
        if (!meshes_[i].active) {
            slotIdx = i;
            break;
        }
    }
    if (slotIdx == kMaxMeshes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Mesh slot table full.");
    }

    // Interleaved 32-byte vertex layout matching UnlitColor.mat / UnlitTextured.mat:
    // Position (float3 @ 0), Normal -> CUSTOM0 (float3 @ 12), UV0 (float2 @ 24).
    filament::VertexBuffer* vb =
        filament::VertexBuffer::Builder()
            .vertexCount(desc.vertexCount)
            .bufferCount(1)
            .attribute(filament::VertexAttribute::POSITION, 0,
                       filament::VertexBuffer::AttributeType::FLOAT3, 0, desc.vertexStride)
            .attribute(filament::VertexAttribute::CUSTOM0, 0,
                       filament::VertexBuffer::AttributeType::FLOAT3, 12, desc.vertexStride)
            .attribute(filament::VertexAttribute::UV0, 0,
                       filament::VertexBuffer::AttributeType::FLOAT2, 24, desc.vertexStride)
            .build(*engine);

    const auto indexType = desc.indexStride == 2 ? filament::IndexBuffer::IndexType::USHORT
                                                 : filament::IndexBuffer::IndexType::UINT;
    filament::IndexBuffer* ib = filament::IndexBuffer::Builder()
                                    .indexCount(desc.indexCount)
                                    .bufferType(indexType)
                                    .build(*engine);

    if (!vb || !ib) {
        if (vb)
            engine->destroy(vb);
        if (ib)
            engine->destroy(ib);
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Failed to build Filament VertexBuffer/IndexBuffer.");
    }

    std::shared_ptr<UploadCallbackState> cbState;
    std::uint8_t* vCopy = nullptr;
    std::uint8_t* iCopy = nullptr;
    StagingBufferEnvelope* vEnv = nullptr;
    StagingBufferEnvelope* iEnv = nullptr;
    try {
        uploadTickets_.reserve(uploadTickets_.size() + 1);
        cbState = std::make_shared<UploadCallbackState>();
        cbState->remainingBuffers.store(2, std::memory_order_relaxed);
        cbState->cpuBytes = totalBytes;
        vCopy = new std::uint8_t[desc.vertexBytes];
        iCopy = new std::uint8_t[desc.indexBytes];
        std::memcpy(vCopy, desc.vertexData, desc.vertexBytes);
        std::memcpy(iCopy, desc.indexData, desc.indexBytes);
        vEnv = new StagingBufferEnvelope{vCopy, cbState};
        iEnv = new StagingBufferEnvelope{iCopy, cbState};
    } catch (...) {
        delete vEnv;
        delete iEnv;
        delete[] vCopy;
        delete[] iCopy;
        engine->destroy(vb);
        engine->destroy(ib);
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Failed to allocate mesh upload staging buffers.");
    }

    auto releaseCallback = +[](void*, size_t, void* user) {
        auto* env = static_cast<StagingBufferEnvelope*>(user);
        if (env) {
            delete[] env->data;
            if (env->state) {
                env->state->remainingBuffers.fetch_sub(1, std::memory_order_acq_rel);
            }
            delete env;
        }
    };

    vb->setBufferAt(
        *engine, 0,
        filament::VertexBuffer::BufferDescriptor(vCopy, desc.vertexBytes, releaseCallback, vEnv));
    ib->setBuffer(*engine, filament::IndexBuffer::BufferDescriptor(iCopy, desc.indexBytes,
                                                                   releaseCallback, iEnv));

    const std::uint32_t gen = nextGeneration_++;
    if (nextGeneration_ == 0)
        nextGeneration_ = 1;

    auto& slot = meshes_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.vb = vb;
    slot.ib = ib;
    slot.bounds = ToFilamentBox(desc.boundsMin, desc.boundsMax);
    slot.sectionCount = desc.sectionCount;
    for (std::uint32_t s = 0; s < desc.sectionCount; ++s) {
        slot.sections[s] = desc.sections[s];
    }
    slot.gpuBytes = totalBytes;
    slot.resident = false;

    UploadTicketSlot ticketSlot{};
    ticketSlot.active = true;
    ticketSlot.serial = nextTicketSerial_++;
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.isMesh = true;
    ticketSlot.resourceIndex = slotIdx;
    ticketSlot.resourceGeneration = gen;
    ticketSlot.callbackState = std::move(cbState);
    uploadTickets_.push_back(std::move(ticketSlot));

    uploadingBytes_ += totalBytes;
    uploadBytesThisFrame_ += totalBytes;
    cpuUploadCopyBytes_ += totalBytes;
    if (cpuUploadCopyBytes_ > peakCpuUploadCopyBytes_) {
        peakCpuUploadCopyBytes_ = cpuUploadCopyBytes_;
    }
    ++activeResourceCount_;
    RecomputeAllocated();

    outMesh = RenderBackend::MeshHandle{slotIdx, gen, device_.DeviceEpoch()};
    outTicket = RenderBackend::UploadTicket{device_.DeviceEpoch(), uploadTickets_.back().serial};
    return Core::RuntimeResult::Success();
}

void FilamentResourceManager::DestroyMesh(RenderBackend::MeshHandle mesh) noexcept {
    if (!mesh.IsValid() || mesh.DeviceEpoch() != device_.DeviceEpoch() ||
        mesh.Index() >= kMaxMeshes) {
        return;
    }
    auto& slot = meshes_[mesh.Index()];
    if (!slot.active || slot.generation != mesh.Generation()) {
        return;
    }

    if (onDestroyMesh_) {
        onDestroyMesh_(mesh);
    }

    const std::uint64_t bytes = slot.gpuBytes;
    if (slot.resident) {
        if (residentBytes_ >= bytes)
            residentBytes_ -= bytes;
        else
            residentBytes_ = 0;
    } else {
        if (uploadingBytes_ >= bytes)
            uploadingBytes_ -= bytes;
        else
            uploadingBytes_ = 0;
    }
    retiringBytes_ += bytes;
    if (activeResourceCount_ > 0)
        --activeResourceCount_;

    std::shared_ptr<UploadCallbackState> pendingUpload;
    for (const auto& t : uploadTickets_) {
        if (t.active && t.isMesh && t.resourceIndex == mesh.Index() &&
            t.resourceGeneration == mesh.Generation() && t.callbackState &&
            t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0) {
            pendingUpload = t.callbackState;
            break;
        }
    }

    if (slot.vb) {
        retiredResources_.push_back(
            {RetiredKind::VertexBuffer, slot.vb, submittedSerial_, bytes, pendingUpload});
    }
    if (slot.ib) {
        retiredResources_.push_back(
            {RetiredKind::IndexBuffer, slot.ib, submittedSerial_, 0, std::move(pendingUpload)});
    }

    slot = {};
    RecomputeAllocated();
    PollFences();
}

Core::RuntimeResult
FilamentResourceManager::CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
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

    std::uint64_t totalBytes = 0;
    for (std::uint32_t m = 0; m < desc.mipCount; ++m) {
        const auto mipBytes = static_cast<std::uint64_t>(desc.mips[m].byteSize);
        if (mipBytes > UINT64_MAX - totalBytes) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.CreateTexture2DAsync",
                                                 "Texture upload byte size overflows uint64.");
        }
        totalBytes += mipBytes;
    }
    if (auto budget = ReserveGpuBudget(totalBytes); !budget) {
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
    std::vector<StagingBufferEnvelope*> envelopes;
    try {
        uploadTickets_.reserve(uploadTickets_.size() + 1);
        cbState = std::make_shared<UploadCallbackState>();
        cbState->remainingBuffers.store(desc.mipCount, std::memory_order_relaxed);
        cbState->cpuBytes = totalBytes;
        envelopes.reserve(desc.mipCount);
        for (std::uint32_t m = 0; m < desc.mipCount; ++m) {
            auto copy = std::make_unique<std::uint8_t[]>(desc.mips[m].byteSize);
            std::memcpy(copy.get(), desc.mips[m].data, desc.mips[m].byteSize);
            auto* env = new StagingBufferEnvelope{copy.get(), cbState};
            envelopes.push_back(env);
            copy.release();
        }
    } catch (...) {
        for (auto* env : envelopes) {
            delete[] env->data;
            delete env;
        }
        engine->destroy(texture);
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Failed to allocate texture staging buffers.");
    }

    auto releaseCallback = +[](void*, size_t, void* user) {
        auto* env = static_cast<StagingBufferEnvelope*>(user);
        if (env) {
            delete[] env->data;
            if (env->state) {
                env->state->remainingBuffers.fetch_sub(1, std::memory_order_acq_rel);
            }
            delete env;
        }
    };

    for (std::uint32_t m = 0; m < desc.mipCount; ++m) {
        filament::Texture::PixelBufferDescriptor pbd(
            envelopes[m]->data, desc.mips[m].byteSize, filament::Texture::Format::RGBA,
            filament::Texture::Type::UBYTE, releaseCallback, envelopes[m]);
        texture->setImage(*engine, m, std::move(pbd));
    }

    const std::uint32_t gen = nextGeneration_++;
    if (nextGeneration_ == 0)
        nextGeneration_ = 1;

    auto& slot = textures_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.texture = texture;
    slot.gpuBytes = totalBytes;
    slot.resident = false;

    UploadTicketSlot ticketSlot{};
    ticketSlot.active = true;
    ticketSlot.serial = nextTicketSerial_++;
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.isMesh = false;
    ticketSlot.resourceIndex = slotIdx;
    ticketSlot.resourceGeneration = gen;
    ticketSlot.callbackState = std::move(cbState);
    uploadTickets_.push_back(std::move(ticketSlot));

    uploadingBytes_ += totalBytes;
    uploadBytesThisFrame_ += totalBytes;
    cpuUploadCopyBytes_ += totalBytes;
    if (cpuUploadCopyBytes_ > peakCpuUploadCopyBytes_) {
        peakCpuUploadCopyBytes_ = cpuUploadCopyBytes_;
    }
    ++activeResourceCount_;
    RecomputeAllocated();

    outTexture = RenderBackend::TextureHandle{slotIdx, gen, device_.DeviceEpoch()};
    outTicket = RenderBackend::UploadTicket{device_.DeviceEpoch(), uploadTickets_.back().serial};
    return Core::RuntimeResult::Success();
}

void FilamentResourceManager::DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept {
    if (!texture.IsValid() || texture.DeviceEpoch() != device_.DeviceEpoch() ||
        texture.Index() >= kMaxTextures) {
        return;
    }
    auto& slot = textures_[texture.Index()];
    if (!slot.active || slot.generation != texture.Generation()) {
        return;
    }

    const std::uint64_t bytes = slot.gpuBytes;
    if (slot.resident) {
        if (residentBytes_ >= bytes)
            residentBytes_ -= bytes;
        else
            residentBytes_ = 0;
    } else {
        if (uploadingBytes_ >= bytes)
            uploadingBytes_ -= bytes;
        else
            uploadingBytes_ = 0;
    }
    retiringBytes_ += bytes;
    if (activeResourceCount_ > 0)
        --activeResourceCount_;

    std::shared_ptr<UploadCallbackState> pendingUpload;
    for (const auto& t : uploadTickets_) {
        if (t.active && !t.isMesh && t.resourceIndex == texture.Index() &&
            t.resourceGeneration == texture.Generation() && t.callbackState &&
            t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0) {
            pendingUpload = t.callbackState;
            break;
        }
    }

    if (slot.texture) {
        retiredResources_.push_back({RetiredKind::Texture, slot.texture, submittedSerial_, bytes,
                                     std::move(pendingUpload)});
    }

    slot = {};
    RecomputeAllocated();
    PollFences();
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialTemplate(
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

    PollFences();
    if (byteSize > maxGpuBytes_ || allocatedBytes_ > maxGpuBytes_ - byteSize) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMaterialTemplate",
                                             "GPU asset allocation pool capacity exceeded.");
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

    const std::uint32_t gen = nextGeneration_++;
    if (nextGeneration_ == 0)
        nextGeneration_ = 1;

    auto& slot = templates_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.material = material;
    slot.gpuBytes = byteSize;

    residentBytes_ += byteSize;
    ++activeResourceCount_;
    RecomputeAllocated();

    outTemplate = RenderBackend::MaterialTemplateHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentResourceManager::DestroyMaterialTemplate(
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
    if (residentBytes_ >= bytes)
        residentBytes_ -= bytes;
    else
        residentBytes_ = 0;
    retiringBytes_ += bytes;
    if (activeResourceCount_ > 0)
        --activeResourceCount_;

    if (slot.material) {
        retiredResources_.push_back(
            {RetiredKind::MaterialTemplate, slot.material, submittedSerial_, bytes});
    }

    slot = {};
    RecomputeAllocated();
    PollFences();
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialInstance(
    RenderBackend::MaterialTemplateHandle matTemplate,
    const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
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

    // Validate all parameters before creating the native instance.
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

    const std::uint32_t gen = nextGeneration_++;
    if (nextGeneration_ == 0)
        nextGeneration_ = 1;

    auto& slot = instances_[slotIdx];
    slot = {};
    slot.active = true;
    slot.generation = gen;
    slot.instance = instance;
    slot.parentMaterial = tmplSlot.material;
    ++activeResourceCount_;

    outInstance = RenderBackend::MaterialInstanceHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentResourceManager::DestroyMaterialInstance(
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
    if (activeResourceCount_ > 0)
        --activeResourceCount_;
    if (slot.instance) {
        retiredResources_.push_back({RetiredKind::MaterialInstance,
                                     slot.instance,
                                     submittedSerial_,
                                     0,
                                     {},
                                     slot.parentMaterial});
    }
    slot = {};
    PollFences();
}

Core::RuntimeResult FilamentResourceManager::PollUpload(RenderBackend::UploadTicket ticket,
                                                        RenderBackend::UploadStatus& outStatus) {
    if (!ticket.IsValid() || ticket.deviceEpoch != device_.DeviceEpoch()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.PollUpload",
                                             "Invalid or wrong-epoch UploadTicket.");
    }
    for (auto& slot : uploadTickets_) {
        if (!slot.active || slot.serial != ticket.serial)
            continue;
        if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
            outStatus.state = RenderBackend::UploadState::Failed;
            outStatus.result = RenderBackend::BackendFailure(
                Core::RuntimeResultCode::GraphicsFailure, "FilamentResourceManager.PollUpload",
                "Device is lost.");
            return Core::RuntimeResult::Success();
        }
        const bool done = !slot.callbackState ||
                          slot.callbackState->remainingBuffers.load(std::memory_order_acquire) == 0;
        if (!done) {
            // In NOOP/Vulkan, nudge the command stream so staging callbacks can retire.
            if (auto* engine = device_.Engine()) {
                engine->flush();
            }
        }
        const bool finishedNow = !slot.callbackState || slot.callbackState->remainingBuffers.load(
                                                            std::memory_order_acquire) == 0;
        if (slot.cancelled) {
            if (finishedNow) {
                if (!slot.accountedCpu && slot.callbackState) {
                    slot.accountedCpu = true;
                    if (cpuUploadCopyBytes_ >= slot.callbackState->cpuBytes)
                        cpuUploadCopyBytes_ -= slot.callbackState->cpuBytes;
                    else
                        cpuUploadCopyBytes_ = 0;
                }
                outStatus.state = RenderBackend::UploadState::Cancelled;
                outStatus.result = RenderBackend::BackendFailure(
                    Core::RuntimeResultCode::Cancelled, "FilamentResourceManager.PollUpload",
                    "Upload was cancelled.");
            } else {
                outStatus.state = RenderBackend::UploadState::Pending;
                outStatus.result = Core::RuntimeResult::Success();
            }
            return Core::RuntimeResult::Success();
        }
        if (!finishedNow) {
            outStatus.state = RenderBackend::UploadState::Pending;
            outStatus.result = Core::RuntimeResult::Success();
            return Core::RuntimeResult::Success();
        }
        if (!slot.accountedResident) {
            slot.accountedResident = true;
            if (slot.isMesh && slot.resourceIndex < kMaxMeshes &&
                meshes_[slot.resourceIndex].active &&
                meshes_[slot.resourceIndex].generation == slot.resourceGeneration) {
                meshes_[slot.resourceIndex].resident = true;
                if (uploadingBytes_ >= slot.gpuBytes)
                    uploadingBytes_ -= slot.gpuBytes;
                else
                    uploadingBytes_ = 0;
                residentBytes_ += slot.gpuBytes;
            } else if (!slot.isMesh && slot.resourceIndex < kMaxTextures &&
                       textures_[slot.resourceIndex].active &&
                       textures_[slot.resourceIndex].generation == slot.resourceGeneration) {
                textures_[slot.resourceIndex].resident = true;
                if (uploadingBytes_ >= slot.gpuBytes)
                    uploadingBytes_ -= slot.gpuBytes;
                else
                    uploadingBytes_ = 0;
                residentBytes_ += slot.gpuBytes;
            }
            if (!slot.accountedCpu && slot.callbackState) {
                slot.accountedCpu = true;
                if (cpuUploadCopyBytes_ >= slot.callbackState->cpuBytes)
                    cpuUploadCopyBytes_ -= slot.callbackState->cpuBytes;
                else
                    cpuUploadCopyBytes_ = 0;
            }
            RecomputeAllocated();
        }
        outStatus.state = RenderBackend::UploadState::Completed;
        outStatus.result = Core::RuntimeResult::Success();
        return Core::RuntimeResult::Success();
    }
    return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                         "FilamentResourceManager.PollUpload",
                                         "UploadTicket not found.");
}

Core::RuntimeResult FilamentResourceManager::CancelUpload(RenderBackend::UploadTicket ticket) {
    if (!ticket.IsValid() || ticket.deviceEpoch != device_.DeviceEpoch()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.CancelUpload",
                                             "Invalid or wrong-epoch UploadTicket.");
    }
    for (auto& slot : uploadTickets_) {
        if (!slot.active || slot.serial != ticket.serial)
            continue;
        slot.cancelled = true;
        if (slot.callbackState) {
            slot.callbackState->cancelled.store(true, std::memory_order_release);
        }
        return Core::RuntimeResult::Success();
    }
    return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                         "FilamentResourceManager.CancelUpload",
                                         "UploadTicket not found.");
}

Core::RuntimeResult FilamentResourceManager::ReleaseUpload(RenderBackend::UploadTicket ticket) {
    if (!ticket.IsValid() || ticket.deviceEpoch != device_.DeviceEpoch()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.ReleaseUpload",
                                             "Invalid or wrong-epoch UploadTicket.");
    }
    for (auto it = uploadTickets_.begin(); it != uploadTickets_.end(); ++it) {
        if (!it->active || it->serial != ticket.serial)
            continue;
        if (it->callbackState && !it->accountedCpu) {
            if (it->callbackState->remainingBuffers.load(std::memory_order_acquire) == 0) {
                it->accountedCpu = true;
                if (cpuUploadCopyBytes_ >= it->callbackState->cpuBytes)
                    cpuUploadCopyBytes_ -= it->callbackState->cpuBytes;
                else
                    cpuUploadCopyBytes_ = 0;
            } else {
                orphanedUploads_.push_back(std::move(it->callbackState));
            }
        }
        uploadTickets_.erase(it);
        return Core::RuntimeResult::Success();
    }
    return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                         "FilamentResourceManager.ReleaseUpload",
                                         "UploadTicket not found.");
}

bool FilamentResourceManager::ResolveMesh(RenderBackend::MeshHandle handle,
                                          ResolvedMeshRecord& outRecord) const noexcept {
    if (!handle.IsValid() || handle.DeviceEpoch() != device_.DeviceEpoch() ||
        handle.Index() >= kMaxMeshes) {
        return false;
    }
    const auto& slot = meshes_[handle.Index()];
    if (!slot.active || slot.generation != handle.Generation() || !slot.vb || !slot.ib) {
        return false;
    }
    outRecord.vertexBuffer = slot.vb;
    outRecord.indexBuffer = slot.ib;
    outRecord.bounds = slot.bounds;
    outRecord.sections = slot.sections;
    outRecord.sectionCount = slot.sectionCount;
    return true;
}

filament::MaterialInstance* FilamentResourceManager::ResolveMaterialInstance(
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

void FilamentResourceManager::TrackSubmissionFence(std::uint64_t submissionSerial,
                                                   filament::Fence* fence) {
    if (submissionSerial > submittedSerial_) {
        submittedSerial_ = submissionSerial;
    }
    if (fence) {
        pendingFences_.push_back({submissionSerial, fence});
    } else {
        completedSerial_ = std::max(completedSerial_, submissionSerial);
    }
    PollFences();
}

void FilamentResourceManager::DestroyRetiredEntry(const RetiredResource& entry) noexcept {
    filament::Engine* engine = device_.Engine();
    if (!engine || !entry.nativePtr)
        return;
    switch (entry.kind) {
    case RetiredKind::VertexBuffer:
        engine->destroy(static_cast<filament::VertexBuffer*>(entry.nativePtr));
        break;
    case RetiredKind::IndexBuffer:
        engine->destroy(static_cast<filament::IndexBuffer*>(entry.nativePtr));
        break;
    case RetiredKind::Texture:
        engine->destroy(static_cast<filament::Texture*>(entry.nativePtr));
        break;
    case RetiredKind::MaterialTemplate:
        engine->destroy(static_cast<filament::Material*>(entry.nativePtr));
        break;
    case RetiredKind::MaterialInstance:
        engine->destroy(static_cast<filament::MaterialInstance*>(entry.nativePtr));
        break;
    }
}

bool FilamentResourceManager::HasLiveInstancesForMaterial(const void* materialPtr) const noexcept {
    if (!materialPtr)
        return false;
    for (const auto& slot : instances_) {
        if (slot.active && slot.parentMaterial == materialPtr) {
            return true;
        }
    }
    for (const auto& entry : retiredResources_) {
        if (entry.kind == RetiredKind::MaterialInstance && entry.parentMaterial == materialPtr) {
            return true;
        }
    }
    return false;
}

void FilamentResourceManager::PollFences() noexcept {
    filament::Engine* engine = device_.Engine();
    if (engine && device_.Health() != RenderBackend::DeviceHealth::Lost) {
        for (auto it = pendingFences_.begin(); it != pendingFences_.end();) {
            const auto status = it->fence->wait(filament::Fence::Mode::DONT_FLUSH, 0);
            if (status == filament::Fence::FenceStatus::CONDITION_SATISFIED) {
                completedSerial_ = std::max(completedSerial_, it->serial);
                engine->destroy(it->fence);
                it = pendingFences_.erase(it);
            } else if (status == filament::Fence::FenceStatus::ERROR) {
                device_.MarkDeviceLost();
                engine->destroy(it->fence);
                it = pendingFences_.erase(it);
                break;
            } else {
                ++it;
            }
        }
    }

    for (auto it = orphanedUploads_.begin(); it != orphanedUploads_.end();) {
        if (!*it || (*it)->remainingBuffers.load(std::memory_order_acquire) == 0) {
            if (*it) {
                if (cpuUploadCopyBytes_ >= (*it)->cpuBytes)
                    cpuUploadCopyBytes_ -= (*it)->cpuBytes;
                else
                    cpuUploadCopyBytes_ = 0;
            }
            it = orphanedUploads_.erase(it);
        } else {
            ++it;
        }
    }

    auto canRetire = [this](const RetiredResource& entry) noexcept {
        if (entry.retireSerial > completedSerial_) {
            return false;
        }
        if (entry.pendingUpload &&
            entry.pendingUpload->remainingBuffers.load(std::memory_order_acquire) != 0) {
            return false;
        }
        return true;
    };

    // Pass 1: destroy MaterialInstances before MaterialTemplates / Buffers / Textures.
    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (it->kind == RetiredKind::MaterialInstance && canRetire(*it)) {
            DestroyRetiredEntry(*it);
            if (retiringBytes_ >= it->gpuBytes)
                retiringBytes_ -= it->gpuBytes;
            else
                retiringBytes_ = 0;
            it = retiredResources_.erase(it);
        } else {
            ++it;
        }
    }

    // Pass 2: destroy remaining retired GPU resources.
    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (it->kind != RetiredKind::MaterialInstance && canRetire(*it) &&
            (it->kind != RetiredKind::MaterialTemplate ||
             !HasLiveInstancesForMaterial(it->nativePtr))) {
            DestroyRetiredEntry(*it);
            if (retiringBytes_ >= it->gpuBytes)
                retiringBytes_ -= it->gpuBytes;
            else
                retiringBytes_ = 0;
            it = retiredResources_.erase(it);
        } else {
            ++it;
        }
    }
    RecomputeAllocated();
}

void FilamentResourceManager::DrainAllRetired() noexcept {
    filament::Engine* engine = device_.Engine();
    const bool deviceLost = (device_.Health() == RenderBackend::DeviceHealth::Lost);
    if (engine) {
        if (!deviceLost && !pendingFences_.empty()) {
            engine->flushAndWait();
        }
        for (auto& pf : pendingFences_) {
            if (pf.fence) {
                if (!deviceLost) {
                    (void)pf.fence->wait(filament::Fence::Mode::FLUSH, 0);
                }
                engine->destroy(pf.fence);
            }
        }
    }
    pendingFences_.clear();
    if (!deviceLost) {
        completedSerial_ = std::max(completedSerial_, submittedSerial_);
    }

    for (auto it = orphanedUploads_.begin(); it != orphanedUploads_.end();) {
        if (deviceLost || !*it || (*it)->remainingBuffers.load(std::memory_order_acquire) == 0) {
            if (*it) {
                if (cpuUploadCopyBytes_ >= (*it)->cpuBytes)
                    cpuUploadCopyBytes_ -= (*it)->cpuBytes;
                else
                    cpuUploadCopyBytes_ = 0;
            }
            it = orphanedUploads_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (it->kind == RetiredKind::MaterialInstance) {
            DestroyRetiredEntry(*it);
            if (retiringBytes_ >= it->gpuBytes)
                retiringBytes_ -= it->gpuBytes;
            else
                retiringBytes_ = 0;
            it = retiredResources_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (it->kind == RetiredKind::MaterialTemplate &&
            HasLiveInstancesForMaterial(it->nativePtr)) {
            ++it;
            continue;
        }
        DestroyRetiredEntry(*it);
        if (retiringBytes_ >= it->gpuBytes)
            retiringBytes_ -= it->gpuBytes;
        else
            retiringBytes_ = 0;
        it = retiredResources_.erase(it);
    }
    RecomputeAllocated();
}

void FilamentResourceManager::DestroyAllForShutdown() noexcept {
    filament::Engine* engine = device_.Engine();
    if (engine) {
        // Destroy active MaterialInstances first, then meshes/textures/templates.
        for (auto& slot : instances_) {
            if (slot.active && slot.instance) {
                engine->destroy(slot.instance);
            }
            slot = {};
        }
        for (auto& slot : meshes_) {
            if (slot.active) {
                if (slot.vb)
                    engine->destroy(slot.vb);
                if (slot.ib)
                    engine->destroy(slot.ib);
            }
            slot = {};
        }
        for (auto& slot : textures_) {
            if (slot.active && slot.texture) {
                engine->destroy(slot.texture);
            }
            slot = {};
        }
        for (auto& slot : templates_) {
            if (slot.active && slot.material) {
                engine->destroy(slot.material);
            }
            slot = {};
        }
    } else {
        for (auto& slot : instances_)
            slot = {};
        for (auto& slot : meshes_)
            slot = {};
        for (auto& slot : textures_)
            slot = {};
        for (auto& slot : templates_)
            slot = {};
    }

    uploadTickets_.clear();
    orphanedUploads_.clear();
    DrainAllRetired();
    uploadingBytes_ = 0;
    residentBytes_ = 0;
    retiringBytes_ = 0;
    allocatedBytes_ = 0;
    cpuUploadCopyBytes_ = 0;
    activeResourceCount_ = 0;
}

void FilamentResourceManager::FillResourceStats(
    RenderBackend::RenderResourceStats& outStats) const noexcept {
    outStats = {};
    outStats.allocatedBytes = allocatedBytes_;
    outStats.residentBytes = residentBytes_;
    outStats.uploadingBytes = uploadingBytes_;
    outStats.retiringBytes = retiringBytes_;
    outStats.reservedBytes = maxGpuBytes_;
    outStats.peakAllocatedBytes = peakAllocatedBytes_;
    outStats.peakRetiringBytes = peakRetiringBytes_;
    outStats.uploadBytesThisFrame = uploadBytesThisFrame_;
    outStats.cpuUploadCopyBytes = cpuUploadCopyBytes_;
    outStats.peakCpuUploadCopyBytes = peakCpuUploadCopyBytes_;
    outStats.submittedSerial = submittedSerial_;
    outStats.completedSerial = completedSerial_;
    outStats.resources = activeResourceCount_;
    outStats.pendingUploads = static_cast<std::uint32_t>(uploadTickets_.size());
}

} // namespace JetEngine::FilamentBackend::Private
