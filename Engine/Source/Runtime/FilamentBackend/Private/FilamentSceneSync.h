#pragma once

#include "FilamentDevice.h"
#include "FilamentResourceManager.h"
#include "ISceneSubmitter.h"

#include <utils/Entity.h>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace JetEngine::FilamentBackend::Private {

class FilamentSceneSync final : public RenderBackend::ISceneSubmitter {
public:
    FilamentSceneSync(FilamentDevice& device, FilamentResourceManager& resources) noexcept;
    ~FilamentSceneSync() override;

    FilamentSceneSync(const FilamentSceneSync&) = delete;
    FilamentSceneSync& operator=(const FilamentSceneSync&) = delete;

    // Optional hook invoked between renderer->render(view) and renderer->endFrame()
    // for FilamentDiagnostics::RequestScreenshot readPixels captures.
    void SetPostRenderHook(std::function<bool(std::uint32_t width, std::uint32_t height)> hook) {
        postRenderHook_ = std::move(hook);
    }

    // ISceneSubmitter
    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderFrameView& view,
                                            const RenderBackend::RenderDrawItem* items,
                                            std::size_t itemCount,
                                            std::uint64_t& outSubmissionSerial) override;

    void ClearAllEntities() noexcept;
    void InvalidateMesh(RenderBackend::MeshHandle handle) noexcept;
    void InvalidateMaterialInstance(RenderBackend::MaterialInstanceHandle handle) noexcept;
    void InvalidateEnvironment(RenderBackend::EnvironmentHandle handle) noexcept;

    // Telemetry accessors for FilamentSceneSyncTests.
    [[nodiscard]] std::size_t RetainedEntityCount() const noexcept {
        return entities_.size();
    }
    [[nodiscard]] std::uint64_t TransformUpdateCount() const noexcept {
        return transformUpdates_;
    }
    [[nodiscard]] std::uint64_t RenderableBuildCount() const noexcept {
        return renderableBuilds_;
    }
    [[nodiscard]] float LastAppliedLinearExposure() const noexcept {
        return lastLinearExposure_;
    }
    [[nodiscard]] std::uint64_t SolidSkyboxAllocCount() const noexcept {
        return solidSkyboxAllocs_;
    }
    [[nodiscard]] bool HasSolidSkybox() const noexcept {
        return solidSkybox_ != nullptr;
    }

private:
    struct RetainedEntity final {
        utils::Entity entity{};
        Math::Mat4 lastTransform = Math::Mat4::Identity();
        RenderBackend::MeshHandle mesh{};
        std::vector<RenderBackend::MaterialInstanceHandle> materials;
        std::uint64_t lastSeenTick = 0;
        bool hasTransform = false;
    };

    void DestroyEntity(RetainedEntity& entry) noexcept;
    filament::Skybox* EnsureSolidSkybox(filament::Engine* engine) noexcept;

    FilamentDevice& device_;
    FilamentResourceManager& resources_;
    std::unordered_map<std::uint64_t, RetainedEntity> entities_;
    std::uint64_t syncTick_ = 0;
    std::uint64_t submissionSerial_ = 0;
    std::uint64_t transformUpdates_ = 0;
    std::uint64_t renderableBuilds_ = 0;
    float lastLinearExposure_ = 0.0F;
    filament::Skybox* solidSkybox_ = nullptr;
    std::uint64_t solidSkyboxAllocs_ = 0;
    RenderBackend::EnvironmentHandle activeEnvironment_{};
    std::function<bool(std::uint32_t, std::uint32_t)> postRenderHook_;
};

} // namespace JetEngine::FilamentBackend::Private
