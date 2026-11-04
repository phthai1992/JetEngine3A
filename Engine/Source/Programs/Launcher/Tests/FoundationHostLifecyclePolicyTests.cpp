#include "TestFramework.h"
#include "../Private/LauncherProjectBootstrap.h"

#include "FoundationHostLifecyclePolicy.h"

namespace {

using namespace JetEngine;
using Launcher::Private::FoundationHostLifecyclePolicy;
using Launcher::Private::FoundationHostPlatform;
using Launcher::Private::FoundationReloadKind;

JET_TEST("Deferred host session initialization does not manufacture World readiness") {
    FoundationHostLifecyclePolicy policy(FoundationHostPlatform::Windows);
    JET_CHECK(!policy.CommitSessionInitialized(0));JET_CHECK(policy.CommitSessionInitialized(0,true));
    JET_CHECK(policy.WorldId()==0&&policy.SessionGeneration()==1);JET_CHECK(policy.CommitSurfaceLoaded());JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.ObserveWorldIdentity(9100));JET_CHECK(policy.WorldId()==9100);
}

JET_TEST("Android host policy preserves a session across full surface recreation") {
    FoundationHostLifecyclePolicy policy(FoundationHostPlatform::Android);
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.CommitSessionInitialized(7001));
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(!policy.CanDraw());

    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::All) ==
              Application::ReloadReason::SurfaceRecreated);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
              Application::ReloadReason::SurfaceRecreated);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.SurfaceGeneration() == 2);
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);

    JET_CHECK(policy.CommitFinalExit());
    JET_CHECK(policy.FinalExitCommitted());
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.CommitFinalExit());
}

JET_TEST("Host policy keeps Windows shutdown classification and guards draw") {
    FoundationHostLifecyclePolicy policy(FoundationHostPlatform::Windows);
    JET_CHECK(policy.CommitSessionInitialized(8001));
    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::Resize) ==
              Application::ReloadReason::Resize);
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::RenderTarget) ==
              Application::ReloadReason::RenderTargetChange);
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::All) ==
              Application::ReloadReason::Shutdown);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
}

} // namespace
namespace {
int rootMode=0,rootDestroyed=0;
class RootSourceProbe final : public JetEngine::EngineRuntime::IGameInstanceSource {
public:
    ~RootSourceProbe()override{++rootDestroyed;}
    JetEngine::Core::RuntimeResult Create(JetEngine::EngineRuntime::GameInstancePtr&)override{return JetEngine::Core::RuntimeResult::Success();}
};
JetEngine::Core::RuntimeResult RootFactoryProbe(JetEngine::Core::Owned<JetEngine::EngineRuntime::IGameInstanceSource>& out){
    if(rootMode==1)return JetEngine::Core::RuntimeResult::Success();
    if(rootMode==2)throw std::runtime_error("root factory injection");
    out=std::make_unique<RootSourceProbe>();
    if(rootMode==3)return JetEngine::Core::RuntimeResult::Failure(JetEngine::Core::RuntimeResultCode::InitializationFailed,"Root.FailedOutput","Expected provisional failure.");
    if(rootMode==4)throw std::runtime_error("root provisional injection");
    return JetEngine::Core::RuntimeResult::Success();
}
}
JET_TEST("Checked bootstrap rejects root null success throw and failed provisional output unchanged"){
    using namespace JetEngine;
    for(int mode=1;mode<=4;++mode){
        rootMode=mode;rootDestroyed=0;Core::Owned<EngineRuntime::IGameInstanceSource> out=std::make_unique<RootSourceProbe>();const auto* old=out.get();
        auto result=Launcher::Private::CreateLauncherApplicationSource(&RootFactoryProbe,out);
        JET_CHECK(!result&&out.get()==old&&rootDestroyed==(mode>=3?1:0));
    }
    rootMode=0;Core::Owned<EngineRuntime::IGameInstanceSource> out;JET_CHECK(Launcher::Private::CreateLauncherApplicationSource(&RootFactoryProbe,out)&&out);
}
