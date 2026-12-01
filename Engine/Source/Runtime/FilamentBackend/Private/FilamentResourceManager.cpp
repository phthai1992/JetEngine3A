#include "FilamentResourceManager.h"

#include "FilamentMathBridge.h"

#include <backend/BufferDescriptor.h>
#include <backend/PixelBufferDescriptor.h>
#include <filament/TextureSampler.h>
#include <math/mat3.h>
#include <math/norm.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace JetEngine::FilamentBackend::Private {
namespace {

struct StagingBufferEnvelope final {
    std::uint8_t* data = nullptr;
    std::shared_ptr<FilamentResourceManager::UploadCallbackState> state;
};

struct PackedPbrVertex final {
    float pos[3];
    std::int16_t tangentQuat[4];
    float uv[2];
};
static_assert(sizeof(PackedPbrVertex) == 28);

void StagingReleaseCallback(void*, size_t, void* user) {
    auto* env = static_cast<StagingBufferEnvelope*>(user);
    if (env) {
        delete[] env->data;
        if (env->state) {
            env->state->remainingBuffers.fetch_sub(1, std::memory_order_acq_rel);
        }
        delete env;
    }
}

void PackTangentQuat(const float rawN[3], const float rawT[4], std::int16_t out[4]) noexcept {
    using namespace filament::math;
    float3 n{rawN[0], rawN[1], rawN[2]};
    const float nLen = length(n);
    if (nLen > 1e-6F) {
        n /= nLen;
    } else {
        n = float3{0.0F, 0.0F, 1.0F};
    }

    float3 t{rawT[0], rawT[1], rawT[2]};
    t = t - n * dot(n, t);
    const float tLen = length(t);
    if (tLen > 1e-6F) {
        t /= tLen;
    } else {
        const float3 up =
            (std::fabs(n.z) < 0.999F) ? float3{0.0F, 0.0F, 1.0F} : float3{1.0F, 0.0F, 0.0F};
        t = normalize(cross(up, n));
    }

    const float handedness = (rawT[3] < 0.0F) ? -1.0F : 1.0F;
    const float3 b = cross(n, t) * handedness;
    const quatf q = mat3f::packTangentFrame(mat3f{t, b, n}, sizeof(std::int16_t));
    const short4 packed = packSnorm16(q.xyzw);
    out[0] = packed.x;
    out[1] = packed.y;
    out[2] = packed.z;
    out[3] = packed.w;
}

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
    customPerFrameBudget_ = true;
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

Core::RuntimeResult FilamentResourceManager::ReserveGpuBudget(std::uint64_t bytes,
                                                              bool checkFrameBudget) noexcept {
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
    if (checkFrameBudget && (bytes > maxPerFrameUploadBytes_ ||
                             uploadBytesThisFrame_ > maxPerFrameUploadBytes_ - bytes)) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Per-frame GPU upload allowance exceeded.");
    }
    return Core::RuntimeResult::Success();
}

std::uint32_t FilamentResourceManager::ActivePendingUploadCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& t : uploadTickets_) {
        if (!t.active || t.cancelled) {
            continue;
        }
        const bool hasSteps = !t.pendingSteps.empty();
        const bool hasInFlight =
            t.callbackState && t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0;
        if (hasSteps || hasInFlight) {
            ++count;
        }
    }
    return count;
}

void FilamentResourceManager::DropPendingSteps(UploadTicketSlot& slot) noexcept {
    if (slot.pendingCpuBytes > 0) {
        if (cpuUploadCopyBytes_ >= slot.pendingCpuBytes) {
            cpuUploadCopyBytes_ -= slot.pendingCpuBytes;
        } else {
            cpuUploadCopyBytes_ = 0;
        }
        slot.pendingCpuBytes = 0;
    }
    slot.pendingSteps.clear();
}

void FilamentResourceManager::PumpPendingUploads() noexcept {
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return;
    }
    filament::Engine* engine = device_.Engine();
    if (!engine) {
        return;
    }

    for (auto& slot : uploadTickets_) {
        if (!slot.active || slot.cancelled || slot.pendingSteps.empty()) {
            continue;
        }
        while (!slot.pendingSteps.empty()) {
            auto& step = slot.pendingSteps.front();
            if (uploadBytesThisFrame_ > maxPerFrameUploadBytes_ ||
                step.byteSize > maxPerFrameUploadBytes_ - uploadBytesThisFrame_) {
                return;
            }
            if (!step.texture || !step.pixels || !slot.callbackState) {
                DropPendingSteps(slot);
                break;
            }
            auto* env = new (std::nothrow)
                StagingBufferEnvelope{step.pixels.get(), slot.callbackState};
            if (!env) {
                return;
            }
            std::uint8_t* rawPixels = step.pixels.release();
            slot.callbackState->remainingBuffers.fetch_add(1, std::memory_order_acq_rel);
            slot.callbackState->cpuBytes += step.byteSize;
            if (slot.pendingCpuBytes >= step.byteSize) {
                slot.pendingCpuBytes -= step.byteSize;
            } else {
                slot.pendingCpuBytes = 0;
            }
            uploadBytesThisFrame_ += step.byteSize;

            if (step.kind == UploadStepKind::Texture2DRegion) {
                filament::Texture::PixelBufferDescriptor pbd(
                    rawPixels, step.byteSize, filament::Texture::Format::RGBA,
                    filament::Texture::Type::UBYTE, StagingReleaseCallback, env);
                step.texture->setImage(*engine, step.level, step.xOffset, step.yOffset, step.width,
                                       step.height, std::move(pbd));
            } else {
                filament::Texture::PixelBufferDescriptor pbd(
                    rawPixels, step.byteSize, filament::Texture::Format::RGB,
                    filament::Texture::Type::UINT_10F_11F_11F_REV, StagingReleaseCallback, env);
                step.texture->setImage(*engine, step.level, 0, 0, step.face, step.width,
                                       step.height, 1, std::move(pbd));
            }
            slot.pendingSteps.pop_front();
        }
    }
}

bool FilamentResourceManager::EnsureFallbackTextures(filament::Engine* engine) noexcept {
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

void FilamentResourceManager::DestroyFallbackTextures(filament::Engine* engine) noexcept {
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

    if (ActivePendingUploadCount() >= kMaxPendingUploads) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Pending upload queue is full.");
    }

    const bool isPbr48 = (desc.vertexStride == 48u);
    const std::uint64_t gpuVertexBytes =
        isPbr48 ? static_cast<std::uint64_t>(desc.vertexCount) * sizeof(PackedPbrVertex)
                : static_cast<std::uint64_t>(desc.vertexBytes);
    const auto iBytes = static_cast<std::uint64_t>(desc.indexBytes);
    if (gpuVertexBytes > UINT64_MAX - iBytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateMeshAsync",
                                             "Mesh upload byte size overflows uint64.");
    }
    const std::uint64_t totalBytes = gpuVertexBytes + iBytes;
    if (auto budget = ReserveGpuBudget(totalBytes, /*checkFrameBudget=*/true); !budget) {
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

    filament::VertexBuffer* vb = nullptr;
    if (isPbr48) {
        // Compact 28B GPU vertex: POSITION (float3 @ 0), TANGENTS (SHORT4 normalized @ 12), UV0 (float2 @ 20).
        vb = filament::VertexBuffer::Builder()
                 .vertexCount(desc.vertexCount)
                 .bufferCount(1)
                 .attribute(filament::VertexAttribute::POSITION, 0,
                            filament::VertexBuffer::AttributeType::FLOAT3, 0,
                            static_cast<std::uint8_t>(sizeof(PackedPbrVertex)))
                 .attribute(filament::VertexAttribute::TANGENTS, 0,
                            filament::VertexBuffer::AttributeType::SHORT4, 12,
                            static_cast<std::uint8_t>(sizeof(PackedPbrVertex)))
                 .normalized(filament::VertexAttribute::TANGENTS)
                 .attribute(filament::VertexAttribute::UV0, 0,
                            filament::VertexBuffer::AttributeType::FLOAT2, 20,
                            static_cast<std::uint8_t>(sizeof(PackedPbrVertex)))
                 .build(*engine);
    } else {
        // Legacy 32B vertex layout: Position (float3 @ 0), Normal -> CUSTOM0 (float3 @ 12), UV0 (float2 @ 24).
        vb = filament::VertexBuffer::Builder()
                 .vertexCount(desc.vertexCount)
                 .bufferCount(1)
                 .attribute(filament::VertexAttribute::POSITION, 0,
                            filament::VertexBuffer::AttributeType::FLOAT3, 0, desc.vertexStride)
                 .attribute(filament::VertexAttribute::CUSTOM0, 0,
                            filament::VertexBuffer::AttributeType::FLOAT3, 12, desc.vertexStride)
                 .attribute(filament::VertexAttribute::UV0, 0,
                            filament::VertexBuffer::AttributeType::FLOAT2, 24, desc.vertexStride)
                 .build(*engine);
    }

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
        vCopy = new std::uint8_t[static_cast<std::size_t>(gpuVertexBytes)];
        iCopy = new std::uint8_t[desc.indexBytes];
        if (isPbr48) {
            const auto* src = static_cast<const std::uint8_t*>(desc.vertexData);
            auto* dst = reinterpret_cast<PackedPbrVertex*>(vCopy);
            for (std::uint32_t vi = 0; vi < desc.vertexCount; ++vi) {
                const auto* vPtr = src + static_cast<std::size_t>(vi) * 48u;
                float rawPos[3]{};
                float rawNormal[3]{};
                float rawTangent[4]{};
                float rawUv[2]{};
                std::memcpy(rawPos, vPtr + 0, 12);
                std::memcpy(rawNormal, vPtr + 12, 12);
                std::memcpy(rawTangent, vPtr + 24, 16);
                std::memcpy(rawUv, vPtr + 40, 8);
                dst[vi].pos[0] = rawPos[0];
                dst[vi].pos[1] = rawPos[1];
                dst[vi].pos[2] = rawPos[2];
                PackTangentQuat(rawNormal, rawTangent, dst[vi].tangentQuat);
                dst[vi].uv[0] = rawUv[0];
                dst[vi].uv[1] = rawUv[1];
            }
        } else {
            std::memcpy(vCopy, desc.vertexData, desc.vertexBytes);
        }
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

    vb->setBufferAt(*engine, 0,
                    filament::VertexBuffer::BufferDescriptor(
                        vCopy, static_cast<std::size_t>(gpuVertexBytes), StagingReleaseCallback,
                        vEnv));
    ib->setBuffer(*engine, filament::IndexBuffer::BufferDescriptor(iCopy, desc.indexBytes,
                                                                   StagingReleaseCallback, iEnv));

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

    if (ActivePendingUploadCount() >= kMaxPendingUploads) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateTexture2DAsync",
                                             "Pending upload queue is full.");
    }
    if (maxPerFrameUploadBytes_ == 0) {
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
        if (tightRowBytes > maxPerFrameUploadBytes_) {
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
    if (auto budget = ReserveGpuBudget(totalBytes, /*checkFrameBudget=*/false); !budget) {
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
        uploadTickets_.reserve(uploadTickets_.size() + 1);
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
                std::max<std::uint64_t>(1u, maxPerFrameUploadBytes_ / tightRowBytes));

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
    ticketSlot.pendingCpuBytes = totalBytes;
    ticketSlot.isMesh = false;
    ticketSlot.resourceIndex = slotIdx;
    ticketSlot.resourceGeneration = gen;
    ticketSlot.callbackState = std::move(cbState);
    ticketSlot.pendingSteps = std::move(steps);
    uploadTickets_.push_back(std::move(ticketSlot));

    uploadingBytes_ += totalBytes;
    cpuUploadCopyBytes_ += totalBytes;
    if (cpuUploadCopyBytes_ > peakCpuUploadCopyBytes_) {
        peakCpuUploadCopyBytes_ = cpuUploadCopyBytes_;
    }
    ++activeResourceCount_;
    RecomputeAllocated();

    // Advance FIFO scheduler immediately with remaining per-frame allowance.
    PumpPendingUploads();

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
    for (auto& t : uploadTickets_) {
        if (t.active && !t.isMesh && t.resourceIndex == texture.Index() &&
            t.resourceGeneration == texture.Generation()) {
            DropPendingSteps(t);
            t.cancelled = true;
            if (t.callbackState) {
                t.callbackState->cancelled.store(true, std::memory_order_release);
                if (t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0) {
                    pendingUpload = t.callbackState;
                }
            }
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
    return CreateMaterialInstance(matTemplate, params, paramCount,
                                  RenderBackend::MaterialInstanceOptions{}, outInstance);
}

Core::RuntimeResult FilamentResourceManager::CreateMaterialInstance(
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

Core::RuntimeResult FilamentResourceManager::CreateEnvironmentAsync(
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
    if (ActivePendingUploadCount() >= kMaxPendingUploads) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.CreateEnvironmentAsync",
                                             "Pending upload queue capacity reached.");
    }
    if (maxPerFrameUploadBytes_ == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentResourceManager.FrameUploadBudget",
                                             "Per-frame upload budget is zero.");
    }

    // Calculate total GPU cubemap bytes and verify every face fits the per-frame ceiling.
    std::uint64_t totalBytes = 0;
    for (std::uint32_t mip = 0; mip < desc.iblMipCount; ++mip) {
        const std::uint32_t dim = std::max<std::uint32_t>(1u, desc.iblSize >> mip);
        const std::uint64_t faceTightRow = std::uint64_t(dim) * 4ULL;
        const std::uint64_t faceBytes = faceTightRow * dim;
        if (faceBytes > maxPerFrameUploadBytes_) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.FrameUploadBudget",
                                                 "IBL cubemap face exceeds per-frame upload cap.");
        }
        for (std::uint32_t face = 0; face < 6u; ++face) {
            const auto& f = desc.iblFaceMips[mip * 6u + face];
            const std::uint32_t srcRow = f.rowBytes == 0 ? static_cast<std::uint32_t>(faceTightRow)
                                                         : f.rowBytes;
            if (!f.data || srcRow < faceTightRow ||
                f.byteSize < std::uint64_t(srcRow) * dim) {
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
    if (skyFaceBytes > maxPerFrameUploadBytes_) {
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

    if (const auto budget = ReserveGpuBudget(totalBytes, false); !budget) {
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
    try {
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

    const std::uint32_t generation = nextGeneration_++;
    auto& slot = environments_[slotIndex];
    slot.active = true;
    slot.generation = generation;
    slot.iblTexture = iblTex;
    slot.skyboxTexture = skyTex;
    slot.indirectLight = indirectLight;
    slot.skybox = skybox;
    slot.defaultIntensityLux = desc.defaultIntensityLux;
    slot.gpuBytes = totalBytes;
    slot.resident = false;

    const std::uint64_t serial = nextTicketSerial_++;
    auto cb = std::make_shared<UploadCallbackState>();
    cb->remainingBuffers.store(0, std::memory_order_release);
    cb->cpuBytes = 0;

    UploadTicketSlot ticketSlot{};
    ticketSlot.active = true;
    ticketSlot.serial = serial;
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.pendingCpuBytes = totalCpuBytes;
    ticketSlot.isMesh = false;
    ticketSlot.isEnvironment = true;
    ticketSlot.resourceIndex = slotIndex;
    ticketSlot.resourceGeneration = generation;
    ticketSlot.callbackState = cb;
    ticketSlot.pendingSteps = std::move(steps);
    uploadTickets_.push_back(std::move(ticketSlot));

    uploadingBytes_ += totalBytes;
    cpuUploadCopyBytes_ += totalCpuBytes;
    if (cpuUploadCopyBytes_ > peakCpuUploadCopyBytes_) {
        peakCpuUploadCopyBytes_ = cpuUploadCopyBytes_;
    }
    ++activeResourceCount_;
    RecomputeAllocated();

    PumpPendingUploads();

    outEnvironment = RenderBackend::EnvironmentHandle{slotIndex, generation, device_.DeviceEpoch()};
    outTicket = RenderBackend::UploadTicket{device_.DeviceEpoch(), serial};
    return Core::RuntimeResult::Success();
}

void FilamentResourceManager::DestroyEnvironment(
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

    if (slot.resident) {
        if (residentBytes_ >= slot.gpuBytes)
            residentBytes_ -= slot.gpuBytes;
        else
            residentBytes_ = 0;
    } else {
        if (uploadingBytes_ >= slot.gpuBytes)
            uploadingBytes_ -= slot.gpuBytes;
        else
            uploadingBytes_ = 0;
    }
    retiringBytes_ += slot.gpuBytes;
    if (activeResourceCount_ > 0)
        --activeResourceCount_;

    std::shared_ptr<UploadCallbackState> pendingCb;
    for (auto& t : uploadTickets_) {
        if (t.active && t.isEnvironment && t.resourceIndex == environment.Index() &&
            t.resourceGeneration == environment.Generation()) {
            DropPendingSteps(t);
            t.cancelled = true;
            if (t.callbackState) {
                t.callbackState->cancelled.store(true, std::memory_order_release);
                pendingCb = t.callbackState;
            }
            break;
        }
    }

    if (slot.indirectLight) {
        retiredResources_.push_back(
            {RetiredKind::IndirectLight, slot.indirectLight, submittedSerial_, 0, {}, nullptr});
    }
    if (slot.skybox) {
        retiredResources_.push_back(
            {RetiredKind::Skybox, slot.skybox, submittedSerial_, 0, {}, nullptr});
    }
    if (slot.iblTexture) {
        retiredResources_.push_back(
            {RetiredKind::Texture, slot.iblTexture, submittedSerial_, slot.gpuBytes, pendingCb,
             nullptr});
    }
    if (slot.skyboxTexture) {
        retiredResources_.push_back(
            {RetiredKind::Texture, slot.skyboxTexture, submittedSerial_, 0, pendingCb, nullptr});
    }

    slot = {};
    RecomputeAllocated();
    PollFences();
}

bool FilamentResourceManager::ResolveEnvironment(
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

Core::RuntimeResult FilamentResourceManager::PollUpload(RenderBackend::UploadTicket ticket,
                                                        RenderBackend::UploadStatus& outStatus) {
    if (!ticket.IsValid() || ticket.deviceEpoch != device_.DeviceEpoch()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentResourceManager.PollUpload",
                                             "Invalid or wrong-epoch UploadTicket.");
    }
    PumpPendingUploads();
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
        const bool buffersDone =
            !slot.callbackState ||
            slot.callbackState->remainingBuffers.load(std::memory_order_acquire) == 0;
        if (!buffersDone) {
            // In NOOP/Vulkan, nudge the command stream so staging callbacks can retire.
            if (auto* engine = device_.Engine()) {
                engine->flush();
            }
        }
        const bool finishedNow =
            slot.pendingSteps.empty() &&
            (!slot.callbackState ||
             slot.callbackState->remainingBuffers.load(std::memory_order_acquire) == 0);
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
            } else if (slot.isEnvironment && slot.resourceIndex < kMaxEnvironments &&
                       environments_[slot.resourceIndex].active &&
                       environments_[slot.resourceIndex].generation == slot.resourceGeneration) {
                environments_[slot.resourceIndex].resident = true;
                if (uploadingBytes_ >= slot.gpuBytes)
                    uploadingBytes_ -= slot.gpuBytes;
                else
                    uploadingBytes_ = 0;
                residentBytes_ += slot.gpuBytes;
            } else if (!slot.isMesh && !slot.isEnvironment && slot.resourceIndex < kMaxTextures &&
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
        DropPendingSteps(slot);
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
        DropPendingSteps(*it);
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
    case RetiredKind::IndirectLight:
        engine->destroy(static_cast<filament::IndirectLight*>(entry.nativePtr));
        break;
    case RetiredKind::Skybox:
        engine->destroy(static_cast<filament::Skybox*>(entry.nativePtr));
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

    auto isDependentFirstPass = [](RetiredKind kind) noexcept {
        return kind == RetiredKind::MaterialInstance || kind == RetiredKind::IndirectLight ||
               kind == RetiredKind::Skybox;
    };

    // Pass 1: destroy MaterialInstances / IndirectLight / Skybox before Templates / Buffers / Textures.
    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (isDependentFirstPass(it->kind) && canRetire(*it)) {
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
        if (!isDependentFirstPass(it->kind) && canRetire(*it) &&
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
        if (it->kind == RetiredKind::MaterialInstance || it->kind == RetiredKind::IndirectLight ||
            it->kind == RetiredKind::Skybox) {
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
        // Exact teardown order: instances -> environments -> meshes -> textures -> templates.
        for (auto& slot : instances_) {
            if (slot.active && slot.instance) {
                engine->destroy(slot.instance);
            }
            slot = {};
        }
        for (auto& slot : environments_) {
            if (slot.active) {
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
        for (auto& slot : environments_)
            slot = {};
        for (auto& slot : meshes_)
            slot = {};
        for (auto& slot : textures_)
            slot = {};
        for (auto& slot : templates_)
            slot = {};
    }

    DestroyFallbackTextures(engine);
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
