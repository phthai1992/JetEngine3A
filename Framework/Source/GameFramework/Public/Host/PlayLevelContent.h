#pragma once
#include "IGameInstanceSource.h"
#include "AssetSessionService.h"
namespace JetEngine::GameFramework {
// Application-owned storage, borrowed by a fresh provider until its checked
// close. All plan/config/scratch blocks and their overhead fit this reservation.
// No worker may retain this borrow after provider drain; owner thread only.
struct PlayPlanStorage {std::uint8_t* data=nullptr;std::size_t size=0;};
struct PlayContentAttempt {Asset::AssetId world{},level{};EngineRuntime::ContentOperationId operation{};};
class IPlayLevelContentSession {
public:
    virtual ~IPlayLevelContentSession()=default;
    virtual Core::RuntimeResult Prepare(const PlayContentAttempt&,Asset::AssetAccess){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Prepare","No content preparation provider.",Core::RuntimeResultSeverity::Recoverable);}
    virtual Core::RuntimeResult Cancel(EngineRuntime::ContentOperationId){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,"Play.Content.Cancel","No content attempt.",Core::RuntimeResultSeverity::Recoverable);}
    // Failed result and release safety are independent. False retains the
    // provider/application storage for explicit retry, never destructor hooks.
    virtual EngineRuntime::GameCleanupResult CloseChecked()=0;
};
class IPlayLevelContentFactory {
public:
    virtual ~IPlayLevelContentFactory()=default;
    // Transfer a fresh idle provider on success; no asynchronous work may begin
    // in this factory. Failed/null/throwing provisional outputs are destroyed.
    virtual Core::RuntimeResult CreateSession(PlayPlanStorage,Core::Owned<IPlayLevelContentSession>& out)=0;
};
}
