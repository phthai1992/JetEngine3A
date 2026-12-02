#pragma once
#include "LightComponent.h"

namespace JetEngine::GameFramework {

struct SpotLightSettings final {
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensityLumens = 1500.0F;
    float falloffRadius = 15.0F;
    float innerConeRadians = 0.35F;
    float outerConeRadians = 0.65F;
    std::int32_t priority = 0;
    bool enabled = true;
};

class SpotLightComponent : public LightComponent {
    JET_OBJECT_BODY(SpotLightComponent, LightComponent)
public:
    explicit SpotLightComponent(const SpotLightSettings& settings = {}) noexcept
        : LightComponent(LightKind::Spot,
                         LightBaseSettings{settings.color, settings.intensityLumens,
                                           settings.priority, settings.enabled}),
          falloffRadius_(settings.falloffRadius),
          innerConeRadians_(settings.innerConeRadians),
          outerConeRadians_(settings.outerConeRadians) {
    }

    Core::RuntimeResult GetSettings(SpotLightSettings& out) const;
    Core::RuntimeResult SetSettings(const SpotLightSettings& value);

private:
    friend class Detail::LightDomain;
    float falloffRadius_ = 15.0F;
    float innerConeRadians_ = 0.35F;
    float outerConeRadians_ = 0.65F;
};

} // namespace JetEngine::GameFramework
