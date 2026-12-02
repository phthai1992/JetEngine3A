#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "FilamentUploadScheduler.h"

#include <filament/Fence.h>
#include <filament/Material.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace JetEngine::FilamentBackend::Private {

enum class RetiredKind : std::uint8_t {
    VertexBuffer,
    IndexBuffer,
    Texture,
    MaterialTemplate,
    MaterialInstance,
    IndirectLight,
    Skybox,
};

struct RetiredResource final {
    RetiredKind kind = RetiredKind::VertexBuffer;
    void* nativePtr = nullptr;
    std::uint64_t retireSerial = 0;
    std::uint64_t gpuBytes = 0;
    std::shared_ptr<UploadCallbackState> pendingUpload;
    filament::Material* parentMaterial = nullptr;
};

struct PendingFence final {
    std::uint64_t serial = 0;
    filament::Fence* fence = nullptr;
};

class FilamentFenceRetirer final {
public:
    FilamentFenceRetirer(FilamentDevice& device, FilamentBudgetGuard& budget,
                         FilamentUploadScheduler& scheduler) noexcept
        : device_(device), budget_(budget), scheduler_(scheduler) {
        retiredResources_.reserve(256);
    }

    void SetHasLiveInstancesCallback(std::function<bool(const void*)> fn) noexcept {
        hasLiveInstancesFn_ = std::move(fn);
    }

    void EnqueueRetired(RetiredResource entry) {
        retiredResources_.push_back(std::move(entry));
    }

    void TrackSubmissionFence(std::uint64_t submissionSerial, filament::Fence* fence);
    void PollFences() noexcept;
    void DrainAllRetired() noexcept;

    [[nodiscard]] std::uint64_t SubmittedSerial() const noexcept {
        return submittedSerial_;
    }
    [[nodiscard]] std::uint64_t CompletedSerial() const noexcept {
        return completedSerial_;
    }

private:
    void DestroyRetiredEntry(const RetiredResource& entry) const noexcept;
    [[nodiscard]] bool HasLiveInstancesForMaterial(const void* materialPtr) const noexcept;

    FilamentDevice& device_;
    FilamentBudgetGuard& budget_;
    FilamentUploadScheduler& scheduler_;
    std::vector<RetiredResource> retiredResources_;
    std::vector<PendingFence> pendingFences_;
    std::uint64_t submittedSerial_ = 0;
    std::uint64_t completedSerial_ = 0;
    std::function<bool(const void*)> hasLiveInstancesFn_;
};

} // namespace JetEngine::FilamentBackend::Private
