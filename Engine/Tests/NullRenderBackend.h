#pragma once

#include "IRenderBackend.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace JetEngine::Tests {

// Non-rendering backend stand-in for headless lifecycle verification with LSP
// parity (device epoch, surface loadability, minimized/zero-extent skip,
// DeviceHealth::Lost, and non-wrapping submission serials). Defaults (loadable
// surface, always-skipped submit, content unsupported) match NullGraphicsDevice.
class NullRenderBackend final : public RenderBackend::IRenderBackend,
                                public RenderBackend::IRenderDevice,
                                public RenderBackend::IRenderResourceService,
                                public RenderBackend::IRenderUploadService,
                                public RenderBackend::ISceneSubmitter,
                                public RenderBackend::IRenderDiagnostics {
public:
    // Configuration knobs. Set before the call whose outcome they affect.
    bool surfaceLoadable = true;
    RenderBackend::SubmitStatus submitStatus = RenderBackend::SubmitStatus::Skipped;
    std::uint64_t deviceEpoch = 0;
    RenderBackend::DeviceHealth health = RenderBackend::DeviceHealth::Ready;
    std::uint64_t submittedSerial = 0;
    std::uint64_t completedSerial = 0;
    RenderBackend::RenderFrameView lastView{};
    std::vector<RenderBackend::RenderLightItem> lastSubmittedLights;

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
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullRenderBackend.Initialize", "Device is lost.");
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult WaitIdle() override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullRenderBackend.WaitIdle", "Device is lost.");
        }
        completedSerial = submittedSerial;
        return Core::RuntimeResult::Success();
    }
    void Shutdown() noexcept override {
        loadedGeneration_ = 0;
        nativeSurface_ = 0;
    }
    std::uint64_t DeviceEpoch() const noexcept override {
        return deviceEpoch;
    }
    RenderBackend::DeviceHealth Health() const noexcept override {
        return health;
    }
    Core::RuntimeResult AttachNativeSurface(std::uintptr_t nativeWindowHandle) override {
        nativeSurface_ = nativeWindowHandle;
        return Core::RuntimeResult::Success();
    }
    void DetachNativeSurface() noexcept override {
        nativeSurface_ = 0;
    }

    Core::RuntimeResult LoadRenderSurface(RenderBackend::RenderSurfaceDesc& surface) override {
        if (health == RenderBackend::DeviceHealth::Lost) {
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullRenderBackend.LoadRenderSurface",
                                                 "Device is lost.");
        }
        if (!surfaceLoadable || !surface.HasDrawableExtent()) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::SurfaceUnavailable,
                                                "NullRenderBackend.LoadRenderSurface",
                                                "Surface load is configured to fail.");
        }
        surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        loadedGeneration_ = surface.generation;
        loadedWidth_ = surface.width;
        loadedHeight_ = surface.height;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        if (generation == loadedGeneration_) {
            loadedGeneration_ = 0;
            loadedWidth_ = 0;
            loadedHeight_ = 0;
        }
    }

    // IRenderResourceService (non-rendering stand-in reports content unsupported)
    RenderBackend::RenderCapabilities Capabilities() const noexcept override {
        return {};
    }
    Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc&,
                                        RenderBackend::MeshHandle&,
                                        RenderBackend::UploadTicket&) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.CreateMeshAsync");
    }
    void DestroyMesh(RenderBackend::MeshHandle) noexcept override {
    }
    Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc&,
                                             RenderBackend::TextureHandle&,
                                             RenderBackend::UploadTicket&) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.CreateTexture2DAsync");
    }
    void DestroyTexture2D(RenderBackend::TextureHandle) noexcept override {
    }
    using RenderBackend::IRenderResourceService::CreateMaterialTemplate;
    Core::RuntimeResult CreateMaterialTemplate(const std::uint8_t*, std::size_t,
                                               RenderBackend::MaterialTemplateHandle&) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.CreateMaterialTemplate");
    }
    void DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle) noexcept override {
    }
    Core::RuntimeResult CreateMaterialInstance(RenderBackend::MaterialTemplateHandle,
                                               const RenderBackend::MaterialParamValue*,
                                               std::size_t,
                                               RenderBackend::MaterialInstanceHandle&) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.CreateMaterialInstance");
    }
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle) noexcept override {
    }
    Core::RuntimeResult PollUpload(RenderBackend::UploadTicket,
                                   RenderBackend::UploadStatus&) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.PollUpload");
    }
    Core::RuntimeResult CancelUpload(RenderBackend::UploadTicket) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.CancelUpload");
    }
    Core::RuntimeResult ReleaseUpload(RenderBackend::UploadTicket) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.ReleaseUpload");
    }
    std::uint64_t CompletedSubmissionSerial() const noexcept override {
        return completedSerial;
    }

    // ISceneSubmitter
    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderSceneSubmission& submission,
                                            std::uint64_t& outSubmissionSerial) override {
        outSubmissionSerial = 0;
        if (health == RenderBackend::DeviceHealth::Lost) {
            return {RenderBackend::SubmitStatus::Failed,
                    Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullRenderBackend.SubmitScene",
                                                 "Device is lost.")};
        }
        if (deviceEpoch != 0 && submission.view.deviceEpoch != 0 &&
            submission.view.deviceEpoch != deviceEpoch) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                                  "NullRenderBackend.SubmitScene")};
        }
        if (loadedGeneration_ == 0 || submission.view.viewportWidth == 0 ||
            submission.view.viewportHeight == 0) {
            return {RenderBackend::SubmitStatus::Skipped, Core::RuntimeResult::Success()};
        }
        switch (submitStatus) {
        case RenderBackend::SubmitStatus::Submitted:
            ++submittedSerial;
            completedSerial = submittedSerial;
            outSubmissionSerial = submittedSerial;
            lastView = submission.view;
            lastSubmittedLights.clear();
            if (submission.lights && submission.lightCount > 0) {
                lastSubmittedLights.reserve(submission.lightCount);
                for (std::size_t i = 0; i < submission.lightCount; ++i) {
                    lastSubmittedLights.push_back(submission.lights[i]);
                }
            }
            return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
        case RenderBackend::SubmitStatus::Failed:
            return {RenderBackend::SubmitStatus::Failed,
                    Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullRenderBackend.SubmitScene",
                                                 "Scene submission is configured to fail.")};
        case RenderBackend::SubmitStatus::Skipped:
        default:
            return {RenderBackend::SubmitStatus::Skipped, Core::RuntimeResult::Success()};
        }
    }

    // IRenderDiagnostics
    Core::RuntimeResult QueryResourceStats(RenderBackend::RenderResourceStats& out) const override {
        out = {};
        out.submittedSerial = submittedSerial;
        out.completedSerial = completedSerial;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult RequestScreenshot(const char*) override {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "NullRenderBackend.RequestScreenshot");
    }
    Core::RuntimeResult ValidateResourceLifetime() override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ValidateUploads() override {
        return Core::RuntimeResult::Success();
    }

private:
    std::uintptr_t nativeSurface_ = 0;
    std::uint64_t loadedGeneration_ = 0;
    std::uint32_t loadedWidth_ = 0;
    std::uint32_t loadedHeight_ = 0;
};

} // namespace JetEngine::Tests
