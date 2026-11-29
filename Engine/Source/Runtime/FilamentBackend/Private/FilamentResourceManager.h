#pragma once

#include "FilamentDevice.h"
#include "IRenderResourceService.h"

#include <filament/Box.h>
#include <filament/Fence.h>
#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Texture.h>
#include <filament/VertexBuffer.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace JetEngine::FilamentBackend::Private {

struct ResolvedMeshRecord final {
    filament::VertexBuffer* vertexBuffer = nullptr;
    filament::IndexBuffer* indexBuffer = nullptr;
    filament::Box bounds{};
    std::array<RenderBackend::MeshSectionRange, RenderBackend::kMaxMeshSections> sections{};
    std::uint32_t sectionCount = 0;
};

class FilamentResourceManager final : public RenderBackend::IRenderResourceService {
public:
    explicit FilamentResourceManager(FilamentDevice& device) noexcept;
    ~FilamentResourceManager() override;

    FilamentResourceManager(const FilamentResourceManager&) = delete;
    FilamentResourceManager& operator=(const FilamentResourceManager&) = delete;

    // IRenderResourceService
    [[nodiscard]] std::uint64_t DeviceEpoch() const noexcept override {
        return device_.DeviceEpoch();
    }
    [[nodiscard]] RenderBackend::RenderCapabilities Capabilities() const noexcept override;

    Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                        RenderBackend::MeshHandle& outMesh,
                                        RenderBackend::UploadTicket& outTicket) override;
    void DestroyMesh(RenderBackend::MeshHandle mesh) noexcept override;

    Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                             RenderBackend::TextureHandle& outTexture,
                                             RenderBackend::UploadTicket& outTicket) override;
    void DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept override;

    Core::RuntimeResult CreateMaterialTemplate(const std::uint8_t* filamatBytes,
                                               std::size_t byteSize,
                                               RenderBackend::MaterialTemplateHandle& outTemplate) override;
    void DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle matTemplate) noexcept override;

    Core::RuntimeResult CreateMaterialInstance(RenderBackend::MaterialTemplateHandle matTemplate,
                                               const RenderBackend::MaterialParamValue* params,
                                               std::size_t paramCount,
                                               RenderBackend::MaterialInstanceHandle& outInstance) override;
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle instance) noexcept override;

    Core::RuntimeResult PollUpload(RenderBackend::UploadTicket ticket,
                                   RenderBackend::UploadStatus& outStatus) override;
    Core::RuntimeResult CancelUpload(RenderBackend::UploadTicket ticket) override;
    Core::RuntimeResult ReleaseUpload(RenderBackend::UploadTicket ticket) override;

    [[nodiscard]] std::uint64_t CompletedSubmissionSerial() const noexcept override {
        return completedSerial_;
    }

    // Internal hooks for FilamentSceneSync, FilamentDevice, FilamentDiagnostics.
    [[nodiscard]] bool ResolveMesh(RenderBackend::MeshHandle handle,
                                   ResolvedMeshRecord& outRecord) const noexcept;
    [[nodiscard]] filament::MaterialInstance* ResolveMaterialInstance(
        RenderBackend::MaterialInstanceHandle handle) const noexcept;

    void BeginFrameBudget() noexcept { uploadBytesThisFrame_ = 0; }
    void TrackSubmissionFence(std::uint64_t submissionSerial, filament::Fence* fence);
    void PollFences() noexcept;
    void DrainAllRetired() noexcept;
    void DestroyAllForShutdown() noexcept;

    void FillResourceStats(RenderBackend::RenderResourceStats& outStats) const noexcept;
    void SetBudgetLimits(std::uint64_t maxGpuBytes, std::uint64_t maxRetiringBytes,
                         std::uint64_t maxPerFrameUploadBytes) noexcept;
    void SetInvalidationCallbacks(
        std::function<void(RenderBackend::MeshHandle)> onDestroyMesh,
        std::function<void(RenderBackend::MaterialInstanceHandle)> onDestroyMaterialInstance) {
        onDestroyMesh_ = std::move(onDestroyMesh);
        onDestroyMaterialInstance_ = std::move(onDestroyMaterialInstance);
    }

    // Self-contained atomic state shared with Filament BufferDescriptor /
    // PixelBufferDescriptor release callbacks. Callbacks touch ONLY this struct
    // and never touch FilamentResourceManager tables.
    struct UploadCallbackState final {
        std::atomic<std::uint32_t> remainingBuffers{0};
        std::atomic<bool> cancelled{false};
        std::uint64_t cpuBytes = 0;
    };

private:
    static constexpr std::uint32_t kMaxMeshes = 256;
    static constexpr std::uint32_t kMaxTextures = 256;
    static constexpr std::uint32_t kMaxTemplates = 64;
    static constexpr std::uint32_t kMaxInstances = 256;

    struct MeshSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::VertexBuffer* vb = nullptr;
        filament::IndexBuffer* ib = nullptr;
        filament::Box bounds{};
        std::array<RenderBackend::MeshSectionRange, RenderBackend::kMaxMeshSections> sections{};
        std::uint32_t sectionCount = 0;
        std::uint64_t gpuBytes = 0;
        bool resident = false;
    };

    struct TextureSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::Texture* texture = nullptr;
        std::uint64_t gpuBytes = 0;
        bool resident = false;
    };

    struct MaterialTemplateSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::Material* material = nullptr;
        std::uint64_t gpuBytes = 0;
    };

    struct MaterialInstanceSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::MaterialInstance* instance = nullptr;
        filament::Material* parentMaterial = nullptr;
    };

    struct UploadTicketSlot final {
        bool active = false;
        std::uint64_t serial = 0;
        std::uint64_t gpuBytes = 0;
        bool isMesh = false;
        std::uint32_t resourceIndex = 0;
        std::uint32_t resourceGeneration = 0;
        bool accountedResident = false;
        bool accountedCpu = false;
        bool cancelled = false;
        std::shared_ptr<UploadCallbackState> callbackState;
    };

    enum class RetiredKind : std::uint8_t {
        VertexBuffer,
        IndexBuffer,
        Texture,
        MaterialTemplate,
        MaterialInstance,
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

    Core::RuntimeResult ReserveGpuBudget(std::uint64_t bytes) noexcept;
    void DestroyRetiredEntry(const RetiredResource& entry) noexcept;
    [[nodiscard]] bool HasLiveInstancesForMaterial(const void* materialPtr) const noexcept;
    void RecomputeAllocated() noexcept;

    FilamentDevice& device_;

    std::array<MeshSlot, kMaxMeshes> meshes_{};
    std::array<TextureSlot, kMaxTextures> textures_{};
    std::array<MaterialTemplateSlot, kMaxTemplates> templates_{};
    std::array<MaterialInstanceSlot, kMaxInstances> instances_{};
    std::vector<UploadTicketSlot> uploadTickets_;
    std::vector<std::shared_ptr<UploadCallbackState>> orphanedUploads_;
    std::vector<RetiredResource> retiredResources_;
    std::vector<PendingFence> pendingFences_;

    std::uint32_t nextGeneration_ = 1;
    std::uint64_t nextTicketSerial_ = 1;
    std::uint64_t submittedSerial_ = 0;
    std::uint64_t completedSerial_ = 0;

    // Explicit GPU & staging budget ledger.
    // Invariant: allocatedBytes_ == uploadingBytes_ + residentBytes_ + retiringBytes_
    // so retiringBytes_ is strictly a subset of allocatedBytes_ (never double-counted).
    std::uint64_t maxGpuBytes_ = 256ULL * 1024 * 1024;
    std::uint64_t maxRetiringBytes_ = 64ULL * 1024 * 1024;
    std::uint64_t maxPerFrameUploadBytes_ = 8ULL * 1024 * 1024;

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
    std::function<void(RenderBackend::MeshHandle)> onDestroyMesh_;
    std::function<void(RenderBackend::MaterialInstanceHandle)> onDestroyMaterialInstance_;
};

} // namespace JetEngine::FilamentBackend::Private
