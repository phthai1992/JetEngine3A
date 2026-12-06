#include "FilamentSceneSync.h"

#include "FilamentMathBridge.h"
#include "FilamentTextureMaterialPool.h"

#include <filament/Camera.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/MaterialInstance.h>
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

#include <algorithm>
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

void FilamentSceneSync::DestroyEntityOverrides(RetainedEntity& entry) noexcept {
    if (filament::Engine* engine = device_.Engine()) {
        for (filament::MaterialInstance* mi : entry.overrideInstances) {
            if (mi != nullptr) {
                engine->destroy(mi);
            }
        }
    }
    entry.overrideInstances.clear();
}

void FilamentSceneSync::SyncEntityMaterialOverrides(
    RetainedEntity& entry, const RenderBackend::RenderDrawItem& item,
    filament::Engine* engine) noexcept {
    auto& rm = engine->getRenderableManager();
    const auto ri = rm.getInstance(entry.entity);
    if (!ri) {
        return;
    }

    if (item.customParams != nullptr && item.customParamCount > 0) {
        if (entry.overrideInstances.size() != item.materialCount) {
            DestroyEntityOverrides(entry);
            entry.overrideInstances.resize(item.materialCount, nullptr);
        }
        for (std::uint32_t s = 0; s < item.materialCount; ++s) {
            filament::MaterialInstance* baseMi =
                resources_.ResolveMaterialInstance(item.materials[s]);
            if (!baseMi) {
                continue;
            }
            if (!entry.overrideInstances[s]) {
                entry.overrideInstances[s] = filament::MaterialInstance::duplicate(baseMi);
                if (entry.overrideInstances[s]) {
                    rm.setMaterialInstanceAt(ri, s, entry.overrideInstances[s]);
                }
            }
            if (entry.overrideInstances[s]) {
                FilamentTextureMaterialPool::ApplyMaterialParams(
                    entry.overrideInstances[s], item.customParams, item.customParamCount);
            }
        }
    } else if (!entry.overrideInstances.empty()) {
        for (std::uint32_t s = 0; s < item.materialCount; ++s) {
            filament::MaterialInstance* baseMi =
                resources_.ResolveMaterialInstance(item.materials[s]);
            if (baseMi) {
                rm.setMaterialInstanceAt(ri, s, baseMi);
            }
        }
        DestroyEntityOverrides(entry);
    }
}

std::size_t FilamentSceneSync::ActiveMaterialOverrideCount() const noexcept {
    std::size_t count = 0;
    for (const auto& kv : entities_) {
        for (const filament::MaterialInstance* mi : kv.second.overrideInstances) {
            if (mi != nullptr) {
                ++count;
            }
        }
    }
    return count;
}

void FilamentSceneSync::DestroyEntity(RetainedEntity& entry) noexcept {
    DestroyEntityOverrides(entry);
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

void FilamentSceneSync::DestroyLight(RetainedLight& entry) noexcept {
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

void FilamentSceneSync::ClearAllLights() noexcept {
    for (std::size_t i = 0; i < retainedLightCount_; ++i) {
        DestroyLight(retainedLights_[i]);
    }
    retainedLightCount_ = 0;
    activeDirectionalLightCount_ = 0;
    activePunctualLightCount_ = 0;
    lastClampedPunctualLights_ = 0;
    activeCsmShadows_ = false;
    activeCsmCascades_ = 0;
    activeCsmMapSize_ = 0;
    activeCsmFar_ = 0.0F;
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
    postProcessingStateInitialized_ = false;

    ClearAllLights();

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

namespace {

struct SelectedPunctual final {
    const RenderBackend::RenderLightItem* item = nullptr;
    float distSq = 0.0F;
};

[[nodiscard]] bool IsBetterDirectional(const RenderBackend::RenderLightItem& candidate,
                                       const RenderBackend::RenderLightItem& incumbent) noexcept {
    if (candidate.priority != incumbent.priority) {
        return candidate.priority > incumbent.priority;
    }
    return candidate.objectId < incumbent.objectId;
}

[[nodiscard]] bool IsBetterPunctual(const SelectedPunctual& a,
                                    const SelectedPunctual& b) noexcept {
    if (a.item->priority != b.item->priority) {
        return a.item->priority > b.item->priority;
    }
    const float distA = std::isfinite(a.distSq) ? a.distSq : 1e30F;
    const float distB = std::isfinite(b.distSq) ? b.distSq : 1e30F;
    if (distA != distB) {
        return distA < distB;
    }
    return a.item->objectId < b.item->objectId;
}

[[nodiscard]] filament::math::float3 SanitizeDirection(const Math::Vec3& dir) noexcept {
    const float lenSq = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
    if (!std::isfinite(lenSq) || lenSq <= 1e-12F) {
        return filament::math::float3{0.0F, 0.0F, -1.0F};
    }
    const float invLen = 1.0F / std::sqrt(lenSq);
    const filament::math::float3 out{dir.x * invLen, dir.y * invLen, dir.z * invLen};
    if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z)) {
        return filament::math::float3{0.0F, 0.0F, -1.0F};
    }
    return out;
}

[[nodiscard]] filament::LinearColor SanitizeColor(const Math::Vec3& color) noexcept {
    auto clamp01Plus = [](float c) noexcept {
        return (std::isfinite(c) && c >= 0.0F) ? c : 0.0F;
    };
    return filament::LinearColor{clamp01Plus(color.x), clamp01Plus(color.y), clamp01Plus(color.z)};
}

[[nodiscard]] float SanitizeNonNegative(float value, float fallback) noexcept {
    return (std::isfinite(value) && value >= 0.0F) ? value : fallback;
}

[[nodiscard]] float SanitizePositive(float value, float fallback) noexcept {
    return (std::isfinite(value) && value > 1e-4F) ? value : fallback;
}

[[nodiscard]] filament::LightManager::Type ToFilamentLightType(
    RenderBackend::RenderLightType type) noexcept {
    switch (type) {
    case RenderBackend::RenderLightType::Directional:
        return filament::LightManager::Type::DIRECTIONAL;
    case RenderBackend::RenderLightType::Spot:
        return filament::LightManager::Type::FOCUSED_SPOT;
    case RenderBackend::RenderLightType::Point:
    default:
        return filament::LightManager::Type::POINT;
    }
}

} // namespace

void FilamentSceneSync::ReconcileDirectionalLight(filament::Engine* engine, filament::Scene* scene,
                                                  const RenderBackend::RenderLightItem& item,
                                                  bool wantShadows, std::uint8_t csmCascades,
                                                  std::uint32_t csmMapSize,
                                                  float effectiveCsmFar) noexcept {
    const filament::LinearColor color = SanitizeColor(item.color);
    const float intensity = SanitizeNonNegative(item.intensity, 0.0F);
    const filament::math::float3 dir = SanitizeDirection(item.direction);

    auto findRetained = [&](std::uint64_t objectId) -> std::size_t {
        for (std::size_t i = 0; i < retainedLightCount_; ++i) {
            if (retainedLights_[i].objectId == objectId) {
                return i;
            }
        }
        return retainedLightCount_;
    };

    std::size_t idx = findRetained(item.objectId);
    if (idx == retainedLightCount_) {
        if (retainedLightCount_ < retainedLights_.size()) {
            RetainedLight entry{};
            entry.objectId = item.objectId;
            entry.entity = utils::EntityManager::get().create();
            entry.type = item.type;
            entry.castShadows = wantShadows;
            entry.csmCascades = wantShadows ? csmCascades : 0U;
            entry.csmMapSize = wantShadows ? csmMapSize : 0U;
            entry.csmFar = effectiveCsmFar;

            filament::LightManager::Builder builder(filament::LightManager::Type::DIRECTIONAL);
            builder.color(color).intensity(intensity).direction(dir).castShadows(wantShadows);
            if (wantShadows) {
                filament::LightManager::ShadowOptions shadowOptions{};
                shadowOptions.mapSize = csmMapSize;
                shadowOptions.shadowCascades = csmCascades;
                shadowOptions.shadowFar = effectiveCsmFar;
                if (csmCascades == 3U) {
                    shadowOptions.cascadeSplitPositions[0] = 0.125F;
                    shadowOptions.cascadeSplitPositions[1] = 0.40F;
                } else {
                    shadowOptions.cascadeSplitPositions[0] = 0.25F;
                }
                builder.shadowOptions(shadowOptions);
            }
            builder.build(*engine, entry.entity);
            scene->addEntity(entry.entity);
            retainedLights_[retainedLightCount_++] = entry;
        }
    } else {
        RetainedLight& entry = retainedLights_[idx];
        auto& lm = engine->getLightManager();
        const auto li = lm.getInstance(entry.entity);
        if (li) {
            lm.setColor(li, color);
            lm.setIntensity(li, intensity);
            lm.setDirection(li, dir);
        }
    }

    ++activeDirectionalLightCount_;
    if (wantShadows) {
        activeCsmShadows_ = true;
        activeCsmCascades_ = csmCascades;
        activeCsmMapSize_ = csmMapSize;
        activeCsmFar_ = effectiveCsmFar;
    }
}

void FilamentSceneSync::ReconcilePunctualLights(filament::Engine* engine, filament::Scene* scene,
                                                const RenderBackend::RenderLightItem& item) noexcept {
    const filament::LinearColor color = SanitizeColor(item.color);
    const float intensity = SanitizeNonNegative(item.intensity, 0.0F);
    const filament::math::float3 pos{
        std::isfinite(item.position.x) ? item.position.x : 0.0F,
        std::isfinite(item.position.y) ? item.position.y : 0.0F,
        std::isfinite(item.position.z) ? item.position.z : 0.0F,
    };
    const filament::math::float3 dir = SanitizeDirection(item.direction);
    const float falloff = SanitizePositive(item.falloffRadius, 10.0F);
    constexpr float kMaxConeRadians = 1.55F;
    const float outerCone =
        std::clamp(SanitizePositive(item.outerConeRadians, 0.65F), 0.002F, kMaxConeRadians);
    const float innerCone =
        std::clamp(SanitizePositive(item.innerConeRadians, 0.35F), 0.001F, outerCone);

    auto findRetained = [&](std::uint64_t objectId) -> std::size_t {
        for (std::size_t i = 0; i < retainedLightCount_; ++i) {
            if (retainedLights_[i].objectId == objectId) {
                return i;
            }
        }
        return retainedLightCount_;
    };

    std::size_t idx = findRetained(item.objectId);
    if (idx == retainedLightCount_) {
        if (retainedLightCount_ < retainedLights_.size()) {
            RetainedLight entry{};
            entry.objectId = item.objectId;
            entry.entity = utils::EntityManager::get().create();
            entry.type = item.type;
            entry.castShadows = false;
            entry.csmCascades = 0U;
            entry.csmMapSize = 0U;
            entry.csmFar = 0.0F;

            filament::LightManager::Builder builder(ToFilamentLightType(item.type));
            builder.color(color).intensity(intensity);
            if (item.type == RenderBackend::RenderLightType::Point) {
                builder.position(pos).falloff(falloff).castShadows(false);
            } else {
                builder.position(pos)
                    .direction(dir)
                    .falloff(falloff)
                    .spotLightCone(innerCone, outerCone)
                    .castShadows(false);
            }
            builder.build(*engine, entry.entity);
            scene->addEntity(entry.entity);
            retainedLights_[retainedLightCount_++] = entry;
        }
    } else {
        RetainedLight& entry = retainedLights_[idx];
        auto& lm = engine->getLightManager();
        const auto li = lm.getInstance(entry.entity);
        if (li) {
            lm.setColor(li, color);
            lm.setIntensity(li, intensity);
            if (item.type == RenderBackend::RenderLightType::Point) {
                lm.setPosition(li, pos);
                lm.setFalloff(li, falloff);
            } else {
                lm.setPosition(li, pos);
                lm.setDirection(li, dir);
                lm.setFalloff(li, falloff);
                lm.setSpotLightCone(li, innerCone, outerCone);
            }
        }
    }

    ++activePunctualLightCount_;
}

void FilamentSceneSync::ReconcileLights(filament::Engine* engine, filament::Scene* scene,
                                        const RenderBackend::RenderSceneSubmission& submission,
                                        const Math::Vec3& cameraWorldPos) noexcept {
    const auto profile = resources_.Uploads().QualityProfile();
    const bool isMobile = (profile == RenderBackend::RenderQualityProfile::MobileDefault);
    const std::size_t maxPunctual = isMobile ? 16U : RenderBackend::kMaxScenePunctualLights;
    const std::uint8_t csmCascades = isMobile ? 2U : 3U;
    const std::uint32_t csmMapSize = isMobile ? 1024U : 2048U;
    const float csmFar = isMobile ? 45.0F : 60.0F;

    const RenderBackend::RenderLightItem* selectedDirectional = nullptr;
    std::array<SelectedPunctual, RenderBackend::kMaxScenePunctualLights> selectedPunctual{};
    std::size_t selectedPunctualCount = 0;
    std::size_t clampedPunctual = 0;

    for (std::size_t i = 0; i < submission.lightCount; ++i) {
        const RenderBackend::RenderLightItem& item = submission.lights[i];
        if (item.type == RenderBackend::RenderLightType::Directional) {
            if (!selectedDirectional || IsBetterDirectional(item, *selectedDirectional)) {
                selectedDirectional = &item;
            }
            continue;
        }
        const float dx = item.position.x - cameraWorldPos.x;
        const float dy = item.position.y - cameraWorldPos.y;
        const float dz = item.position.z - cameraWorldPos.z;
        const float rawDistSq = dx * dx + dy * dy + dz * dz;
        const SelectedPunctual candidate{
            &item, std::isfinite(rawDistSq) ? rawDistSq : 1e30F};
        if (selectedPunctualCount < maxPunctual) {
            selectedPunctual[selectedPunctualCount++] = candidate;
        } else {
            ++clampedPunctual;
            std::size_t worstIdx = 0;
            for (std::size_t j = 1; j < selectedPunctualCount; ++j) {
                if (IsBetterPunctual(selectedPunctual[worstIdx], selectedPunctual[j])) {
                    worstIdx = j;
                }
            }
            if (IsBetterPunctual(candidate, selectedPunctual[worstIdx])) {
                selectedPunctual[worstIdx] = candidate;
            }
        }
    }

    std::sort(selectedPunctual.begin(),
              selectedPunctual.begin() + static_cast<std::ptrdiff_t>(selectedPunctualCount),
              IsBetterPunctual);

    std::array<const RenderBackend::RenderLightItem*, RenderBackend::kMaxSceneLights> ordered{};
    std::size_t orderedCount = 0;
    if (selectedDirectional) {
        ordered[orderedCount++] = selectedDirectional;
    }
    for (std::size_t i = 0; i < selectedPunctualCount; ++i) {
        ordered[orderedCount++] = selectedPunctual[i].item;
    }

    // Pass 1: mark retained lights that are still present and compatible, else remove stale ones.
    for (std::size_t i = 0; i < retainedLightCount_;) {
        bool keep = false;
        for (std::size_t j = 0; j < orderedCount; ++j) {
            const RenderBackend::RenderLightItem& item = *ordered[j];
            if (item.objectId == retainedLights_[i].objectId) {
                const bool wantShadows =
                    (item.type == RenderBackend::RenderLightType::Directional) && item.castShadows;
                const float effectiveCsmFar =
                    wantShadows ? (std::min)(SanitizePositive(item.shadowDistance, csmFar), csmFar)
                                : 0.0F;
                const bool configMatches =
                    retainedLights_[i].type == item.type &&
                    retainedLights_[i].castShadows == wantShadows &&
                    (!wantShadows || (retainedLights_[i].csmCascades == csmCascades &&
                                      retainedLights_[i].csmMapSize == csmMapSize &&
                                      retainedLights_[i].csmFar == effectiveCsmFar));
                keep = configMatches;
                break;
            }
        }
        if (!keep) {
            DestroyLight(retainedLights_[i]);
            const std::size_t last = retainedLightCount_ - 1U;
            if (i != last) {
                retainedLights_[i] = retainedLights_[last];
            }
            retainedLights_[last] = RetainedLight{};
            --retainedLightCount_;
        } else {
            ++i;
        }
    }

    // Pass 2: create new lights or update existing lights in-place.
    activeDirectionalLightCount_ = 0;
    activePunctualLightCount_ = 0;
    lastClampedPunctualLights_ = clampedPunctual;
    activeCsmShadows_ = false;
    activeCsmCascades_ = 0;
    activeCsmMapSize_ = 0;
    activeCsmFar_ = 0.0F;

    for (std::size_t j = 0; j < orderedCount; ++j) {
        const RenderBackend::RenderLightItem& item = *ordered[j];
        if (item.type == RenderBackend::RenderLightType::Directional) {
            const bool wantShadows = item.castShadows;
            const float effectiveCsmFar =
                wantShadows ? (std::min)(SanitizePositive(item.shadowDistance, csmFar), csmFar) : 0.0F;
            ReconcileDirectionalLight(engine, scene, item, wantShadows, csmCascades, csmMapSize,
                                      effectiveCsmFar);
        } else {
            ReconcilePunctualLights(engine, scene, item);
        }
    }
}

RenderBackend::SubmitResult FilamentSceneSync::SyncRenderableItems(
    const RenderBackend::RenderDrawItem* items, std::size_t itemCount,
    filament::Engine* engine, filament::Scene* scene) noexcept {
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
            if (!isNew) {
                DestroyEntityOverrides(entry);
                if (rm.hasComponent(entry.entity)) {
                    rm.destroy(entry.entity);
                }
            }
            filament::RenderableManager::Builder builder(meshRec.sectionCount);
            builder.boundingBox(meshRec.bounds)
                .culling(true)
                .castShadows(true)
                .receiveShadows(true);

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

        SyncEntityMaterialOverrides(entry, item, engine);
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

    return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
}

void FilamentSceneSync::SyncViewAndPostProcess(const RenderBackend::RenderFrameView& view,
                                                filament::Renderer* renderer,
                                                filament::View* fview,
                                                filament::Camera* camera,
                                                const filament::math::mat4& cameraModelMat) noexcept {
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

    // Apply physical exposure: EV100 -> N=1.0, t=2^-EV100, ISO=100 so Filament's
    // Exposure::ev100(camera) == ev100 and linear exposure == 1 / (1.2 * 2^EV100).
    const float rawEv100 = std::isfinite(view.exposureEv100) ? view.exposureEv100 : 13.5F;
    const float ev100 = std::clamp(rawEv100, -10.0F, 30.0F);
    const float pow2Ev = std::pow(2.0F, ev100);
    const float linearExposure = 1.0F / (1.2F * pow2Ev);
    camera->setExposure(1.0F, 1.0F / pow2Ev, 100.0F);
    lastLinearExposure_ = linearExposure;

    // Apply tone mapping, post-processing, and anti-aliasing only on state change (zero per-frame
    // state churn). Filament ignores ColorGrading and FXAA when post-processing is disabled.
    if (!postProcessingStateInitialized_ || activeToneMapping_ != view.toneMapping) {
        if (view.toneMapping == RenderBackend::ToneMappingMode::AcesFilmic) {
            fview->setPostProcessingEnabled(true);
            fview->setColorGrading(device_.ColorGrading());
            fview->setAntiAliasing(filament::View::AntiAliasing::FXAA);
            filament::View::MultiSampleAntiAliasingOptions msaa{};
            msaa.enabled = true;
            msaa.sampleCount = 4;
            fview->setMultiSampleAntiAliasingOptions(msaa);
        } else {
            fview->setPostProcessingEnabled(false);
            fview->setColorGrading(nullptr);
            fview->setAntiAliasing(filament::View::AntiAliasing::NONE);
            filament::View::MultiSampleAntiAliasingOptions msaa{};
            msaa.enabled = false;
            fview->setMultiSampleAntiAliasingOptions(msaa);
        }
        activeToneMapping_ = view.toneMapping;
        postProcessingStateInitialized_ = true;
    }
}

void FilamentSceneSync::SyncEnvironmentAndSkybox(const RenderBackend::RenderFrameView& view,
                                                 filament::Engine* engine,
                                                 filament::Scene* scene) noexcept {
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
}

RenderBackend::SubmitResult
FilamentSceneSync::SubmitScene(const RenderBackend::RenderSceneSubmission& submission,
                                std::uint64_t& outSubmissionSerial) {
    outSubmissionSerial = 0;
    const RenderBackend::RenderFrameView& view = submission.view;
    const RenderBackend::RenderDrawItem* items = submission.items;
    const std::size_t itemCount = submission.itemCount;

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
    if (submission.lightCount > 0 && !submission.lights) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                              "FilamentSceneSync.SubmitScene",
                                              "Null light items pointer with non-zero count.")};
    }

    resources_.BeginFrameBudget();
    resources_.PollFences();
    ++syncTick_;

    const RenderBackend::SubmitResult renderResult = SyncRenderableItems(items, itemCount, engine, scene);
    if (renderResult.status == RenderBackend::SubmitStatus::Failed) {
        return renderResult;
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

    const Math::Vec3 cameraWorldPos{
        static_cast<float>(cameraModelMat[3][0]),
        static_cast<float>(cameraModelMat[3][1]),
        static_cast<float>(cameraModelMat[3][2]),
    };
    ReconcileLights(engine, scene, submission, cameraWorldPos);

    SyncViewAndPostProcess(view, renderer, fview, camera, cameraModelMat);
    SyncEnvironmentAndSkybox(view, engine, scene);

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
