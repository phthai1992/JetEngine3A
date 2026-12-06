#pragma once

#include "RenderScene.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore {

// The only writer of a RenderScene. Constructed on the stack for one Extract
// phase over a scene it does not own; the reference must outlive it, which the
// engine guarantees by constructing it inside the phase. Never stored, never
// returned, never copied.
class RenderSceneBuilder final {
public:
    explicit RenderSceneBuilder(RenderScene& target) noexcept : target_(target) {
    }

    RenderSceneBuilder(const RenderSceneBuilder&) = delete;
    RenderSceneBuilder& operator=(const RenderSceneBuilder&) = delete;

    // Clears items without releasing capacity and resets the view to identity.
    // Called by the engine before the game is asked; a game never calls it.
    void Begin() noexcept;

    // Last call wins. A frame in which this is never called draws nothing,
    // which is the correct outcome when a viewpoint cannot be resolved.
    void SetView(const RenderView& view) noexcept;

    // Appends without a population cap. Allocation failure is counted and
    // rejects the whole frame at the runtime boundary, never partial drawing.
    bool AddItem(std::uint64_t objectId, const Math::Mat4& world, RenderContent content = {},
                 Asset::AssetScope scope = {}, const RenderBackend::MaterialParamValue* customParams = nullptr,
                 std::uint32_t customParamCount = 0);

    void SetContentScopes(const std::array<Asset::AssetScope, 16>& scopes) noexcept {
        scopes_ = scopes;
    }
    bool AddScopedItem(std::uint32_t scopeIndex, std::uint64_t objectId, const Math::Mat4& world,
                       RenderContent content) {
        if (scopeIndex >= scopes_.size()) {
            ++droppedCount_;
            return false;
        }
        return AddItem(objectId, world, content, scopes_[scopeIndex]);
    }
    // Appends a scene light into the inline fixed-capacity buffer (zero heap
    // allocation). Multiple Directional lights resolve deterministically by
    // (priority desc, objectId asc). Punctual lights are bounded by
    // kMaxScenePunctualLights using the same deterministic tie-break.
    bool AddLight(const RenderSceneLight& light) noexcept;

    // Selects the active SkyLight deterministically by (priority desc, objectId asc)
    // among enabled submissions.
    void SetSkyLight(const RenderSceneSkyLight& skyLight) noexcept;

    [[nodiscard]] std::size_t ItemCount() const noexcept;
    [[nodiscard]] std::size_t LightCount() const noexcept;
    [[nodiscard]] std::size_t DroppedCount() const noexcept;

private:
    RenderScene& target_;
    std::size_t droppedCount_ = 0;
    std::size_t punctualLightCount_ = 0;
    std::size_t directionalLightIndex_ = 0;
    bool hasDirectionalLight_ = false;
    std::array<Asset::AssetScope, 16> scopes_{};
};

} // namespace JetEngine::RenderCore
