#pragma once

#include "FilamentDevice.h"
#include "FilamentResourceManager.h"
#include "ISceneSubmitter.h"

#include <utils/Entity.h>

#include <array>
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
    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderSceneSubmission& submission,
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
    [[nodiscard]] std::size_t RetainedLightCount() const noexcept {
        return retainedLightCount_;
    }
    [[nodiscard]] std::size_t ActiveDirectionalLightCount() const noexcept {
        return activeDirectionalLightCount_;
    }
    [[nodiscard]] std::size_t ActivePunctualLightCount() const noexcept {
        return activePunctualLightCount_;
    }
    [[nodiscard]] std::size_t LastClampedPunctualLightCount() const noexcept {
        return lastClampedPunctualLights_;
    }
    [[nodiscard]] bool HasActiveCsmShadows() const noexcept {
        return activeCsmShadows_;
    }
    [[nodiscard]] std::uint8_t ActiveCsmCascadeCount() const noexcept {
        return activeCsmCascades_;
    }
    [[nodiscard]] std::uint32_t ActiveCsmMapSize() const noexcept {
        return activeCsmMapSize_;
    }
    [[nodiscard]] float ActiveCsmFarDistance() const noexcept {
        return activeCsmFar_;
    }
    [[nodiscard]] std::uint64_t RetainedLightObjectId(std::size_t index) const noexcept {
        return index < retainedLightCount_ ? retainedLights_[index].objectId : 0;
    }
    [[nodiscard]] std::size_t ActiveMaterialOverrideCount() const noexcept;

private:
    struct RetainedEntity final {
        utils::Entity entity{};
        Math::Mat4 lastTransform = Math::Mat4::Identity();
        RenderBackend::MeshHandle mesh{};
        std::vector<RenderBackend::MaterialInstanceHandle> materials;
        std::vector<filament::MaterialInstance*> overrideInstances;
        std::uint64_t lastSeenTick = 0;
        bool hasTransform = false;
    };

    struct RetainedLight final {
        std::uint64_t objectId = 0;
        utils::Entity entity{};
        RenderBackend::RenderLightType type = RenderBackend::RenderLightType::Point;
        bool castShadows = false;
        std::uint8_t csmCascades = 0;
        std::uint32_t csmMapSize = 0;
        float csmFar = 0.0F;
    };

    void DestroyEntity(RetainedEntity& entry) noexcept;
    void DestroyEntityOverrides(RetainedEntity& entry) noexcept;
    void SyncEntityMaterialOverrides(RetainedEntity& entry,
                                     const RenderBackend::RenderDrawItem& item,
                                     filament::Engine* engine) noexcept;
    void DestroyLight(RetainedLight& entry) noexcept;
    void ClearAllLights() noexcept;
    void ReconcileLights(filament::Engine* engine, filament::Scene* scene,
                         const RenderBackend::RenderSceneSubmission& submission,
                         const Math::Vec3& cameraWorldPos) noexcept;
    void ReconcileDirectionalLight(filament::Engine* engine, filament::Scene* scene,
                                   const RenderBackend::RenderLightItem& item,
                                   bool wantShadows, std::uint8_t csmCascades,
                                   std::uint32_t csmMapSize, float effectiveCsmFar) noexcept;
    void ReconcilePunctualLights(filament::Engine* engine, filament::Scene* scene,
                                 const RenderBackend::RenderLightItem& item) noexcept;

    RenderBackend::SubmitResult SyncRenderableItems(
        const RenderBackend::RenderDrawItem* items, std::size_t itemCount,
        filament::Engine* engine, filament::Scene* scene) noexcept;
    void SyncViewAndPostProcess(const RenderBackend::RenderFrameView& view,
                                filament::Renderer* renderer,
                                filament::View* fview,
                                filament::Camera* camera,
                                const filament::math::mat4& cameraModelMat) noexcept;
    void SyncEnvironmentAndSkybox(const RenderBackend::RenderFrameView& view,
                                  filament::Engine* engine,
                                  filament::Scene* scene) noexcept;
    filament::Skybox* EnsureSolidSkybox(filament::Engine* engine) noexcept;

    FilamentDevice& device_;
    FilamentResourceManager& resources_;
    std::unordered_map<std::uint64_t, RetainedEntity> entities_;
    std::array<RetainedLight, RenderBackend::kMaxSceneLights> retainedLights_{};
    std::size_t retainedLightCount_ = 0;
    std::size_t activeDirectionalLightCount_ = 0;
    std::size_t activePunctualLightCount_ = 0;
    std::size_t lastClampedPunctualLights_ = 0;
    bool activeCsmShadows_ = false;
    std::uint8_t activeCsmCascades_ = 0;
    std::uint32_t activeCsmMapSize_ = 0;
    float activeCsmFar_ = 0.0F;
    std::uint64_t syncTick_ = 0;
    std::uint64_t submissionSerial_ = 0;
    std::uint64_t transformUpdates_ = 0;
    std::uint64_t renderableBuilds_ = 0;
    float lastLinearExposure_ = 0.0F;
    bool postProcessingStateInitialized_ = false;
    RenderBackend::ToneMappingMode activeToneMapping_ = RenderBackend::ToneMappingMode::Linear;
    filament::Skybox* solidSkybox_ = nullptr;
    std::uint64_t solidSkyboxAllocs_ = 0;
    RenderBackend::EnvironmentHandle activeEnvironment_{};
    std::function<bool(std::uint32_t, std::uint32_t)> postRenderHook_;
};

} // namespace JetEngine::FilamentBackend::Private
