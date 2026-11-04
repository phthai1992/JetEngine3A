#pragma once
#include "WorldDocument.h"
#include "PreparedLevel.h"
namespace JetEngine::SceneFramework::Detail {
class LevelContentSession final:public GameFramework::IPlayLevelContentSession {
public:
    LevelContentSession(GameFramework::PlayPlanStorage,const Asset::ProjectContentDesc&,const WorldTypeRegistry&,GameFramework::PlayLimits);
    Core::RuntimeResult Configure(GameFramework::PlayTypeRegistry&)override;
    Core::RuntimeResult PrepareStartup(Asset::AssetId,Asset::AssetAccess,EngineRuntime::LevelOperationStatus&)override;
    std::string_view WorldName()const noexcept override{return {world_.name.data(),world_.nameBytes};}
    EngineRuntime::InitialLevelSet InitialLevels()const noexcept override;
    Core::RuntimeResult Populate(std::uint32_t,GameFramework::PlayLevel,GameFramework::PlayViewpoint&)override;
    void ReleaseStartup()noexcept override;
    EngineRuntime::GameCleanupResult CloseChecked()override;
private:
    void ReleaseDemands()noexcept;
    const Asset::ProjectContentDesc& catalog_;const WorldTypeRegistry& registry_;PlanPool pool_;
    GameFramework::PlayLimits limits_{};
    WorldDocument world_{};Asset::AssetId worldId_{};Asset::AssetAccess access_{};
    Asset::AssetDemand rootDemand_{};std::array<Asset::AssetDemand,4> demands_{};
    std::array<Core::Owned<PreparedLevel>,4> plans_{};std::array<std::uint32_t,4> slots_{};
    std::uint32_t required_=0;bool rootReady_=false,failed_=false,complete_=false;Core::RuntimeResult error_=Core::RuntimeResult::Success();
};
}
