#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace {
struct StartupProbe {int prepared=0,opened=0,ready=0,ticks=0,closed=0;bool fail=false;};
class DeferredProbe final:public EngineRuntime::IGameInstance {
public:
    explicit DeferredProbe(StartupProbe& p):probe(p){}
    EngineRuntime::WorldStartupPolicy StartupPolicy()const noexcept override{return EngineRuntime::WorldStartupPolicy::Deferred;}
    EngineRuntime::SourceBootOptions StartupContent()const noexcept override{EngineRuntime::SourceBootOptions b;b.world.bytes[0]=1;b.policy=StartupPolicy();return b;}
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&)override{return Core::RuntimeResult::Success();}
    World::WorldDesc StartupWorld()const override{World::WorldDesc d;d.name="Prepared";return d;}
    Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest&,Asset::AssetAccess,EngineRuntime::LevelOperationStatus& out)override{
        ++probe.prepared;if(probe.fail)return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,"Probe.Preflight","Required Level invalid.",Core::RuntimeResultSeverity::Recoverable);
        out.actual=probe.prepared<3?EngineRuntime::LevelActualState::Loading:EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    Core::RuntimeResult OnWorldOpening(World::World&,const World::WorldDesc&)override{++probe.opened;return Core::RuntimeResult::Success();}
    Core::RuntimeResult OnWorldReady(World::World&)override{++probe.ready;return Core::RuntimeResult::Success();}
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&)override{++probe.ticks;return Core::RuntimeResult::Success();}
    EngineRuntime::GameCleanupResult OnWorldClosingChecked(World::World&,ObjectRuntime::ObjectCloseAccess,EngineRuntime::WorldCloseReason)override{++probe.closed;return {};}
    StartupProbe& probe;
};
class DeferredSource final:public EngineRuntime::IGameInstanceSource {
public:explicit DeferredSource(StartupProbe& p):probe(p){}Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out)override{out=std::make_unique<DeferredProbe>(probe);return Core::RuntimeResult::Success();}StartupProbe& probe;
};
}
JET_TEST("Deferred Initialize publishes no World and zero-time transitions advance required preparation") {
    StartupProbe p;DeferredSource source(p);Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,source,1240);
    JET_CHECK(runtime.Initialize({}));JET_CHECK(!runtime.CurrentWorld()&&p.opened==0&&p.ready==0);
    for(int i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));
    JET_CHECK(runtime.CurrentWorld()&&p.opened==1&&p.ready==1&&p.ticks==4);JET_CHECK(runtime.FinalizeShutdown());JET_CHECK(p.closed==1);
}
JET_TEST("Deferred invalid required content remains worldless with ordinary session frames and no fallback") {
    StartupProbe p;p.fail=true;DeferredSource source(p);Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,source,1241);
    JET_CHECK(runtime.Initialize({}));for(int i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));
    JET_CHECK(!runtime.CurrentWorld()&&p.opened==0&&p.ready==0&&p.prepared==1&&p.ticks==4);JET_CHECK(runtime.FinalizeShutdown());
}
