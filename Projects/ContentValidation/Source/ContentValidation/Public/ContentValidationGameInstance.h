#pragma once
#include "IGameInstance.h"
#include "ProjectContent.h"
namespace JetEngine::ContentValidation {
class ContentValidationGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override;
    World::WorldDesc StartupWorld() const override;
    Core::RuntimeResult OnWorldOpening(World::World&,const World::WorldDesc&) override;
    void OnWorldAssetScope(Asset::AssetAccess access)override{assets_=access;}
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&)override;
    void OnWorldClosing(World::World&,ObjectRuntime::ObjectCloseAccess) noexcept override;
    void OnShutdown() noexcept override;
    EngineRuntime::ViewpointDesc CurrentViewpoint() const override;
private:
    const Asset::ProjectContentDesc* content_=nullptr;Asset::AssetAccess assets_{};
    std::array<Asset::AssetDemand,3> demands_{};World::EntityId viewpoint_{};
};
EngineRuntime::GameInstancePtr CreateContentValidationGameInstance();
}
