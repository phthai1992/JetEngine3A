#pragma once
#include "PlayGame.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework::Detail {
class PlaySessionAdapter final : public EngineRuntime::IGameInstance {
    friend class PlayWorldState;
public:
    PlaySessionAdapter(PlayAccessArena&,AccessKey,Core::Owned<PlayGame>,const PlayLimits&,Core::Owned<IPlayLevelContentSession> content={});
    ~PlaySessionAdapter() override;
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override;
    World::WorldDesc StartupWorld()const override;
    void OnWorldAssetScope(Asset::AssetAccess access)override{if(arena_.OnOwnerThread())openingAssets_=access;}
    Core::RuntimeResult OnWorldOpening(World::World&,const World::WorldDesc&)override;
    Core::RuntimeResult OnWorldReady(World::World&)override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&)override;
    EngineRuntime::GameCleanupResult OnWorldClosingChecked(World::World&,ObjectRuntime::ObjectCloseAccess,EngineRuntime::WorldCloseReason)override;
    EngineRuntime::GameCleanupResult OnShutdownChecked()override;
    EngineRuntime::ViewpointDesc CurrentViewpoint()const override{return world_.NativeViewpoint();}
    PlayWorld IssuedWorld()const noexcept{return world_.IssuedView();}
    Core::RuntimeResult RegisterType(const ObjectRuntime::ClassInfo& info){return world_.RegisterType(info);}
    Core::RuntimeResult RequestLevel(PlayLevelDesc);
    Core::RuntimeResult Diagnostic(const char*,const char*);
    static std::size_t RequestedBytes(const PlayLimits& limits)noexcept{return sizeof(PlaySessionAdapter)+PlayWorldState::ArrayBytes(limits);}
private:
    Core::RuntimeResult FlushLevel();
    void DiscardLevel()noexcept;
    Core::RuntimeResult FailStep(const Core::RuntimeResult&);
    template<class F> Core::RuntimeResult Invoke(const AccessKey& key,Stage stage,F&& call,bool terminal=false){
        Invocation invocation(arena_,key,stage,world_.engine_?&EngineRuntime::SessionInput(*world_.engine_):nullptr,terminal);
        if(!invocation.Result())return invocation.Result();
        try{return call();}catch(...){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,"Play.GameHook","Game callback threw.");}
    }
    PlayAccessArena& arena_;AccessKey sessionKey_;
    PlayWorldState world_;Core::Owned<PlayGame> game_;Core::Owned<IPlayLevelContentSession> content_;
    Asset::AssetAccess openingAssets_{};
    bool entered_=false,sessionReleased_=false,shutdownAttempted_=false,shutdownReady_=false,providerCloseRetained_=false;
    FailureSummary shutdownFailure_{},fatalFailure_{};
    std::optional<PlayLevelDesc> pendingLevel_;
    std::uint64_t levelOriginWorld_=0,levelOriginGeneration_=0;
    bool committed_=false;
};
}
