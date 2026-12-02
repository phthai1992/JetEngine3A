#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "IRenderUploadService.h"

#include <filament/Texture.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <vector>

namespace JetEngine::FilamentBackend::Private {

// Self-contained atomic state shared with Filament BufferDescriptor /
// PixelBufferDescriptor release callbacks. Callbacks touch ONLY this struct
// and never touch FilamentResourceManager tables.
struct UploadCallbackState final {
    std::atomic<std::uint32_t> remainingBuffers{0};
    std::atomic<bool> cancelled{false};
    std::uint64_t cpuBytes = 0;
};

struct StagingBufferEnvelope final {
    std::uint8_t* data = nullptr;
    std::shared_ptr<UploadCallbackState> state;
};

void StagingReleaseCallback(void* buffer, size_t size, void* user);

enum class UploadStepKind : std::uint8_t {
    Texture2DRegion,
    CubemapFaceMip,
};

enum class UploadTargetKind : std::uint8_t {
    Mesh,
    Texture2D,
    Environment,
};

struct UploadStep final {
    UploadStepKind kind = UploadStepKind::Texture2DRegion;
    filament::Texture* texture = nullptr;
    std::uint32_t level = 0;
    std::uint32_t xOffset = 0;
    std::uint32_t yOffset = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t face = 0;
    std::size_t byteSize = 0;
    std::unique_ptr<std::uint8_t[]> pixels;

    UploadStep() = default;
    UploadStep(UploadStep&&) noexcept = default;
    UploadStep& operator=(UploadStep&&) noexcept = default;
    UploadStep(const UploadStep&) = delete;
    UploadStep& operator=(const UploadStep&) = delete;
};

struct UploadTicketSlot final {
    bool active = false;
    std::uint64_t serial = 0;
    std::uint64_t gpuBytes = 0;
    std::uint64_t pendingCpuBytes = 0;
    UploadTargetKind targetKind = UploadTargetKind::Mesh;
    std::uint32_t resourceIndex = 0;
    std::uint32_t resourceGeneration = 0;
    bool accountedResident = false;
    bool accountedCpu = false;
    bool cancelled = false;
    std::shared_ptr<UploadCallbackState> callbackState;
    std::deque<UploadStep> pendingSteps;

    UploadTicketSlot() = default;
    UploadTicketSlot(UploadTicketSlot&&) noexcept = default;
    UploadTicketSlot& operator=(UploadTicketSlot&&) noexcept = default;
    UploadTicketSlot(const UploadTicketSlot&) = delete;
    UploadTicketSlot& operator=(const UploadTicketSlot&) = delete;
};

class FilamentUploadScheduler final : public RenderBackend::IRenderUploadService {
public:
    static constexpr std::uint32_t kMaxPendingUploads = 64;

    FilamentUploadScheduler(FilamentDevice& device, FilamentBudgetGuard& budget) noexcept
        : device_(device), budget_(budget) {
    }

    // IRenderUploadService
    Core::RuntimeResult PollUpload(RenderBackend::UploadTicket ticket,
                                   RenderBackend::UploadStatus& outStatus) override;
    Core::RuntimeResult CancelUpload(RenderBackend::UploadTicket ticket) override;
    Core::RuntimeResult ReleaseUpload(RenderBackend::UploadTicket ticket) override;

    [[nodiscard]] std::uint64_t CompletedSubmissionSerial() const noexcept override {
        return completedSerialFn_ ? completedSerialFn_() : 0;
    }

    void SetQualityProfile(RenderBackend::RenderQualityProfile profile) noexcept override {
        qualityProfile_ = profile;
        budget_.ApplyQualityProfile(profile);
    }
    [[nodiscard]] RenderBackend::RenderQualityProfile QualityProfile() const noexcept override {
        return qualityProfile_;
    }

    // Internal hooks for pools and coordinator
    void SetCallbacks(std::function<std::uint64_t()> completedSerialFn,
                      std::function<bool(UploadTargetKind, std::uint32_t, std::uint32_t)>
                          markResidentFn) noexcept {
        completedSerialFn_ = std::move(completedSerialFn);
        markResidentFn_ = std::move(markResidentFn);
    }

    void BeginFrameBudget() noexcept {
        budget_.ResetFrameUploadBytes();
        PumpPendingUploads();
    }
    void PumpPendingUploads() noexcept;
    [[nodiscard]] std::uint32_t ActivePendingUploadCount() const noexcept;
    void ReserveTicketCapacity() {
        uploadTickets_.reserve(uploadTickets_.size() + 1);
    }
    [[nodiscard]] RenderBackend::UploadTicket EnqueueTicket(UploadTicketSlot&& slot);
    [[nodiscard]] std::shared_ptr<UploadCallbackState>
    FindOrCancelForDestroy(UploadTargetKind targetKind, std::uint32_t resourceIndex,
                           std::uint32_t resourceGeneration, bool cancelAndDropSteps) noexcept;
    void ReapOrphanedUploads(bool forceAll) noexcept;
    void ClearAllForShutdown() noexcept;
    [[nodiscard]] std::uint32_t PendingTicketCount() const noexcept {
        return static_cast<std::uint32_t>(uploadTickets_.size());
    }

private:
    void DropPendingSteps(UploadTicketSlot& slot) noexcept;

    FilamentDevice& device_;
    FilamentBudgetGuard& budget_;
    RenderBackend::RenderQualityProfile qualityProfile_ =
        RenderBackend::RenderQualityProfile::DesktopDefault;
    std::vector<UploadTicketSlot> uploadTickets_;
    std::vector<std::shared_ptr<UploadCallbackState>> orphanedUploads_;
    std::uint64_t nextTicketSerial_ = 1;
    std::function<std::uint64_t()> completedSerialFn_;
    std::function<bool(UploadTargetKind, std::uint32_t, std::uint32_t)> markResidentFn_;
};

} // namespace JetEngine::FilamentBackend::Private
