#include "FilamentSceneSync.h"

#include "FilamentMathBridge.h"

#include <filament/Camera.h>
#include <filament/IndirectLight.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/TransformManager.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <math/mat3.h>
#include <math/mat4.h>
#include <utils/EntityManager.h>

#include <cmath>
#include <cstring>

namespace JetEngine::FilamentBackend::Private {

FilamentSceneSync::FilamentSceneSync(FilamentDevice& device,
                                     FilamentResourceManager& resources) noexcept
    : device_(device), resources_(resources) {
}

FilamentSceneSync::~FilamentSceneSync() {
    ClearAllEntities();
}

void FilamentSceneSync::DestroyEntity(RetainedEntity& entry) noexcept {
    filament::Engine* engine = device_.Engine();
    filament::Scene* scene = device_.Scene();
    if (!entry.entity.isNull()) {
        if (scene) {
            scene->remove(entry.entity);
        }
        if (engine) {
            engine->destroy(entry.entity);
        }
        utils::EntityManager::get().destroy(entry.entity);
        entry.entity = {};
    }
}

void FilamentSceneSync::ClearAllEntities() noexcept {
    filament::Engine* engine = device_.Engine();
    filament::Scene* scene = device_.Scene();
    if (scene) {
        scene->setIndirectLight(nullptr);
        scene->setSkybox(nullptr);
    }
    if (solidSkybox_ && engine) {
        engine->destroy(solidSkybox_);
    }
    solidSkybox_ = nullptr;
    activeEnvironment_ = {};

    for (auto& kv : entities_) {
        DestroyEntity(kv.second);
    }
    entities_.clear();
}

filament::Skybox* FilamentSceneSync::EnsureSolidSkybox(filament::Engine* engine) noexcept {
    if (!solidSkybox_ && engine) {
        solidSkybox_ = filament::Skybox::Builder()
                           .color({0.025F, 0.045F, 0.09F, 1.0F})
                           .build(*engine);
        if (solidSkybox_) {
            ++solidSkyboxAllocs_;
        }
    }
    return solidSkybox_;
}

void FilamentSceneSync::InvalidateEnvironment(RenderBackend::EnvironmentHandle handle) noexcept {
    if (activeEnvironment_ == handle) {
        filament::Scene* scene = device_.Scene();
        if (scene) {
            scene->setIndirectLight(nullptr);
            scene->setSkybox(nullptr);
        }
        activeEnvironment_ = {};
    }
}

void FilamentSceneSync::InvalidateMesh(RenderBackend::MeshHandle handle) noexcept {
    for (auto it = entities_.begin(); it != entities_.end();) {
        if (it->second.mesh == handle) {
            DestroyEntity(it->second);
            it = entities_.erase(it);
        } else {
            ++it;
        }
    }
}

void FilamentSceneSync::InvalidateMaterialInstance(
    RenderBackend::MaterialInstanceHandle handle) noexcept {
    for (auto it = entities_.begin(); it != entities_.end();) {
        bool usesHandle = false;
        for (const auto& mat : it->second.materials) {
            if (mat == handle) {
                usesHandle = true;
                break;
            }
        }
        if (usesHandle) {
            DestroyEntity(it->second);
            it = entities_.erase(it);
        } else {
            ++it;
        }
    }
}

RenderBackend::SubmitResult
FilamentSceneSync::SubmitScene(const RenderBackend::RenderFrameView& view,
                               const RenderBackend::RenderDrawItem* items, std::size_t itemCount,
                               std::uint64_t& outSubmissionSerial) {
    outSubmissionSerial = 0;

    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                              "FilamentSceneSync.SubmitScene", "Device is lost.")};
    }
    if (view.deviceEpoch != 0 && view.deviceEpoch != device_.DeviceEpoch()) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                              "FilamentSceneSync.SubmitScene",
                                              "Device epoch mismatch.")};
    }

    filament::Engine* engine = device_.Engine();
    filament::Renderer* renderer = device_.Renderer();
    filament::Scene* scene = device_.Scene();
    filament::View* fview = device_.View();
    filament::Camera* camera = device_.Camera();
    filament::SwapChain* swapChain = device_.SwapChain();

    if (!engine || !renderer || !scene || !fview || !camera) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                              "FilamentSceneSync.SubmitScene",
                                              "Filament device is not initialized.")};
    }
    if (!swapChain || view.viewportWidth == 0 || view.viewportHeight == 0 ||
        (view.surfaceGeneration != 0 &&
         view.surfaceGeneration != device_.LoadedSurfaceGeneration())) {
        return {RenderBackend::SubmitStatus::Skipped, Core::RuntimeResult::Success()};
    }
    if (itemCount > 0 && !items) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                              "FilamentSceneSync.SubmitScene",
                                              "Null draw items pointer with non-zero count.")};
    }

    // Validate all draw items and camera view before mutating any retained entities.
    for (std::size_t i = 0; i < itemCount; ++i) {
        const auto& item = items[i];
        ResolvedMeshRecord meshRec{};
        if (!resources_.ResolveMesh(item.mesh, meshRec)) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(
                        Core::RuntimeResultCode::InvalidArgument, "FilamentSceneSync.SubmitScene",
                        "Invalid or stale MeshHandle in RenderDrawItem.")};
        }
        if (item.materialCount != meshRec.sectionCount ||
            (item.materialCount > 0 && !item.materials)) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(
                        Core::RuntimeResultCode::InvalidArgument, "FilamentSceneSync.SubmitScene",
                        "RenderDrawItem materialCount must match mesh sectionCount.")};
        }
        for (std::uint32_t s = 0; s < meshRec.sectionCount; ++s) {
            if (!resources_.ResolveMaterialInstance(item.materials[s])) {
                return {RenderBackend::SubmitStatus::Failed,
                        RenderBackend::BackendFailure(
                            Core::RuntimeResultCode::InvalidArgument,
                            "FilamentSceneSync.SubmitScene",
                            "Invalid or stale MaterialInstanceHandle in RenderDrawItem.")};
            }
        }
    }

    const filament::math::mat4 viewMat = ToFilamentMat4d(view.view);
    const filament::math::mat4 cameraModelMat = inverse(viewMat);
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            if (!std::isfinite(cameraModelMat[col][row])) {
                return {RenderBackend::SubmitStatus::Failed,
                        RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                                      "FilamentSceneSync.SubmitScene",
                                                      "View matrix is singular or non-finite.")};
            }
        }
    }

    resources_.BeginFrameBudget();
    resources_.PollFences();
    ++syncTick_;

    auto& rm = engine->getRenderableManager();
    auto& tm = engine->getTransformManager();

    for (std::size_t i = 0; i < itemCount; ++i) {
        const auto& item = items[i];
        ResolvedMeshRecord meshRec{};
        if (!resources_.ResolveMesh(item.mesh, meshRec)) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(
                        Core::RuntimeResultCode::InvalidArgument, "FilamentSceneSync.SubmitScene",
                        "Invalid or stale MeshHandle in RenderDrawItem.")};
        }
        if (item.materialCount != meshRec.sectionCount ||
            (item.materialCount > 0 && !item.materials)) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(
                        Core::RuntimeResultCode::InvalidArgument, "FilamentSceneSync.SubmitScene",
                        "RenderDrawItem materialCount must match mesh sectionCount.")};
        }

        auto& entry = entities_[item.objectId];
        const bool isNew = entry.entity.isNull();
        bool geometryOrMaterialChanged =
            isNew || (entry.mesh != item.mesh) || (entry.materials.size() != item.materialCount);
        if (!geometryOrMaterialChanged) {
            for (std::uint32_t s = 0; s < item.materialCount; ++s) {
                if (entry.materials[s] != item.materials[s]) {
                    geometryOrMaterialChanged = true;
                    break;
                }
            }
        }

        if (isNew) {
            entry.entity = utils::EntityManager::get().create();
            tm.create(entry.entity);
        }

        if (geometryOrMaterialChanged) {
            if (!isNew && rm.hasComponent(entry.entity)) {
                rm.destroy(entry.entity);
            }
            filament::RenderableManager::Builder builder(meshRec.sectionCount);
            builder.boundingBox(meshRec.bounds)
                .culling(true)
                .castShadows(false)
                .receiveShadows(false);

            for (std::uint32_t s = 0; s < meshRec.sectionCount; ++s) {
                filament::MaterialInstance* mi =
                    resources_.ResolveMaterialInstance(item.materials[s]);
                if (!mi) {
                    if (isNew) {
                        DestroyEntity(entry);
                        entities_.erase(item.objectId);
                    }
                    return {RenderBackend::SubmitStatus::Failed,
                            RenderBackend::BackendFailure(
                                Core::RuntimeResultCode::InvalidArgument,
                                "FilamentSceneSync.SubmitScene",
                                "Invalid or stale MaterialInstanceHandle in RenderDrawItem.")};
                }
                const auto& sec = meshRec.sections[s];
                builder.geometry(s, filament::RenderableManager::PrimitiveType::TRIANGLES,
                                 meshRec.vertexBuffer, meshRec.indexBuffer, sec.firstIndex,
                                 sec.indexCount);
                builder.material(s, mi);
            }
            builder.build(*engine, entry.entity);

            if (isNew) {
                scene->addEntity(entry.entity);
            }
            entry.mesh = item.mesh;
            entry.materials.assign(item.materials, item.materials + item.materialCount);
            ++renderableBuilds_;
        }

        const bool transformChanged =
            !entry.hasTransform ||
            std::memcmp(&entry.lastTransform, &item.worldTransform, sizeof(Math::Mat4)) != 0;
        if (transformChanged) {
            const auto ti = tm.getInstance(entry.entity);
            if (ti) {
                tm.setTransform(ti, ToFilamentMat4f(item.worldTransform));
            }
            entry.lastTransform = item.worldTransform;
            entry.hasTransform = true;
            ++transformUpdates_;
        }

        entry.lastSeenTick = syncTick_;
    }

    // Remove entities absent from this frame's RenderDrawItem list.
    for (auto it = entities_.begin(); it != entities_.end();) {
        if (it->second.lastSeenTick != syncTick_) {
            DestroyEntity(it->second);
            it = entities_.erase(it);
        } else {
            ++it;
        }
    }

    // Configure clear color, viewport, and Right-Handed camera matrices.
    filament::Renderer::ClearOptions clearOptions{};
    clearOptions.clearColor = {view.clearColor.red, view.clearColor.green, view.clearColor.blue,
                               view.clearColor.alpha};
    clearOptions.clear = true;
    clearOptions.discard = true;
    renderer->setClearOptions(clearOptions);

    fview->setViewport(filament::Viewport{0, 0, view.viewportWidth, view.viewportHeight});

    camera->setModelMatrix(cameraModelMat);
    double nearPlane = 0.05;
    double farPlane = 10000.0;
    const filament::math::mat4 projMat = ToFilamentMat4d(view.projection);
    if (projMat[2][3] < -0.5) {
        const double p22 = projMat[2][2];
        const double p32 = projMat[3][2];
        const double n = p32 / (p22 - 1.0);
        const double f = p32 / (p22 + 1.0);
        if (std::isfinite(n) && std::isfinite(f) && n > 0.0 && f > n) {
            nearPlane = n;
            farPlane = f;
        }
    }
    camera->setCustomProjection(projMat, nearPlane, farPlane);

    // Apply physical exposure: EV100 -> linear exposure = 1 / (1.2 * 2^EV100).
    const float ev100 = std::isfinite(view.exposureEv100) ? view.exposureEv100 : 13.5F;
    const float linearExposure = 1.0F / (1.2F * std::pow(2.0F, ev100));
    camera->setExposure(linearExposure);
    lastLinearExposure_ = linearExposure;

    // Apply tone mapping mode via FilamentDevice's prebuilt ACES ColorGrading.
    if (view.toneMapping == RenderBackend::ToneMappingMode::AcesFilmic) {
        fview->setColorGrading(device_.ColorGrading());
    } else {
        fview->setColorGrading(nullptr);
    }

    // Apply SkyLight (IBL + Skybox) or pre-allocated solidSkybox_ fallback (zero per-frame alloc).
    if (view.skyLight.enabled) {
        ResolvedEnvironmentRecord envRec{};
        const bool envReady = view.skyLight.environment.IsValid() &&
                              resources_.ResolveEnvironment(view.skyLight.environment, envRec) &&
                              envRec.resident && envRec.indirectLight != nullptr;
        if (envReady) {
            const float intensity =
                (std::isfinite(view.skyLight.intensityLux) && view.skyLight.intensityLux >= 0.0F)
                    ? view.skyLight.intensityLux
                    : envRec.defaultIntensityLux;
            const float yaw =
                std::isfinite(view.skyLight.yawRadians) ? view.skyLight.yawRadians : 0.0F;
            envRec.indirectLight->setIntensity(intensity);
            envRec.indirectLight->setRotation(
                filament::math::mat3f::rotation(yaw, filament::math::float3{0.0F, 1.0F, 0.0F}));
            scene->setIndirectLight(envRec.indirectLight);
            activeEnvironment_ = view.skyLight.environment;

            if (view.skyLight.showSkybox && envRec.skybox) {
                scene->setSkybox(envRec.skybox);
            } else {
                if (filament::Skybox* solid = EnsureSolidSkybox(engine)) {
                    solid->setColor({view.skyLight.solidColor.red, view.skyLight.solidColor.green,
                                     view.skyLight.solidColor.blue,
                                     view.skyLight.solidColor.alpha});
                    scene->setSkybox(solid);
                } else {
                    scene->setSkybox(nullptr);
                }
            }
        } else {
            scene->setIndirectLight(nullptr);
            activeEnvironment_ = {};
            if (filament::Skybox* solid = EnsureSolidSkybox(engine)) {
                solid->setColor({view.skyLight.solidColor.red, view.skyLight.solidColor.green,
                                 view.skyLight.solidColor.blue, view.skyLight.solidColor.alpha});
                scene->setSkybox(solid);
            } else {
                scene->setSkybox(nullptr);
            }
        }
    } else {
        scene->setIndirectLight(nullptr);
        scene->setSkybox(nullptr);
        activeEnvironment_ = {};
    }

    if (!renderer->beginFrame(swapChain)) {
        return {RenderBackend::SubmitStatus::Skipped, Core::RuntimeResult::Success()};
    }

    renderer->render(fview);
    bool captured = false;
    if (postRenderHook_) {
        captured = postRenderHook_(view.viewportWidth, view.viewportHeight);
    }
    renderer->endFrame();
    if (captured) {
        engine->flushAndWait();
    }

    filament::Fence* fence = engine->createFence();
    ++submissionSerial_;
    resources_.TrackSubmissionFence(submissionSerial_, fence);

    outSubmissionSerial = submissionSerial_;
    return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
}

} // namespace JetEngine::FilamentBackend::Private
