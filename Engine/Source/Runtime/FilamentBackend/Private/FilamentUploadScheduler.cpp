#include "FilamentUploadScheduler.h"

#include <backend/PixelBufferDescriptor.h>

#include <new>

namespace JetEngine::FilamentBackend::Private {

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

std::uint32_t FilamentUploadScheduler::ActivePendingUploadCount() const noexcept {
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

void FilamentUploadScheduler::DropPendingSteps(UploadTicketSlot& slot) noexcept {
    if (slot.pendingCpuBytes > 0) {
        budget_.AccountCpuUploadFreed(slot.pendingCpuBytes);
        slot.pendingCpuBytes = 0;
    }
    slot.pendingSteps.clear();
}

void FilamentUploadScheduler::PumpPendingUploads() noexcept {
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
            if (!budget_.FitsFrameUploadBudget(step.byteSize)) {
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
            budget_.AddFrameUploadBytes(step.byteSize);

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

RenderBackend::UploadTicket FilamentUploadScheduler::EnqueueTicket(UploadTicketSlot&& slot) {
    slot.active = true;
    slot.serial = nextTicketSerial_++;
    const std::uint64_t serial = slot.serial;
    uploadTickets_.push_back(std::move(slot));
    return RenderBackend::UploadTicket{device_.DeviceEpoch(), serial};
}

std::shared_ptr<UploadCallbackState> FilamentUploadScheduler::FindOrCancelForDestroy(
    UploadTargetKind targetKind, std::uint32_t resourceIndex, std::uint32_t resourceGeneration,
    bool cancelAndDropSteps) noexcept {
    for (auto& t : uploadTickets_) {
        if (!t.active || t.targetKind != targetKind || t.resourceIndex != resourceIndex ||
            t.resourceGeneration != resourceGeneration) {
            continue;
        }
        if (cancelAndDropSteps) {
            DropPendingSteps(t);
            t.cancelled = true;
            if (t.callbackState) {
                t.callbackState->cancelled.store(true, std::memory_order_release);
                if (targetKind == UploadTargetKind::Environment ||
                    t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0) {
                    return t.callbackState;
                }
            }
        } else if (t.callbackState &&
                   t.callbackState->remainingBuffers.load(std::memory_order_acquire) > 0) {
            return t.callbackState;
        }
        break;
    }
    return {};
}

Core::RuntimeResult FilamentUploadScheduler::PollUpload(RenderBackend::UploadTicket ticket,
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
                    budget_.AccountCpuUploadFreed(slot.callbackState->cpuBytes);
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
            if (markResidentFn_ &&
                markResidentFn_(slot.targetKind, slot.resourceIndex, slot.resourceGeneration)) {
                budget_.AccountUploadCompleted(slot.gpuBytes);
            }
            if (!slot.accountedCpu && slot.callbackState) {
                slot.accountedCpu = true;
                budget_.AccountCpuUploadFreed(slot.callbackState->cpuBytes);
            }
            budget_.RecomputeAllocated();
        }
        outStatus.state = RenderBackend::UploadState::Completed;
        outStatus.result = Core::RuntimeResult::Success();
        return Core::RuntimeResult::Success();
    }
    return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                         "FilamentResourceManager.PollUpload",
                                         "UploadTicket not found.");
}

Core::RuntimeResult FilamentUploadScheduler::CancelUpload(RenderBackend::UploadTicket ticket) {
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

Core::RuntimeResult FilamentUploadScheduler::ReleaseUpload(RenderBackend::UploadTicket ticket) {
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
                budget_.AccountCpuUploadFreed(it->callbackState->cpuBytes);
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

void FilamentUploadScheduler::ReapOrphanedUploads(bool forceAll) noexcept {
    for (auto it = orphanedUploads_.begin(); it != orphanedUploads_.end();) {
        if (forceAll || !*it || (*it)->remainingBuffers.load(std::memory_order_acquire) == 0) {
            if (*it) {
                budget_.AccountCpuUploadFreed((*it)->cpuBytes);
            }
            it = orphanedUploads_.erase(it);
        } else {
            ++it;
        }
    }
}

void FilamentUploadScheduler::ClearAllForShutdown() noexcept {
    uploadTickets_.clear();
    orphanedUploads_.clear();
}

} // namespace JetEngine::FilamentBackend::Private
