#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "Core/Public/Math.h"
#include "SceneComponent.h"

#include <cstdint>

namespace JetEngine::GameFramework {
namespace Detail {
class LightDomain;
}

enum class LightKind : std::uint8_t {
    Directional = 0,
    Point = 1,
    Spot = 2,
};

struct LightBaseSettings final {
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensity = 1000.0F;
    std::int32_t priority = 0;
    bool enabled = true;
};

// Lightweight base class for dynamic scene lights routed to LightDomain
// (ADR-0035, kLightDomainSlot = 2).
class LightComponent : public SceneComponent {
    JET_OBJECT_BODY(LightComponent, SceneComponent)
public:
    [[nodiscard]] LightKind Kind() const noexcept {
        return kind_;
    }
    Core::RuntimeResult GetBaseSettings(LightBaseSettings& out) const;
    Core::RuntimeResult SetBaseSettings(const LightBaseSettings& value);

protected:
    explicit LightComponent(LightKind kind = LightKind::Point,
                            const LightBaseSettings& base = {}) noexcept
        : kind_(kind), base_(base) {
    }

    LightKind kind_ = LightKind::Point;
    LightBaseSettings base_{};

private:
    friend class Detail::LightDomain;
};

} // namespace JetEngine::GameFramework
