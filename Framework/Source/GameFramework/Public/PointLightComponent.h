#pragma once
#include "LightComponent.h"

namespace JetEngine::GameFramework {

struct PointLightSettings final {
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensityLumens = 1000.0F;
    float falloffRadius = 10.0F;
    std::int32_t priority = 0;
    bool enabled = true;
};

class PointLightComponent : public LightComponent {
    JET_OBJECT_BODY(PointLightComponent, LightComponent)
public:
    explicit PointLightComponent(const PointLightSettings& settings = {}) noexcept
        : LightComponent(LightKind::Point,
                         LightBaseSettings{settings.color, settings.intensityLumens,
                                           settings.priority, settings.enabled}),
          falloffRadius_(settings.falloffRadius) {
    }

    Core::RuntimeResult GetSettings(PointLightSettings& out) const;
    Core::RuntimeResult SetSettings(const PointLightSettings& value);

private:
    friend class Detail::LightDomain;
    float falloffRadius_ = 10.0F;
};

} // namespace JetEngine::GameFramework
