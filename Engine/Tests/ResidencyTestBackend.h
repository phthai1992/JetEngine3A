#pragma once

#include "IRenderBackend.h"
#include "TestFramework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace JetEngine::Tests {

// Full-capability headless test backend implementing all four RenderBackend ISP
// interfaces with strict LSP parity: device epoch, generation-checked handles,
// upload ticket lifecycle, deferred fence retirement, budget accounting, and
// captured RenderFrameView / RenderDrawItem records for assertions.
class ResidencyTestBackend final : public RenderBackend::IRenderBackend,
                                   public RenderBackend::IRenderDevice,
                                   public RenderBackend::IRenderResourceService,
                                   public RenderBackend::IRenderUploadService,
                                   public RenderBackend::ISceneSubmitter,
                                   public RenderBackend::IRenderDiagnostics {
public:
    struct CapturedDraw final {
        std::uint64_t objectId = 0;
        Math::Mat4 worldTransform = Math::Mat4::Identity();
        RenderBackend::MeshHandle mesh{};
        std::vector<RenderBackend::MaterialInstanceHandle> materials;
        std::vector<RenderBackend::MaterialParamValue> customParams;
    };

    struct CapturedMesh final {
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t indexStride = 2;
        std::uint32_t sectionCount = 0;
        std::array<float, 3> boundsMin{};
        std::array<float, 3> boundsMax{};
        std::uint64_t bytes = 0;
        bool alive = true;
    };

    std::uint32_t nextIndex = 1;
    std::uint32_t nextGen = 1;
    std::uint64_t nextTicket = 1;
    std::uint64_t epoch = 1;
    std::uint64_t submitted = 0;
    std::uint64_t completed = 0;
    unsigned uploadPolls = 0;
    unsigned released = 0;
    unsigned meshCreates = 0, meshDestroys = 0;
    unsigned textureCreates = 0, textureDestroys = 0;
    unsigned templateCreates = 0, templateDestroys = 0;
    unsigned instanceCreates = 0, instanceDestroys = 0;
    unsigned environmentCreates = 0, environmentDestroys = 0;
    bool holdUploads = false;
    bool failUploads = false;
    bool failMaterialTemplate = false;
    bool failMaterialInstance = false;
    bool submitReady = false;
    RenderBackend::DeviceHealth health = RenderBackend::DeviceHealth::Ready;
    std::uint64_t completionLag = 0;

    std::map<std::uint32_t, CapturedMesh> meshes;
    std::map<std::uint32_t, std::uint64_t> textures;
    std::map<std::uint32_t, std::uint32_t> templates;
    std::map<std::uint32_t, std::uint32_t> instances;
    std::map<std::uint32_t, std::uint64_t> environments;
    std::map<std::uint64_t, RenderBackend::UploadState> ticketStates;
    std::uint64_t allocatedBytes = 0;
    std::uint64_t retiringBytes = 0;
    std::uint64_t peakAllocatedBytes = 0;
    std::uint64_t maxPerFrameUploadBytes = 0;
    std::uint64_t uploadBytesThisFrame = 0;
    void BeginFrameBudget() noexcept {
        uploadBytesThisFrame = 0;
    }

    RenderBackend::RenderFrameView lastView{};
    std::vector<CapturedDraw> lastDraws;
    std::vector<RenderBackend::RenderLightItem> lastSubmittedLights;
    unsigned submitCount = 0;

    // IRenderBackend facade
    RenderBackend::IRenderDevice& Device() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return *this;
    }
    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return *this;
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return *this;
    }

    // IRenderDevice
    Core::RuntimeResult Initialize() override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult WaitIdle() override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "ResidencyTestBackend.WaitIdle");
        }
        if (submitReady)
            completed = submitted;
        return Core::RuntimeResult::Success();
    }
    void Shutdown() noexcept override {
        surfaceGeneration_ = 0;
    }
    std::uint64_t DeviceEpoch() const noexcept override {
        return epoch;
    }
    RenderBackend::DeviceHealth Health() const noexcept override {
        return health;
    }
    Core::RuntimeResult AttachNativeSurface(std::uintptr_t h) override {
        nativeSurface_ = h;
        return Core::RuntimeResult::Success();
    }
    void DetachNativeSurface() noexcept override {
        nativeSurface_ = 0;
    }
    Core::RuntimeResult LoadRenderSurface(RenderBackend::RenderSurfaceDesc& surface) override {
        if (!surface.HasDrawableExtent()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::SurfaceUnavailable,
                                                 "ResidencyTestBackend.LoadRenderSurface");
        }
        surfaceGeneration_ = surface.generation;
        surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {
        surfaceGeneration_ = 0;
    }

    // IRenderResourceService
    RenderBackend::RenderCapabilities Capabilities() const noexcept override {
        RenderBackend::RenderCapabilities cap{};
        cap.indexedDraws = true;
        cap.texturesRGBA8 = true;
        cap.samplers = true;
        cap.materialTemplates = true;
        cap.trackedUploads = true;
        cap.maxTextureDimension = 4096;
        cap.maxUploadBytes = 64ULL * 1024 * 1024;
        return cap;
    }

    Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                        RenderBackend::MeshHandle& outMesh,
                                        RenderBackend::UploadTicket& outTicket) override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "ResidencyTestBackend.CreateMeshAsync");
        }
        if (!desc.IsValid()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CreateMeshAsync");
        }
        const std::uint64_t bytes = desc.vertexBytes + desc.indexBytes;
        if (maxPerFrameUploadBytes > 0 && (bytes > maxPerFrameUploadBytes ||
                                           uploadBytesThisFrame > maxPerFrameUploadBytes - bytes)) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "ResidencyTestBackend.FrameUploadBudget",
                                                 "Per-frame GPU upload allowance exceeded.");
        }
        const auto idx = nextIndex++;
        const auto gen = nextGen++;
        outMesh = RenderBackend::MeshHandle{idx, gen, epoch};
        outTicket = RenderBackend::UploadTicket{epoch, nextTicket++};
        ticketStates[outTicket.serial] = RenderBackend::UploadState::Pending;
        meshes[idx] = {desc.vertexCount,
                       desc.indexCount,
                       desc.indexStride,
                       desc.sectionCount,
                       desc.boundsMin,
                       desc.boundsMax,
                       bytes,
                       true};
        uploadBytesThisFrame += bytes;
        allocatedBytes += bytes;
        if (allocatedBytes > peakAllocatedBytes)
            peakAllocatedBytes = allocatedBytes;
        ++meshCreates;
        return Core::RuntimeResult::Success();
    }
    void DestroyMesh(RenderBackend::MeshHandle handle) noexcept override {
        if (!handle.IsValid() || handle.DeviceEpoch() != epoch)
            return;
        auto it = meshes.find(handle.Index());
        if (it != meshes.end() && it->second.alive) {
            it->second.alive = false;
            if (allocatedBytes >= it->second.bytes)
                allocatedBytes -= it->second.bytes;
            ++meshDestroys;
        }
    }

    Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                             RenderBackend::TextureHandle& outTexture,
                                             RenderBackend::UploadTicket& outTicket) override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "ResidencyTestBackend.CreateTexture2DAsync");
        }
        if (!desc.IsValid()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CreateTexture2DAsync");
        }
        std::uint64_t bytes = 0;
        for (std::uint32_t m = 0; m < desc.mipCount; ++m)
            bytes += desc.mips[m].byteSize;
        if (maxPerFrameUploadBytes > 0 && (bytes > maxPerFrameUploadBytes ||
                                           uploadBytesThisFrame > maxPerFrameUploadBytes - bytes)) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "ResidencyTestBackend.FrameUploadBudget",
                                                 "Per-frame GPU upload allowance exceeded.");
        }
        const auto idx = nextIndex++;
        const auto gen = nextGen++;
        outTexture = RenderBackend::TextureHandle{idx, gen, epoch};
        outTicket = RenderBackend::UploadTicket{epoch, nextTicket++};
        ticketStates[outTicket.serial] = RenderBackend::UploadState::Pending;
        textures[idx] = bytes;
        uploadBytesThisFrame += bytes;
        allocatedBytes += bytes;
        if (allocatedBytes > peakAllocatedBytes)
            peakAllocatedBytes = allocatedBytes;
        ++textureCreates;
        return Core::RuntimeResult::Success();
    }
    void DestroyTexture2D(RenderBackend::TextureHandle handle) noexcept override {
        if (!handle.IsValid() || handle.DeviceEpoch() != epoch)
            return;
        auto it = textures.find(handle.Index());
        if (it != textures.end()) {
            if (allocatedBytes >= it->second)
                allocatedBytes -= it->second;
            textures.erase(it);
            ++textureDestroys;
        }
    }

    Core::RuntimeResult CreateEnvironmentAsync(const RenderBackend::EnvironmentUploadDesc& desc,
                                               RenderBackend::EnvironmentHandle& outEnv,
                                               RenderBackend::UploadTicket& outTicket) override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "ResidencyTestBackend.CreateEnvironmentAsync");
        }
        if (!desc.IsValid()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                                 "ResidencyTestBackend.CreateEnvironmentAsync");
        }
        std::uint64_t bytes = 6ULL * desc.skyboxSize * desc.skyboxSize * 4ULL;
        for (std::uint32_t m = 0; m < desc.iblMipCount; ++m) {
            const std::uint64_t dim = std::max<std::uint32_t>(1u, desc.iblSize >> m);
            bytes += 6ULL * dim * dim * 4ULL;
        }
        const auto idx = nextIndex++;
        const auto gen = nextGen++;
        const auto serial = nextTicket++;
        outEnv = RenderBackend::EnvironmentHandle{idx, gen, epoch};
        outTicket = RenderBackend::UploadTicket{epoch, serial};
        environments[idx] = bytes;
        allocatedBytes += bytes;
        uploadBytesThisFrame += bytes;
        if (allocatedBytes > peakAllocatedBytes)
            peakAllocatedBytes = allocatedBytes;
        ++environmentCreates;
        ticketStates[serial] =
            failUploads ? RenderBackend::UploadState::Failed
                        : (holdUploads ? RenderBackend::UploadState::Pending
                                       : RenderBackend::UploadState::Completed);
        return Core::RuntimeResult::Success();
    }
    void DestroyEnvironment(RenderBackend::EnvironmentHandle handle) noexcept override {
        if (!handle.IsValid() || handle.DeviceEpoch() != epoch)
            return;
        auto it = environments.find(handle.Index());
        if (it != environments.end()) {
            if (allocatedBytes >= it->second)
                allocatedBytes -= it->second;
            environments.erase(it);
            ++environmentDestroys;
        }
    }

    using RenderBackend::IRenderResourceService::CreateMaterialTemplate;
    Core::RuntimeResult
    CreateMaterialTemplate(const std::uint8_t* bytes, std::size_t size,
                           RenderBackend::MaterialTemplateHandle& out) override {
        if (!bytes || size == 0) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CreateMaterialTemplate");
        }
        if (failMaterialTemplate) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "Fixture.MaterialTemplate");
        }
        const auto idx = nextIndex++;
        const auto gen = nextGen++;
        out = RenderBackend::MaterialTemplateHandle{idx, gen, epoch};
        templates[idx] = gen;
        ++templateCreates;
        return Core::RuntimeResult::Success();
    }
    void DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle handle) noexcept override {
        if (!handle.IsValid() || handle.DeviceEpoch() != epoch)
            return;
        auto it = templates.find(handle.Index());
        if (it != templates.end() && it->second == handle.Generation()) {
            templates.erase(it);
            ++templateDestroys;
        }
    }

    Core::RuntimeResult
    CreateMaterialInstance(RenderBackend::MaterialTemplateHandle tmpl,
                           const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
                           RenderBackend::MaterialInstanceHandle& out) override {
        if (!tmpl.IsValid() || tmpl.DeviceEpoch() != epoch) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CreateMaterialInstance");
        }
        auto it = templates.find(tmpl.Index());
        if (it == templates.end() || it->second != tmpl.Generation()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                                 "ResidencyTestBackend.CreateMaterialInstance");
        }
        if (paramCount > 0 && !params) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CreateMaterialInstance");
        }
        for (std::size_t i = 0; i < paramCount; ++i) {
            if (!params[i].name) {
                return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                     "ResidencyTestBackend.CreateMaterialInstance");
            }
            if (params[i].type == RenderBackend::MaterialParamType::Texture2D &&
                (!params[i].texture.IsValid() || params[i].texture.DeviceEpoch() != epoch)) {
                return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                     "ResidencyTestBackend.CreateMaterialInstance");
            }
        }
        if (failMaterialInstance) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "Fixture.MaterialInstance");
        }
        const auto idx = nextIndex++;
        const auto gen = nextGen++;
        out = RenderBackend::MaterialInstanceHandle{idx, gen, epoch};
        instances[idx] = gen;
        ++instanceCreates;
        return Core::RuntimeResult::Success();
    }
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle handle) noexcept override {
        if (!handle.IsValid() || handle.DeviceEpoch() != epoch)
            return;
        auto it = instances.find(handle.Index());
        if (it != instances.end() && it->second == handle.Generation()) {
            instances.erase(it);
            ++instanceDestroys;
        }
    }

    Core::RuntimeResult PollUpload(RenderBackend::UploadTicket ticket,
                                   RenderBackend::UploadStatus& out) override {
        if (!ticket.IsValid() || ticket.deviceEpoch != epoch) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.PollUpload");
        }
        auto it = ticketStates.find(ticket.serial);
        if (it == ticketStates.end()) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                                 "ResidencyTestBackend.PollUpload");
        }
        ++uploadPolls;
        if (it->second == RenderBackend::UploadState::Cancelled) {
            out.state = RenderBackend::UploadState::Cancelled;
            out.result =
                RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled, "Fixture.Upload");
            return Core::RuntimeResult::Success();
        }
        out.state = failUploads   ? RenderBackend::UploadState::Failed
                    : holdUploads ? RenderBackend::UploadState::Pending
                                  : RenderBackend::UploadState::Completed;
        out.result = failUploads ? RenderBackend::BackendFailure(
                                       Core::RuntimeResultCode::GraphicsFailure, "Fixture.Upload")
                                 : Core::RuntimeResult::Success();
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CancelUpload(RenderBackend::UploadTicket ticket) override {
        if (!ticket.IsValid() || ticket.deviceEpoch != epoch) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.CancelUpload");
        }
        auto it = ticketStates.find(ticket.serial);
        if (it != ticketStates.end()) {
            it->second = RenderBackend::UploadState::Cancelled;
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ReleaseUpload(RenderBackend::UploadTicket ticket) override {
        if (!ticket.IsValid() || ticket.deviceEpoch != epoch) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                 "ResidencyTestBackend.ReleaseUpload");
        }
        ticketStates.erase(ticket.serial);
        ++released;
        return Core::RuntimeResult::Success();
    }
    std::uint64_t CompletedSubmissionSerial() const noexcept override {
        return completed;
    }

    // ISceneSubmitter
    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderSceneSubmission& submission,
                                            std::uint64_t& outSubmissionSerial) override {
        outSubmissionSerial = 0;
        if (health == RenderBackend::DeviceHealth::Lost) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                  "ResidencyTestBackend.SubmitScene")};
        }
        if (submission.view.deviceEpoch != 0 && submission.view.deviceEpoch != epoch) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                                  "ResidencyTestBackend.SubmitScene")};
        }
        if (!submitReady || !surfaceGeneration_ || submission.view.viewportWidth == 0 ||
            submission.view.viewportHeight == 0) {
            return {RenderBackend::SubmitStatus::Skipped, Core::RuntimeResult::Success()};
        }
        lastView = submission.view;
        lastDraws.clear();
        if (submission.items && submission.itemCount > 0) {
            lastDraws.reserve(submission.itemCount);
            for (std::size_t i = 0; i < submission.itemCount; ++i) {
                CapturedDraw draw{};
                draw.objectId = submission.items[i].objectId;
                draw.worldTransform = submission.items[i].worldTransform;
                draw.mesh = submission.items[i].mesh;
                if (submission.items[i].materials && submission.items[i].materialCount > 0) {
                    draw.materials.assign(submission.items[i].materials,
                                          submission.items[i].materials +
                                              submission.items[i].materialCount);
                }
                if (submission.items[i].customParams && submission.items[i].customParamCount > 0) {
                    draw.customParams.assign(submission.items[i].customParams,
                                             submission.items[i].customParams +
                                                 submission.items[i].customParamCount);
                }
                lastDraws.push_back(std::move(draw));
            }
        }
        lastSubmittedLights.clear();
        if (submission.lights && submission.lightCount > 0) {
            lastSubmittedLights.reserve(submission.lightCount);
            for (std::size_t i = 0; i < submission.lightCount; ++i) {
                lastSubmittedLights.push_back(submission.lights[i]);
            }
        }
        ++submitCount;
        ++submitted;
        completed = submitted > completionLag ? submitted - completionLag : 0;
        outSubmissionSerial = submitted;
        return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
    }

    // IRenderDiagnostics
    Core::RuntimeResult QueryResourceStats(RenderBackend::RenderResourceStats& out) const override {
        out = {};
        out.allocatedBytes = allocatedBytes;
        out.residentBytes = allocatedBytes >= retiringBytes ? allocatedBytes - retiringBytes : 0;
        out.retiringBytes = retiringBytes;
        out.uploadBytesThisFrame = uploadBytesThisFrame;
        out.peakAllocatedBytes = peakAllocatedBytes;
        out.submittedSerial = submitted;
        out.completedSerial = completed;
        out.pendingUploads = static_cast<std::uint32_t>(ticketStates.size());
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult RequestScreenshot(const char*) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "ResidencyTestBackend.RequestScreenshot");
    }
    Core::RuntimeResult ValidateResourceLifetime() override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ValidateUploads() override {
        return Core::RuntimeResult::Success();
    }

private:
    std::uintptr_t nativeSurface_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
};

} // namespace JetEngine::Tests
