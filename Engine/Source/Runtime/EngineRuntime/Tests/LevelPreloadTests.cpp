#include "EngineRuntime.h"
#include "LevelTransitionQueue.h"
#include "NullGraphicsDevice.h"
#include "TestFramework.h"
using namespace JetEngine;using namespace EngineRuntime;
namespace {
struct PreloadProbe {int polls=0,opens=0,releases=0;bool loading=false,hold=false,fail=false;ContentOperationId retained{},lastRelease{};};
PreloadProbe* preload=nullptr;
class PreloadGame final:public IGameInstance {
    Core::RuntimeResult OnInit(const GameInstanceContext&)override{return Core::RuntimeResult::Success();}
    World::WorldDesc StartupWorld()const override{World::WorldDesc d;d.name="Preload";return d;}
    Core::RuntimeResult OnWorldOpening(World::World&,const World::WorldDesc&)override{return Core::RuntimeResult::Success();}
    Core::RuntimeResult OnInitialLevelOpening(World::World&,World::LevelId,std::uint32_t)override{return Core::RuntimeResult::Success();}
    InitialLevelSet InitialLevels()const noexcept override{InitialLevelSet set;set.count=7;set.levels[0].required=true;return set;}
    Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest& request,Asset::AssetAccess,LevelOperationStatus& out)override{
        ++preload->polls;preload->retained=request.operation;
        if(preload->fail)return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,"Preload.Test","Injected",Core::RuntimeResultSeverity::Recoverable);
        out.actual=preload->loading?LevelActualState::Loading:LevelActualState::Loaded;return Core::RuntimeResult::Success();}
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&,World::LevelId,std::uint32_t)override{++preload->opens;return Core::RuntimeResult::Success();}
    GameCleanupResult CancelLevelPreparation(ContentOperationId id)override{JET_CHECK(id.IsValid());preload->lastRelease=id;++preload->releases;return {Core::RuntimeResult::Success(),!preload->hold};}
};
GameInstancePtr PreloadFactory(){return std::make_unique<PreloadGame>();}
}
JET_TEST("Preload minimum target receipts preserve Active pending Active and staged intent") {
    LevelTransitionQueue q;InitialLevelSet set;set.count=3;q.Reset(1,2,set,{});LevelRequestReceipt first,again;
    JET_CHECK(q.Request(1,LevelTarget::Loaded,first));JET_CHECK(q.Request(1,LevelTarget::Loaded,again));JET_CHECK(again.operation==first.operation&&again.disposition==LevelRequestDisposition::Coalesced);
    JET_CHECK(q.Request(1,LevelTarget::Active,first));JET_CHECK(q.Request(1,LevelTarget::Loaded,again));JET_CHECK(again.operation==first.operation&&q.slots[1].target==LevelTarget::Active);
    q.slots[1].actual=LevelActualState::Active;q.Finish(q.slots[1].desired,ContentOperationState::Succeeded);
    JET_CHECK(q.Request(1,LevelTarget::Loaded,again));JET_CHECK(again.disposition==LevelRequestDisposition::AlreadyAtTarget&&!again.operation.IsValid());
    JET_CHECK(q.StageRequest(1,LevelTarget::Unloaded,first));auto sentinel=again;
    JET_CHECK(q.StageRequest(1,LevelTarget::Loaded,again).Code()==Core::RuntimeResultCode::InvalidTransition);JET_CHECK(again.operation==sentinel.operation);
    q.DiscardStaged();JET_CHECK(q.StageRequest(2,LevelTarget::Active,first));JET_CHECK(q.StageRequest(2,LevelTarget::Loaded,again));JET_CHECK(again.operation==first.operation);q.CommitStaged();JET_CHECK(q.slots[2].target==LevelTarget::Active);
    JET_CHECK(q.Request(1,LevelTarget::Unloaded,first));JET_CHECK(q.Request(1,LevelTarget::Loaded,again).Code()==Core::RuntimeResultCode::InvalidTransition);
}
JET_TEST("Loaded retains data with zero population and activates without another preparation or lost history ownership") {
    PreloadProbe p;preload=&p;Tests::NullGraphicsDevice graphics;JetEngine::EngineRuntime::EngineRuntime runtime(graphics,PreloadFactory,19910);JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt receipt,again;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,receipt));JET_CHECK(runtime.Tick(0,{}));auto prepared=p.retained;
    LevelOperationStatus status;JET_CHECK(runtime.LevelStatus(receipt.operation,status));JET_CHECK(status.actual==LevelActualState::Loaded&&status.state==ContentOperationState::Succeeded);JET_CHECK(p.polls==1&&p.opens==0&&runtime.Objects().AliveCount()==0);
    for(int i=0;i<70;++i){JET_CHECK(runtime.RequestLevel(2,LevelTarget::Loaded,again));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.RequestLevel(2,LevelTarget::Unloaded,again));JET_CHECK(runtime.Tick(0,{}));}
    auto polls=p.polls;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Active,receipt));JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,again));JET_CHECK(again.operation==receipt.operation);JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.opens==1&&p.polls==polls&&p.lastRelease==prepared);
    JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,again));JET_CHECK(again.disposition==LevelRequestDisposition::AlreadyAtTarget);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Preload cancellation keeps four owners charged until acknowledgement and failed data needs explicit retry") {
    PreloadProbe p;preload=&p;Tests::NullGraphicsDevice graphics;JetEngine::EngineRuntime::EngineRuntime runtime(graphics,PreloadFactory,19911);JET_CHECK(runtime.Initialize({}));LevelRequestReceipt receipt;
    for(unsigned i=1;i<=5;++i)JET_CHECK(runtime.RequestLevel(i,LevelTarget::Loaded,receipt));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==4&&p.opens==0);
    p.hold=true;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Unloaded,receipt));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==4);
    LevelRequestReceipt unchanged=receipt;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,receipt).Code()==Core::RuntimeResultCode::InvalidTransition);JET_CHECK(receipt.operation==unchanged.operation);
    p.hold=false;JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==5&&p.opens==0);
    JET_CHECK(runtime.RequestLevel(5,LevelTarget::Unloaded,receipt));JET_CHECK(runtime.Tick(0,{}));p.fail=true;JET_CHECK(runtime.RequestLevel(5,LevelTarget::Loaded,receipt));JET_CHECK(runtime.Tick(0,{}));auto polls=p.polls;for(int i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==polls);
    p.fail=false;JET_CHECK(runtime.RequestLevel(5,LevelTarget::Loaded,receipt));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==polls+1);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Loading preload cancels without population and minimum preparation joins an executing Active load") {
    PreloadProbe p;p.loading=true;preload=&p;Tests::NullGraphicsDevice graphics;JetEngine::EngineRuntime::EngineRuntime runtime(graphics,PreloadFactory,19912);JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt prepared,unload,active,joined;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,prepared));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.polls==1&&p.opens==0);
    JET_CHECK(runtime.RequestLevel(1,LevelTarget::Unloaded,unload));p.hold=true;JET_CHECK(runtime.Tick(0,{}));LevelOperationStatus status;JET_CHECK(runtime.LevelStatus(prepared.operation,status));JET_CHECK(status.state==ContentOperationState::Running&&status.actual==LevelActualState::Unloading);
    p.hold=false;JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.LevelStatus(prepared.operation,status));JET_CHECK(status.state==ContentOperationState::Cancelled&&p.opens==0);
    JET_CHECK(runtime.RequestLevel(1,LevelTarget::Active,active));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,joined));JET_CHECK(joined.disposition==LevelRequestDisposition::Coalesced&&joined.operation==active.operation);
    p.loading=false;JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.LevelStatus(active.operation,status));JET_CHECK(status.target==LevelTarget::Active&&status.actual==LevelActualState::Active&&p.opens==1);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("A new Active target cannot reactivate a Loaded plan whose cancellation is awaiting acknowledgement") {
    PreloadProbe p;preload=&p;Tests::NullGraphicsDevice graphics;JetEngine::EngineRuntime::EngineRuntime runtime(graphics,PreloadFactory,19913);JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt receipt;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Loaded,receipt));JET_CHECK(runtime.Tick(0,{}));auto old=p.retained;
    p.hold=true;JET_CHECK(runtime.RequestLevel(1,LevelTarget::Unloaded,receipt));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.opens==0&&p.polls==1);
    JET_CHECK(runtime.RequestLevel(1,LevelTarget::Active,receipt));auto waited=runtime.Tick(0,{});bool blocked=p.opens==0&&p.polls==1&&p.lastRelease==old;
    p.hold=false;if(!waited)(void)runtime.RetryContentCleanup();auto resumed=runtime.Tick(0,{});bool fresh=p.opens==1&&p.polls==2&&p.retained!=old;JET_CHECK(runtime.FinalizeShutdown());JET_CHECK(waited&&blocked&&resumed&&fresh);
}
