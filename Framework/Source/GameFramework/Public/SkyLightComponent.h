#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "AssetId.h"
#include "Core/Public/Math.h"
#include "SceneComponent.h"

#include <cstdint>

namespace JetEngine::GameFramework {
namespace Detail {
class SkyLightDomain;
}

struct SkyLightSettings final {
    Asset::AssetId environmentAsset{};
    float intensityLux = 30000.0F;
    float yawRadians = 0.0F;
    Math::Vec3 solidColor{0.025F, 0.045F, 0.09F};
    bool showSkybox = true;
    std::int32_t priority = 0;
    bool enabled = true;
};

// Standalone SkyLight component routed to SkyLightDomain
// (ADR-0035, kSkyLightDomainSlot = 3).
class SkyLightComponent : public SceneComponent {
    JET_OBJECT_BODY(SkyLightComponent, SceneComponent)
public:
    explicit SkyLightComponent(const SkyLightSettings& settings = {}) noexcept
        : settings_(settings) {
    }

    Core::RuntimeResult GetSettings(SkyLightSettings& out) const;
    Core::RuntimeResult SetSettings(const SkyLightSettings& value);

private:
    friend class Detail::SkyLightDomain;
    SkyLightSettings settings_{};
};

} // namespace JetEngine::GameFramework
