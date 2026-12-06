#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include "RenderHandle.h"
#include "RenderSurfaceTypes.h"
#include "RenderMaterialTypes.h"
#include "Core/Public/Math.h"
#include "Core/Public/RuntimeResult.h"

namespace JetEngine::RenderBackend {

enum class RenderQualityProfile : std::uint8_t {
    DesktopDefault,
    MobileDefault,
};

enum class ToneMappingMode : std::uint8_t {
    AcesFilmic = 0,
    Linear = 1,
};

enum class RenderLightType : std::uint8_t {
    Directional = 0,
    Point = 1,
    Spot = 2,
};

inline constexpr std::size_t kMaxScenePunctualLights = 32;
inline constexpr std::size_t kMaxSceneLights = 33;

struct RenderLightItem final {
    std::uint64_t objectId = 0;
    RenderLightType type = RenderLightType::Point;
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

struct RenderSkyLightState final {
    EnvironmentHandle environment{};
    float intensityLux = 30000.0F;
    float yawRadians = 0.0F;
    Color solidColor{0.025F, 0.045F, 0.09F, 1.0F};
    bool showSkybox = true;
    bool enabled = false;
};

struct RenderFrameView final {
    Math::Mat4 view = Math::Mat4::Identity();
    Math::Mat4 projection = Math::Mat4::Identity();
    std::uint32_t viewportWidth = 0;
    std::uint32_t viewportHeight = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t frameNumber = 0;
    std::uint64_t deviceEpoch = 0;
    Color clearColor{0.025F, 0.045F, 0.09F, 1.0F};
    float exposureEv100 = 13.5F;
    ToneMappingMode toneMapping = ToneMappingMode::AcesFilmic;
    RenderSkyLightState skyLight{};
};

struct RenderDrawItem final {
    std::uint64_t objectId = 0;
    Math::Mat4 worldTransform = Math::Mat4::Identity();
    MeshHandle mesh{};
    const MaterialInstanceHandle* materials = nullptr;
    std::uint32_t materialCount = 0;
    const MaterialParamValue* customParams = nullptr;
    std::uint32_t customParamCount = 0;
};

struct RenderSceneSubmission final {
    RenderFrameView view{};
    const RenderDrawItem* items = nullptr;
    std::size_t itemCount = 0;
    const RenderLightItem* lights = nullptr;
    std::size_t lightCount = 0;
};

enum class SubmitStatus : std::uint8_t {
    Submitted,
    Skipped,
    Failed,
};

struct SubmitResult final {
    SubmitStatus status = SubmitStatus::Skipped;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
};

} // namespace JetEngine::RenderBackend
