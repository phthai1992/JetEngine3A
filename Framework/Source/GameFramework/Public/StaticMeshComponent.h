#pragma once
#include "SceneComponent.h"

namespace JetEngine::GameFramework {
struct StaticMeshSettings final { PlayVisual visual{}; bool visible=true; };
// Whole mesh + one material, owned by this native component. Selection survives
// hiding; display readiness is a qualified observation, independent of Ready.
// Checked operations require the current owner-thread callback/issuer. Rejected
// reads leave outputs unchanged; Stop/Release may read the final copied state.
class StaticMeshComponent : public SceneComponent {
    JET_OBJECT_BODY(StaticMeshComponent,SceneComponent)
public:
    explicit StaticMeshComponent(const StaticMeshSettings& settings={}) : visual_(settings.visual),visible_(settings.visible) {}
    Core::RuntimeResult GetVisual(PlayVisual&)const;
    Core::RuntimeResult SetVisual(PlayVisual);
    Core::RuntimeResult SetMesh(Asset::AssetId);
    Core::RuntimeResult SetMaterial(Asset::AssetId);
    Core::RuntimeResult ClearVisual();
    Core::RuntimeResult SetVisible(bool);
    Core::RuntimeResult GetVisualStatus(PlayVisualStatus&)const;
private:
    friend class Detail::PlayWorldState;
    PlayVisual visual_{};
    PlayVisualStatus status_{};
    bool visible_=true;
};
}
