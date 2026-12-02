#include "FilamentMeshPool.h"

#include "FilamentMathBridge.h"

#include <backend/BufferDescriptor.h>
#include <math/mat3.h>
#include <math/norm.h>

#include <cmath>
#include <cstring>

namespace JetEngine::FilamentBackend::Private {
namespace {

struct PackedPbrVertex final {
    float pos[3];
    std::int16_t tangentQuat[4];
    float uv[2];
};
static_assert(sizeof(PackedPbrVertex) == 28);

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

} // namespace

Core::RuntimeResult FilamentMeshPool::CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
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
    if (scheduler_.ActivePendingUploadCount() >= FilamentUploadScheduler::kMaxPendingUploads) {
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
    retirer_.PollFences();
    if (auto budget = budget_.TryReserve(totalBytes, /*checkFrameBudget=*/true); !budget) {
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
        scheduler_.ReserveTicketCapacity();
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

    const std::uint32_t gen = budget_.NextGeneration();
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
    ticketSlot.gpuBytes = totalBytes;
    ticketSlot.targetKind = UploadTargetKind::Mesh;
    ticketSlot.resourceIndex = slotIdx;
    ticketSlot.resourceGeneration = gen;
    ticketSlot.callbackState = std::move(cbState);
    outTicket = scheduler_.EnqueueTicket(std::move(ticketSlot));

    budget_.AccountUploadStarted(totalBytes, totalBytes, totalBytes);

    outMesh = RenderBackend::MeshHandle{slotIdx, gen, device_.DeviceEpoch()};
    return Core::RuntimeResult::Success();
}

void FilamentMeshPool::DestroyMesh(RenderBackend::MeshHandle mesh) noexcept {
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
    budget_.AccountResourceRetired(bytes, slot.resident);

    auto pendingUpload = scheduler_.FindOrCancelForDestroy(UploadTargetKind::Mesh, mesh.Index(),
                                                           mesh.Generation(), false);

    if (slot.vb) {
        retirer_.EnqueueRetired(
            {RetiredKind::VertexBuffer, slot.vb, retirer_.SubmittedSerial(), bytes, pendingUpload});
    }
    if (slot.ib) {
        retirer_.EnqueueRetired({RetiredKind::IndexBuffer, slot.ib, retirer_.SubmittedSerial(), 0,
                                 std::move(pendingUpload)});
    }

    slot = {};
    retirer_.PollFences();
}

bool FilamentMeshPool::ResolveMesh(RenderBackend::MeshHandle handle,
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

bool FilamentMeshPool::MarkResident(std::uint32_t index, std::uint32_t generation) noexcept {
    if (index >= kMaxMeshes || !meshes_[index].active || meshes_[index].generation != generation) {
        return false;
    }
    meshes_[index].resident = true;
    return true;
}

void FilamentMeshPool::DestroyAllForShutdown(filament::Engine* engine) noexcept {
    for (auto& slot : meshes_) {
        if (engine && slot.active) {
            if (slot.vb)
                engine->destroy(slot.vb);
            if (slot.ib)
                engine->destroy(slot.ib);
        }
        slot = {};
    }
}

} // namespace JetEngine::FilamentBackend::Private
