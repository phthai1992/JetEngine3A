#pragma once
#include "IGameInstanceSource.h"
#include "AssetSessionService.h"
#include "PlayTypeRegistry.h"
#include "PlayLevel.h"
namespace JetEngine::GameFramework {
// Application-owned storage, borrowed by a fresh provider until its checked
// close. All plan/config/scratch blocks and their overhead fit this reservation.
// No worker may retain this borrow after provider drain; owner thread only.
struct PlayPlanStorage {std::uint8_t* data=nullptr;std::size_t size=0;};
struct PlayContentAttempt {Asset::AssetId world{},level{};EngineRuntime::ContentOperationId operation{};};
class IPlayLevelContentSession {
public:
    virtual ~IPlayLevelContentSession()=default;
    virtual Core::RuntimeResult Configure(PlayTypeRegistry&){return Core::RuntimeResult::Success();}
    virtual Core::RuntimeResult PrepareStartup(Asset::AssetId,Asset::AssetAccess,EngineRuntime::LevelOperationStatus&){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Startup","No startup provider.",Core::RuntimeResultSeverity::Recoverable);}
    virtual std::string_view WorldName()const noexcept{return {};}
    virtual EngineRuntime::InitialLevelSet InitialLevels()const noexcept{return {};}
    virtual Core::RuntimeResult Populate(std::uint32_t,PlayLevel,PlayViewpoint&){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Populate","No saved population.",Core::RuntimeResultSeverity::Recoverable);}
    virtual void ReleaseStartup()noexcept{}
    virtual Core::RuntimeResult PrepareWorld(const PlayContentAttempt& a,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus& status){return PrepareStartup(a.world,access,status);}
    virtual EngineRuntime::GameCleanupResult FinishWorld(EngineRuntime::ContentOperationId,bool){ReleaseStartup();return {};}
    virtual Core::RuntimeResult HoldLevel(std::uint32_t,Asset::AssetAccess){return Core::RuntimeResult::Success();}
    virtual void ReleaseResident(std::uint32_t)noexcept{}
    virtual EngineRuntime::ContentMemoryStatistics ContentMemory()const noexcept{return {};}
    // Declared-slot attempt, scoped to one native preparation. Status/payloads
    // are copied or call-borrowed; ReleaseLevel drops only that attempt's plan.
    virtual Core::RuntimeResult PrepareLevel(const PlayContentAttempt& a,Asset::AssetAccess access,EngineRuntime::LevelOperationStatus&){return Prepare(a,access);}
    virtual EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId id){auto r=Cancel(id);return {r,bool(r)};}
    virtual Core::RuntimeResult PopulationRequirements(std::uint32_t,std::uint32_t& count,std::size_t& bytes)const{count=0;bytes=0;return Core::RuntimeResult::Success();}
    virtual Core::RuntimeResult Prepare(const PlayContentAttempt&,Asset::AssetAccess){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Prepare","No content preparation provider.",Core::RuntimeResultSeverity::Recoverable);}
    virtual Core::RuntimeResult Cancel(EngineRuntime::ContentOperationId){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Cancel","No content attempt.",Core::RuntimeResultSeverity::Recoverable);}
    // Failed result and release safety are independent. False retains the
    // provider/application storage for explicit retry, never destructor hooks.
    virtual EngineRuntime::GameCleanupResult CloseChecked()=0;
};
class IPlayLevelContentFactory {
public:
    virtual ~IPlayLevelContentFactory()=default;
    virtual std::size_t MetadataBytes()const noexcept{return 0;}
    // Transfer a fresh idle provider on success; no asynchronous work may begin
    // in this factory. Failed/null/throwing provisional outputs are destroyed.
    virtual Core::RuntimeResult CreateSession(PlayPlanStorage,Core::Owned<IPlayLevelContentSession>& out)=0;
};
}
