#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace {
struct RecoveryProbe {int prepares=0,frames=0,cancels=0,closes=0,created=0,destroyed=0,initialized=0;bool fail=true,hold=false,loading=false,holdClose=false,blockFirst=false,throwPrepare=false;EngineRuntime::ContentOperationId last{};};RecoveryProbe* recovery=nullptr;
class RecoveryGame final:public EngineRuntime::IGameInstance {
public:RecoveryGame(){++recovery->created;}~RecoveryGame()override{++recovery->destroyed;}
private:
 Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&)override{++recovery->initialized;return Core::RuntimeResult::Success();}
 EngineRuntime::WorldStartupPolicy StartupPolicy()const noexcept override{return EngineRuntime::WorldStartupPolicy::Deferred;}
 EngineRuntime::SourceBootOptions StartupContent()const noexcept override{EngineRuntime::SourceBootOptions b;b.world.bytes[0]=1;return b;}
 World::WorldDesc StartupWorld()const override{World::WorldDesc d;d.name="Recovery";return d;}
 Core::RuntimeResult OnWorldOpening(World::World&,const World::WorldDesc&)override{return Core::RuntimeResult::Success();}
 EngineRuntime::InitialLevelSet InitialLevels()const noexcept override{EngineRuntime::InitialLevelSet s;s.count=3;s.levels[0].required=true;return s;}
 Core::RuntimeResult OnInitialLevelOpening(World::World&,World::LevelId,std::uint32_t)override{return Core::RuntimeResult::Success();}
 Core::RuntimeResult OnAdditiveLevelOpening(World::World&,World::LevelId,std::uint32_t)override{return Core::RuntimeResult::Success();}
 EngineRuntime::GameCleanupResult OnLevelClosingChecked(World::World&,World::LevelId,bool)override{++recovery->closes;return {Core::RuntimeResult::Success(),!recovery->holdClose};}
 Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest& r,Asset::AssetAccess,EngineRuntime::LevelOperationStatus& s)override{++recovery->prepares;recovery->last=r.operation;if(recovery->throwPrepare)throw 1;if(recovery->fail)return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,"Test.Preflight","Rejected content.",Core::RuntimeResultSeverity::Recoverable);s.actual=recovery->loading||(recovery->blockFirst&&r.operation.world&&r.operation.slot==1)?EngineRuntime::LevelActualState::Loading:EngineRuntime::LevelActualState::Loaded;return Core::RuntimeResult::Success();}
 EngineRuntime::GameCleanupResult CancelLevelPreparation(EngineRuntime::ContentOperationId)override{++recovery->cancels;return {Core::RuntimeResult::Success(),!recovery->hold};}
 Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&)override{++recovery->frames;return Core::RuntimeResult::Success();}
};
EngineRuntime::GameInstancePtr MakeRecovery(){return std::make_unique<RecoveryGame>();}
class RecoverySource final:public EngineRuntime::IGameInstanceSource {
public:explicit RecoverySource(int mode):mode_(mode){}
 Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out)override{if(mode_==0)return Core::RuntimeResult::Success();out=MakeRecovery();if(mode_==2)throw 1;return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,"Test.Source","Failed provisional output.",Core::RuntimeResultSeverity::Recoverable);}
 EngineRuntime::SourceBootOptions BootOptions()const noexcept override{EngineRuntime::SourceBootOptions boot;boot.world.bytes[0]=1;boot.policy=EngineRuntime::WorldStartupPolicy::Deferred;return boot;}
private:int mode_;
};
}
JET_TEST("Deferred source null failed provisional and thrown provisional outputs unwind before initialization") {
 for(int mode=0;mode<3;++mode){RecoveryProbe p;recovery=&p;RecoverySource source(mode);Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,source,19606);JET_CHECK(!runtime.Initialize({}));JET_CHECK(!runtime.CurrentWorld()&&p.initialized==0&&p.created==p.destroyed);JET_CHECK(runtime.Objects().AliveCount()==0);JET_CHECK(runtime.FinalizeShutdown());}
}
JET_TEST("Thrown deferred preflight becomes a latched safe GameFailure without constructors or automatic retry") {
 RecoveryProbe p;p.throwPrepare=true;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19607);JET_CHECK(runtime.Initialize({}));for(int i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.GetStartupStatus().code==Core::RuntimeResultCode::GameFailure&&p.prepares==1&&p.cancels==1&&p.frames==4);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Worldless explicit retry uses fresh tokens and destination preflight failure preserves the old World") {
 RecoveryProbe p;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19601);JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.Tick(0,{}));auto failed=p.last;
 Asset::AssetId id;id.bytes[0]=2;EngineRuntime::LevelRequestReceipt receipt;p.fail=false;JET_CHECK(runtime.RequestOpenWorld(id,receipt));JET_CHECK(receipt.operation!=failed);JET_CHECK(runtime.Tick(0,{}));auto* old=runtime.CurrentWorld();JET_CHECK(old);auto oldId=old->Id();
 EngineRuntime::LevelOperationStatus status;JET_CHECK(runtime.LevelStatus(receipt.operation,status));JET_CHECK(status.state==EngineRuntime::ContentOperationState::Succeeded);
 p.fail=true;id.bytes[0]=3;JET_CHECK(runtime.RequestOpenWorld(id,receipt));EngineRuntime::LevelRequestReceipt level;JET_CHECK(!runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,level));JET_CHECK(runtime.Tick(.1,{}));JET_CHECK(runtime.CurrentWorld()==old&&old->Id()==oldId&&old->TimeSeconds()>.09);
 JET_CHECK(runtime.LevelStatus(receipt.operation,status));JET_CHECK(status.state==EngineRuntime::ContentOperationState::Failed&&status.code==Core::RuntimeResultCode::DataInvalid);
 auto prepares=p.prepares;for(int i=0;i<3;++i)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.prepares==prepares);JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,level));JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Cancelled Level revisions retain ownership until acknowledgement and a newer target proceeds automatically") {
 RecoveryProbe p;p.fail=false;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19602);JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.Tick(0,{}));p.loading=true;
 EngineRuntime::LevelRequestReceipt first,unload,last;JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,first));JET_CHECK(runtime.Tick(0,{}));p.hold=true;
 JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Unloaded,unload));for(int i=0;i<3;++i)JET_CHECK(runtime.Tick(.01,{}));EngineRuntime::LevelOperationStatus s;JET_CHECK(runtime.LevelStatus(first.operation,s));JET_CHECK(s.state==EngineRuntime::ContentOperationState::Running);
 JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,last));JET_CHECK(last.operation!=first.operation);p.hold=false;p.loading=false;JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.LevelStatus(first.operation,s));JET_CHECK(s.state==EngineRuntime::ContentOperationState::Cancelled);JET_CHECK(runtime.LevelStatus(last.operation,s));JET_CHECK(s.state==EngineRuntime::ContentOperationState::Succeeded);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Uncertified selective cleanup suppresses frames and explicit retry certifies release before resuming") {
 RecoveryProbe p;p.fail=false;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19603);JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.Tick(0,{}));EngineRuntime::LevelRequestReceipt op;
 JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,op));JET_CHECK(runtime.Tick(0,{}));p.holdClose=true;JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Unloaded,op));auto frames=p.frames;JET_CHECK(!runtime.Tick(0,{}));JET_CHECK(!runtime.CurrentWorld()&&!runtime.CanTick());JET_CHECK(!runtime.Tick(0,{}));JET_CHECK(p.frames==frames);JET_CHECK(!runtime.RetryContentCleanup());p.holdClose=false;JET_CHECK(runtime.RetryContentCleanup());JET_CHECK(runtime.CurrentWorld()&&runtime.CanTick());JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Safe failed deferred startup latches original error cancels preparation and keeps worldless frames") {
 RecoveryProbe p;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19600);JET_CHECK(runtime.Initialize({}));for(int i=0;i<4;++i)JET_CHECK(runtime.Tick(0,{}));
 JET_CHECK(!runtime.CurrentWorld());JET_CHECK(runtime.GetStartupStatus().state==EngineRuntime::StartupState::Failed);JET_CHECK(runtime.GetStartupStatus().code==Core::RuntimeResultCode::DataInvalid);JET_CHECK(p.prepares==1&&p.cancels==1&&p.frames==4);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("A blocked earlier Level cannot starve a later eligible declaration") {
 RecoveryProbe p;p.fail=false;p.blockFirst=true;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19604);JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.Tick(0,{}));EngineRuntime::LevelRequestReceipt a,b;JET_CHECK(runtime.RequestLevel(1,EngineRuntime::LevelTarget::Active,a));JET_CHECK(runtime.RequestLevel(2,EngineRuntime::LevelTarget::Active,b));JET_CHECK(runtime.Tick(0,{}));EngineRuntime::LevelOperationStatus status;JET_CHECK(runtime.LevelStatus(b.operation,status));JET_CHECK(status.actual==EngineRuntime::LevelActualState::Active);JET_CHECK(runtime.LevelStatus(a.operation,status));JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loading);JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Retained failed startup cleanup blocks ordinary frames until explicit certified drain without automatic preflight replay") {
 RecoveryProbe p;p.hold=true;recovery=&p;Tests::NullGraphicsDevice graphics;EngineRuntime::EngineRuntime runtime(graphics,MakeRecovery,19605);JET_CHECK(runtime.Initialize({}));JET_CHECK(!runtime.Tick(0,{}));JET_CHECK(!runtime.CanTick()&&p.frames==0);JET_CHECK(!runtime.Tick(0,{}));p.hold=false;JET_CHECK(runtime.RetryContentCleanup());JET_CHECK(runtime.Tick(0,{}));JET_CHECK(p.prepares==1&&p.frames==1&&runtime.GetStartupStatus().code==Core::RuntimeResultCode::DataInvalid);JET_CHECK(runtime.FinalizeShutdown());
}
