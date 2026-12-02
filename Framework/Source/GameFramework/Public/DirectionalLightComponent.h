#pragma once
#include "LightComponent.h"

namespace JetEngine::GameFramework {

struct DirectionalLightSettings final {
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensityLux = 100000.0F;
    std::int32_t priority = 0;
    bool castShadows = true;
    float shadowDistance = 60.0F;
    bool enabled = true;
};

class DirectionalLightComponent : public LightComponent {
    JET_OBJECT_BODY(DirectionalLightComponent, LightComponent)
public:
    explicit DirectionalLightComponent(const DirectionalLightSettings& settings = {}) noexcept
        : LightComponent(LightKind::Directional,
                         LightBaseSettings{settings.color, settings.intensityLux,
                                           settings.priority, settings.enabled}),
          castShadows_(settings.castShadows),
          shadowDistance_(settings.shadowDistance) {
    }

    Core::RuntimeResult GetSettings(DirectionalLightSettings& out) const;
    Core::RuntimeResult SetSettings(const DirectionalLightSettings& value);

private:
    friend class Detail::LightDomain;
    bool castShadows_ = true;
    float shadowDistance_ = 60.0F;
};

} // namespace JetEngine::GameFramework
