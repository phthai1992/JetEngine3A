#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "SceneComponent.h"

namespace JetEngine::GameFramework {
namespace Detail {
class CameraDomain;
}
struct CameraSettings final {
    float verticalFovRadians = 1.0f, nearPlane = 0.1f, farPlane = 1000.0f;
    float exposureEv100 = 13.5f;
};
// Perspective settings are copied at construction, checked before Prepare and
// on every write. Configuration never selects a view. Checked operations share
// SceneComponent's thread, callback, issuer and final-read lifetime rules.
class CameraComponent : public SceneComponent {
    JET_OBJECT_BODY(CameraComponent, SceneComponent)
public:
    explicit CameraComponent(const CameraSettings& settings = {}) : settings_(settings) {
    }
    Core::RuntimeResult GetPerspective(CameraSettings&) const;
    Core::RuntimeResult SetPerspective(const CameraSettings&);

private:
    friend class Detail::CameraDomain;
    CameraSettings settings_{};
};
}
