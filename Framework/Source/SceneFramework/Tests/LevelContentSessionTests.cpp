#include "LevelContentSession.h"
#include "LevelStartupFixture.h"
using namespace JetEngine;
namespace {
int decodedPlans=0,constructedPlans=0;
Core::RuntimeResult DecodeTest(SceneFramework::WorldValue,SceneFramework::PlanDecodeContext&,const void*& out){++decodedPlans;out=nullptr;return Core::RuntimeResult::Success();}
Core::RuntimeResult TestDeps(SceneFramework::WorldValue,const void*,SceneFramework::CodecDependencies& out){out={};return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult TestConstruct(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void*){++constructedPlans;return level.Create<SceneFramework::SceneObject>(spawn);}
}
JET_TEST("World preflight retry restores committed declarations after failure and uses fresh attempt configuration") {
 Tests::FixtureLevelRecords fixture("Sandbox");Tests::CookedFixtureSource bytes;Asset::AssetSessionService assets(&bytes,19201,&fixture.descriptor);JET_CHECK(assets.Initialize());Asset::AssetScope scope;JET_CHECK(assets.OpenScope(scope));
 SceneFramework::WorldTypeRegistry registry;JET_CHECK(registry.RegisterSceneObject());JET_CHECK(registry.Register({"sandbox.saved_mover",1,&SceneFramework::SceneObject::StaticClass(),DecodeTest,TestDeps,TestConstruct}));auto storage=std::make_unique<std::uint8_t[]>(4*1024*1024);SceneFramework::Detail::LevelContentSession session({storage.get(),4*1024*1024},fixture.descriptor,registry,{});
 GameFramework::PlayContentAttempt request;request.world=fixture.boot.world;request.operation={19201,0,1,UINT32_MAX,1};EngineRuntime::LevelOperationStatus status;
 for(int i=0;i<64&&status.actual!=EngineRuntime::LevelActualState::Loaded;++i){JET_CHECK(session.PrepareWorld(request,assets.Access(scope),status));JET_CHECK(assets.Pump());}JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loaded);auto old=session.InitialLevels();JET_CHECK(session.FinishWorld(request.operation,true).releaseReady);
 request.operation.attempt=2;request.world.bytes[0]^=255;status={};JET_CHECK(!session.PrepareWorld(request,assets.Access(scope),status));JET_CHECK(session.FinishWorld(request.operation,false).releaseReady);auto restored=session.InitialLevels();JET_CHECK(old.count==restored.count&&restored.levels[1].asset==old.levels[1].asset);
 request.operation.attempt=3;request.world=fixture.boot.world;status={};for(int i=0;i<64&&status.actual!=EngineRuntime::LevelActualState::Loaded;++i){JET_CHECK(session.PrepareWorld(request,assets.Access(scope),status));JET_CHECK(assets.Pump());}JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loaded);JET_CHECK(session.FinishWorld(request.operation,true).releaseReady);JET_CHECK(session.CloseChecked().releaseReady);JET_CHECK(assets.CloseScope(scope));JET_CHECK(assets.Shutdown());
}
JET_TEST("Declared Level provider prepares independent RoomB data without constructing and releases only matching attempt") {
    Tests::FixtureLevelRecords fixture("Sandbox");Tests::CookedFixtureSource bytes;Asset::AssetSessionService assets(&bytes,19200,&fixture.descriptor);JET_CHECK(assets.Initialize());
    Asset::AssetScope startup,later;JET_CHECK(assets.OpenScope(startup));JET_CHECK(assets.OpenScope(later));
    SceneFramework::WorldTypeRegistry registry;JET_CHECK(registry.RegisterSceneObject());JET_CHECK(registry.Register({"sandbox.saved_mover",1,&SceneFramework::SceneObject::StaticClass(),DecodeTest,TestDeps,TestConstruct}));
    auto storage=std::make_unique<std::uint8_t[]>(4*1024*1024);SceneFramework::Detail::LevelContentSession session({storage.get(),4*1024*1024},fixture.descriptor,registry,{});
    EngineRuntime::LevelOperationStatus status;for(unsigned i=0;i<64&&status.actual!=EngineRuntime::LevelActualState::Loaded;++i){JET_CHECK(session.PrepareStartup(fixture.boot.world,assets.Access(startup),status));JET_CHECK(assets.Pump());}
    JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loaded);auto declarations=session.InitialLevels();JET_CHECK(declarations.count==3);session.ReleaseStartup();
    GameFramework::PlayContentAttempt attempt;attempt.world=fixture.boot.world;attempt.level=declarations.levels[2].asset;attempt.operation={19200,1,1,2,1};
    status={};for(unsigned i=0;i<64&&status.actual!=EngineRuntime::LevelActualState::Loaded;++i){JET_CHECK(session.PrepareLevel(attempt,assets.Access(later),status));JET_CHECK(assets.Pump());}
    JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loaded);
    auto before=session.ContentMemory();auto decodes=decodedPlans;auto constructions=constructedPlans;auto demands=assets.Stats().demands;
    JET_CHECK(before.planCurrent>0&&before.retainedOwners==1&&demands>0&&constructedPlans==0);
    for(unsigned i=0;i<10;++i)JET_CHECK(session.PrepareLevel(attempt,assets.Access(later),status));
    JET_CHECK(decodedPlans==decodes&&constructedPlans==constructions&&session.ContentMemory().planCurrent==before.planCurrent);
    auto stale=attempt.operation;++stale.attempt;JET_CHECK(session.ReleaseLevel(stale).releaseReady);JET_CHECK(session.ContentMemory().planCurrent==before.planCurrent&&assets.Stats().demands==demands);
    auto wrong=attempt;wrong.level=declarations.levels[0].asset;JET_CHECK(!session.PrepareLevel(wrong,assets.Access(later),status));
    JET_CHECK(session.ReleaseLevel(attempt.operation).releaseReady);JET_CHECK(session.ContentMemory().planCurrent==0&&session.ContentMemory().retainedOwners==0&&assets.Stats().demands==0);JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(later));JET_CHECK(assets.CloseScope(startup));JET_CHECK(assets.Shutdown());
}
JET_TEST("Resident Level definitions outlive released plans and one Level release cannot drop its peer demand") {
    Tests::FixtureLevelRecords fixture("Sandbox");Tests::CookedFixtureSource bytes;Asset::AssetSessionService assets(&bytes,19202,&fixture.descriptor);JET_CHECK(assets.Initialize());Asset::AssetScope startup,a,b;JET_CHECK(assets.OpenScope(startup)&&assets.OpenScope(a)&&assets.OpenScope(b));
    SceneFramework::WorldTypeRegistry registry;JET_CHECK(registry.RegisterSceneObject());JET_CHECK(registry.Register({"sandbox.saved_mover",1,&SceneFramework::SceneObject::StaticClass(),DecodeTest,TestDeps,TestConstruct}));auto storage=std::make_unique<std::uint8_t[]>(4*1024*1024);SceneFramework::Detail::LevelContentSession session({storage.get(),4*1024*1024},fixture.descriptor,registry,{});EngineRuntime::LevelOperationStatus status;
    for(unsigned i=0;i<64&&status.actual!=EngineRuntime::LevelActualState::Loaded;++i){JET_CHECK(session.PrepareStartup(fixture.boot.world,assets.Access(startup),status));JET_CHECK(assets.Pump());}
    JET_CHECK(status.actual==EngineRuntime::LevelActualState::Loaded);JET_CHECK(session.HoldLevel(0,assets.Access(a))&&session.HoldLevel(1,assets.Access(b)));session.ReleaseStartup();JET_CHECK(session.ContentMemory().planCurrent==0&&assets.Stats().demands==4);session.ReleaseResident(0);JET_CHECK(assets.CloseScope(a));JET_CHECK(assets.TrimCache());JET_CHECK(assets.Stats().demands==3&&assets.Stats().requests==3);JET_CHECK(session.CloseChecked().releaseReady);JET_CHECK(assets.Stats().demands==0);JET_CHECK(assets.CloseScope(b)&&assets.CloseScope(startup)&&assets.Shutdown());
}
