#pragma once

#include "RenderBackendTypes.h"
#include "RuntimeResult.h"

#include <cassert>
#include <cstdint>

namespace JetEngine::FilamentBackend::Private {

// Explicit GPU & staging budget ledger.
// Invariant: allocatedBytes_ == uploadingBytes_ + residentBytes_ + retiringBytes_
// so retiringBytes_ is strictly a subset of allocatedBytes_ (never double-counted).
class FilamentBudgetGuard final {
public:
    void SetBudgetLimits(std::uint64_t maxGpuBytes, std::uint64_t maxRetiringBytes,
                         std::uint64_t maxPerFrameUploadBytes) noexcept {
        maxGpuBytes_ = maxGpuBytes;
        maxRetiringBytes_ = maxRetiringBytes;
        maxPerFrameUploadBytes_ = maxPerFrameUploadBytes;
        customPerFrameBudget_ = true;
    }

    void ApplyQualityProfile(RenderBackend::RenderQualityProfile profile) noexcept {
        if (!customPerFrameBudget_) {
            maxPerFrameUploadBytes_ =
                (profile == RenderBackend::RenderQualityProfile::MobileDefault)
                    ? (4ULL * 1024 * 1024)
                    : (8ULL * 1024 * 1024);
        }
    }

    void RecomputeAllocated() noexcept {
        allocatedBytes_ = uploadingBytes_ + residentBytes_ + retiringBytes_;
        if (allocatedBytes_ > peakAllocatedBytes_) {
            peakAllocatedBytes_ = allocatedBytes_;
        }
        if (retiringBytes_ > peakRetiringBytes_) {
            peakRetiringBytes_ = retiringBytes_;
        }
    }

    [[nodiscard]] Core::RuntimeResult TryReserve(std::uint64_t bytes,
                                                 bool checkFrameBudget = true) const noexcept {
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

    [[nodiscard]] Core::RuntimeResult TryReserveTemplate(std::uint64_t byteSize) const noexcept {
        if (byteSize > maxGpuBytes_ || allocatedBytes_ > maxGpuBytes_ - byteSize) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "FilamentResourceManager.CreateMaterialTemplate",
                                                 "GPU asset allocation pool capacity exceeded.");
        }
        return Core::RuntimeResult::Success();
    }

    void AccountUploadStarted(std::uint64_t gpuBytes, std::uint64_t cpuBytes,
                              std::uint64_t immediateFrameBytes) noexcept {
        uploadingBytes_ += gpuBytes;
        uploadBytesThisFrame_ += immediateFrameBytes;
        cpuUploadCopyBytes_ += cpuBytes;
        if (cpuUploadCopyBytes_ > peakCpuUploadCopyBytes_) {
            peakCpuUploadCopyBytes_ = cpuUploadCopyBytes_;
        }
        ++activeResourceCount_;
        RecomputeAllocated();
    }

    void AccountResidentDirect(std::uint64_t gpuBytes) noexcept {
        residentBytes_ += gpuBytes;
        ++activeResourceCount_;
        RecomputeAllocated();
    }

    void AccountActiveResourceAdded() noexcept {
        ++activeResourceCount_;
    }

    void AccountActiveResourceRemoved() noexcept {
        if (activeResourceCount_ > 0) {
            --activeResourceCount_;
        }
    }

    void AccountUploadCompleted(std::uint64_t gpuBytes) noexcept {
        assert(uploadingBytes_ >= gpuBytes && "FilamentBudgetGuard uploadingBytes_ underflow");
        if (uploadingBytes_ >= gpuBytes) {
            uploadingBytes_ -= gpuBytes;
        } else {
            uploadingBytes_ = 0;
        }
        residentBytes_ += gpuBytes;
        RecomputeAllocated();
    }

    void AccountResourceRetired(std::uint64_t gpuBytes, bool wasResident) noexcept {
        if (wasResident) {
            assert(residentBytes_ >= gpuBytes && "FilamentBudgetGuard residentBytes_ underflow");
            if (residentBytes_ >= gpuBytes) {
                residentBytes_ -= gpuBytes;
            } else {
                residentBytes_ = 0;
            }
        } else {
            assert(uploadingBytes_ >= gpuBytes && "FilamentBudgetGuard uploadingBytes_ underflow");
            if (uploadingBytes_ >= gpuBytes) {
                uploadingBytes_ -= gpuBytes;
            } else {
                uploadingBytes_ = 0;
            }
        }
        retiringBytes_ += gpuBytes;
        AccountActiveResourceRemoved();
        RecomputeAllocated();
    }

    void AccountRetiringFreed(std::uint64_t gpuBytes) noexcept {
        assert(retiringBytes_ >= gpuBytes && "FilamentBudgetGuard retiringBytes_ underflow");
        if (retiringBytes_ >= gpuBytes) {
            retiringBytes_ -= gpuBytes;
        } else {
            retiringBytes_ = 0;
        }
    }

    void AccountCpuUploadFreed(std::uint64_t cpuBytes) noexcept {
        if (cpuUploadCopyBytes_ >= cpuBytes) {
            cpuUploadCopyBytes_ -= cpuBytes;
        } else {
            cpuUploadCopyBytes_ = 0;
        }
    }

    void ResetFrameUploadBytes() noexcept {
        uploadBytesThisFrame_ = 0;
    }

    void AddFrameUploadBytes(std::uint64_t bytes) noexcept {
        uploadBytesThisFrame_ += bytes;
    }

    [[nodiscard]] bool FitsFrameUploadBudget(std::uint64_t bytes) const noexcept {
        return uploadBytesThisFrame_ <= maxPerFrameUploadBytes_ &&
               bytes <= maxPerFrameUploadBytes_ - uploadBytesThisFrame_;
    }

    [[nodiscard]] std::uint32_t NextGeneration() noexcept {
        const std::uint32_t gen = nextGeneration_++;
        if (nextGeneration_ == 0) {
            nextGeneration_ = 1;
        }
        return gen;
    }

    void ResetAllCounters() noexcept {
        uploadingBytes_ = 0;
        residentBytes_ = 0;
        retiringBytes_ = 0;
        allocatedBytes_ = 0;
        cpuUploadCopyBytes_ = 0;
        activeResourceCount_ = 0;
    }

    void FillStats(RenderBackend::RenderResourceStats& outStats) const noexcept {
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
        outStats.resources = activeResourceCount_;
    }

    [[nodiscard]] std::uint64_t MaxGpuBytes() const noexcept {
        return maxGpuBytes_;
    }
    [[nodiscard]] std::uint64_t MaxPerFrameUploadBytes() const noexcept {
        return maxPerFrameUploadBytes_;
    }

private:
    std::uint32_t nextGeneration_ = 1;

    std::uint64_t maxGpuBytes_ = 256ULL * 1024 * 1024;
    std::uint64_t maxRetiringBytes_ = 64ULL * 1024 * 1024;
    std::uint64_t maxPerFrameUploadBytes_ = 8ULL * 1024 * 1024;
    bool customPerFrameBudget_ = false;

    std::uint64_t allocatedBytes_ = 0;
    std::uint64_t residentBytes_ = 0;
    std::uint64_t uploadingBytes_ = 0;
    std::uint64_t retiringBytes_ = 0;
    std::uint64_t peakAllocatedBytes_ = 0;
    std::uint64_t peakRetiringBytes_ = 0;
    std::uint64_t uploadBytesThisFrame_ = 0;
    std::uint64_t cpuUploadCopyBytes_ = 0;
    std::uint64_t peakCpuUploadCopyBytes_ = 0;
    std::uint32_t activeResourceCount_ = 0;
};

} // namespace JetEngine::FilamentBackend::Private
