#include "RenderSceneBuilder.h"
#include <new>

namespace JetEngine::RenderCore {

namespace {

[[nodiscard]] bool IsHigherPriorityLight(const RenderSceneLight& candidate,
                                         const RenderSceneLight& incumbent) noexcept {
    if (candidate.priority != incumbent.priority) {
        return candidate.priority > incumbent.priority;
    }
    return candidate.objectId < incumbent.objectId;
}

[[nodiscard]] bool IsHigherPrioritySkyLight(const RenderSceneSkyLight& candidate,
                                            const RenderSceneSkyLight& incumbent) noexcept {
    if (candidate.priority != incumbent.priority) {
        return candidate.priority > incumbent.priority;
    }
    return candidate.objectId < incumbent.objectId;
}

} // namespace

void RenderSceneBuilder::Begin() noexcept {
    // clear() keeps the vector's capacity, so a steady-state frame refills
    // storage that already exists and allocates nothing (research R6).
    target_.Clear();
    target_.view = RenderView{};
    target_.scope = {};
    target_.lightCount = 0;
    target_.skyLight = RenderSceneSkyLight{};
    scopes_ = {};
    droppedCount_ = 0;
    punctualLightCount_ = 0;
    directionalLightIndex_ = 0;
    hasDirectionalLight_ = false;
}

void RenderSceneBuilder::SetView(const RenderView& view) noexcept {
    target_.view = view;
}

bool RenderSceneBuilder::AddItem(std::uint64_t objectId, const Math::Mat4& world,
                                 RenderContent content, Asset::AssetScope scope,
                                 const RenderBackend::MaterialParamValue* customParams,
                                 std::uint32_t customParamCount) {
    RenderItem item{};
    item.objectId = objectId;
    item.world = world;
    item.content = content;
    item.scope = scope;
    if (customParams && customParamCount > 0) {
        item.customParamOffset = static_cast<std::uint32_t>(target_.customParams.size());
        item.customParamCount = customParamCount;
        try {
            target_.customParams.insert(target_.customParams.end(), customParams, customParams + customParamCount);
        } catch (const std::bad_alloc&) {
            ++droppedCount_;
            return false;
        }
    }
    try {
        target_.items.push_back(item);
    } catch (const std::bad_alloc&) {
        ++droppedCount_;
        return false;
    }
    return true;
}

bool RenderSceneBuilder::AddLight(const RenderSceneLight& light) noexcept {
    if (light.type == RenderBackend::RenderLightType::Directional) {
        if (!hasDirectionalLight_) {
            if (target_.lightCount >= target_.lights.size()) {
                return false;
            }
            directionalLightIndex_ = target_.lightCount;
            target_.lights[target_.lightCount++] = light;
            hasDirectionalLight_ = true;
            return true;
        }
        if (IsHigherPriorityLight(light, target_.lights[directionalLightIndex_])) {
            target_.lights[directionalLightIndex_] = light;
            return true;
        }
        return false;
    }

    if (punctualLightCount_ < RenderBackend::kMaxScenePunctualLights &&
        target_.lightCount < target_.lights.size()) {
        target_.lights[target_.lightCount++] = light;
        ++punctualLightCount_;
        return true;
    }

    // Overflow: replace the lowest-priority punctual light if candidate beats it.
    std::size_t worstIndex = target_.lights.size();
    for (std::size_t i = 0; i < target_.lightCount; ++i) {
        if (target_.lights[i].type == RenderBackend::RenderLightType::Directional) {
            continue;
        }
        if (worstIndex == target_.lights.size() ||
            IsHigherPriorityLight(target_.lights[worstIndex], target_.lights[i])) {
            worstIndex = i;
        }
    }
    if (worstIndex < target_.lightCount &&
        IsHigherPriorityLight(light, target_.lights[worstIndex])) {
        target_.lights[worstIndex] = light;
        return true;
    }
    return false;
}

void RenderSceneBuilder::SetSkyLight(const RenderSceneSkyLight& skyLight) noexcept {
    if (!skyLight.enabled) {
        return;
    }
    if (!target_.skyLight.enabled || IsHigherPrioritySkyLight(skyLight, target_.skyLight)) {
        target_.skyLight = skyLight;
    }
}

std::size_t RenderSceneBuilder::ItemCount() const noexcept {
    return target_.items.size();
}

std::size_t RenderSceneBuilder::LightCount() const noexcept {
    return target_.lightCount;
}

std::size_t RenderSceneBuilder::DroppedCount() const noexcept {
    return droppedCount_;
}

} // namespace JetEngine::RenderCore
