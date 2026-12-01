#pragma once
#include "PlayWorldState.h"
namespace JetEngine::GameFramework::Detail {
inline bool EmptyVisual(PlayVisual visual) noexcept {
    return !visual.mesh.IsValid() && !visual.material.IsValid();
}
inline bool SameVisual(PlayVisual a, PlayVisual b) noexcept {
    return a.mesh == b.mesh && a.material == b.material;
}
}
