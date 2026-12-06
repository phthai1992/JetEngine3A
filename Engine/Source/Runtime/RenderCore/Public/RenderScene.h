#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0009, 0031, 0034

#include "Core/Public/Math.h"
#include "RenderBackendTypes.h"
#include "RenderContent.h"
#include "AssetSessionService.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace JetEngine::RenderCore {

// The frame's viewpoint, as matrices only. Which entity supplied it, and the
// field of view that shaped it, are game-side facts that never cross here.
//
// WARNING (ADR-0006): the math value types are SIMD-aligned and their default
// constructors deliberately leave garbage. Every Math::Mat4 in this module --
// storage, locals, and test fixtures alike -- is explicitly initialized.
struct RenderView final {
    Math::Mat4 view = Math::Mat4::Identity();
    Math::Mat4 projection = Math::Mat4::Identity();
    float exposureEv100 = 13.5F;
    RenderBackend::ToneMappingMode toneMapping = RenderBackend::ToneMappingMode::AcesFilmic;
};

// One thing to draw. objectId is opaque: it orders and names the item for
// diagnostics and must never be resolved back against a World.
struct RenderItem final {
    std::uint64_t objectId = 0;
    Math::Mat4 world = Math::Mat4::Identity();
    RenderContent content{};
    Asset::AssetScope scope{}; // exact lower-service content demand; no native Level identity
    std::uint32_t customParamOffset = 0;
    std::uint32_t customParamCount = 0;
};

struct RenderSceneLight final {
    std::uint64_t objectId = 0;
    RenderBackend::RenderLightType type = RenderBackend::RenderLightType::Point;
    Math::Vec3 position{0.0F, 0.0F, 0.0F};
    Math::Vec3 direction{0.0F, 0.0F, -1.0F};
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensity = 1000.0F;
    float falloffRadius = 10.0F;
    float innerConeRadians = 0.35F;
    float outerConeRadians = 0.65F;
    std::int32_t priority = 0;
    bool castShadows = false;
    float shadowDistance = 60.0F;
};

struct RenderSceneSkyLight final {
    Asset::AssetId environmentAsset{};
    float intensityLux = 30000.0F;
    float yawRadians = 0.0F;
    RenderBackend::Color solidColor{0.025F, 0.045F, 0.09F, 1.0F};
    bool showSkybox = true;
    std::int32_t priority = 0;
    std::uint64_t objectId = 0;
    bool enabled = false;
};

// Immutable per-frame snapshot. Owned by EngineRuntime for the whole session
// and refilled every frame. Valid from the start of the Extract phase until
// the end of the Render phase of the same frame; reading it outside that
// window is a contract violation. It holds no pointer, no EntityId, and
// nothing requiring a World to interpret -- that rule is what lets Render move
// to another thread later without a contract change (ADR-0009).
struct RenderScene final {
    RenderView view{};
    std::vector<RenderItem> items{};
    std::vector<RenderBackend::MaterialParamValue> customParams{};
    Asset::AssetScope scope{};
    std::array<RenderSceneLight, RenderBackend::kMaxSceneLights> lights{};
    std::size_t lightCount = 0;
    RenderSceneSkyLight skyLight{};

    void Clear() noexcept {
        items.clear();
        customParams.clear();
    }
};

// Upload batch size, never a scene population cap. The renderer splits a full
// snapshot into independent constants/bindings within common uniform limits.
inline constexpr std::size_t kUploadBatchItems = 128;
inline constexpr std::size_t kMaxItems = kUploadBatchItems; // predecessor source spelling

} // namespace JetEngine::RenderCore
