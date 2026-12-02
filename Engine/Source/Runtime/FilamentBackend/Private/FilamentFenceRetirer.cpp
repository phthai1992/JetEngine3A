#include "FilamentFenceRetirer.h"

#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/MaterialInstance.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>
#include <filament/VertexBuffer.h>

#include <algorithm>

namespace JetEngine::FilamentBackend::Private {

void FilamentFenceRetirer::TrackSubmissionFence(std::uint64_t submissionSerial,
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

void FilamentFenceRetirer::DestroyRetiredEntry(const RetiredResource& entry) const noexcept {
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

bool FilamentFenceRetirer::HasLiveInstancesForMaterial(const void* materialPtr) const noexcept {
    if (!materialPtr)
        return false;
    if (hasLiveInstancesFn_ && hasLiveInstancesFn_(materialPtr)) {
        return true;
    }
    for (const auto& entry : retiredResources_) {
        if (entry.kind == RetiredKind::MaterialInstance && entry.parentMaterial == materialPtr) {
            return true;
        }
    }
    return false;
}

void FilamentFenceRetirer::PollFences() noexcept {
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

    scheduler_.ReapOrphanedUploads(false);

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
            budget_.AccountRetiringFreed(it->gpuBytes);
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
            budget_.AccountRetiringFreed(it->gpuBytes);
            it = retiredResources_.erase(it);
        } else {
            ++it;
        }
    }
    budget_.RecomputeAllocated();
}

void FilamentFenceRetirer::DrainAllRetired() noexcept {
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

    scheduler_.ReapOrphanedUploads(deviceLost);

    for (auto it = retiredResources_.begin(); it != retiredResources_.end();) {
        if (it->kind == RetiredKind::MaterialInstance || it->kind == RetiredKind::IndirectLight ||
            it->kind == RetiredKind::Skybox) {
            DestroyRetiredEntry(*it);
            budget_.AccountRetiringFreed(it->gpuBytes);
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
        budget_.AccountRetiringFreed(it->gpuBytes);
        it = retiredResources_.erase(it);
    }
    budget_.RecomputeAllocated();
}

} // namespace JetEngine::FilamentBackend::Private
