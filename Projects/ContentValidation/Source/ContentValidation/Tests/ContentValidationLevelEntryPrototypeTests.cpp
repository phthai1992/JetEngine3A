#include "../Private/ContentValidationLevelEntryPrototype.h"
#include "LevelEntryFixture.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "RenderSceneBuilder.h"
#include <cstring>
#include <cstdio>
#include <cmath>
namespace JetEngine::ContentValidation {
namespace {
namespace Runtime=EngineRuntime;
JET_TEST("ContentValidation independently opens streams removes and replaces v1 Levels with actual marker configuration") {
    Tests::FixtureLevelEntryRecords records("ContentValidation");ValidationEntryWitness witness;Core::Owned<Runtime::IGameInstanceSource> source;Runtime::SourceBootOptions boot;boot.rootKind=Runtime::ContentRootKind::LevelDocument;boot.level=records.first;boot.policy=Runtime::WorldStartupPolicy::Deferred;boot.catalog=&records.catalog;
    JET_CHECK(CreateContentValidationLevelEntryPrototype(boot,witness,source));Tests::CookedFixtureSource bytes;Tests::NullGraphicsDevice graphics;Runtime::EngineRuntime runtime(graphics,*source,21322,Runtime::RuntimeFailureInjection{},&bytes,&records.catalog);
    JET_CHECK(runtime.Initialize({}));for(unsigned n=0;n<256&&runtime.GetStartupStatus().state==Runtime::StartupState::Preparing;++n)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.GetStartupStatus().state==Runtime::StartupState::Ready&&runtime.CurrentWorld());
    auto world=runtime.CurrentWorld()->Id();auto primary=witness.primary;auto view=witness.primaryView;JET_CHECK(primary.IsValid()&&runtime.Objects().Resolve(primary.Object())&&witness.code==17&&witness.registrations==1);JET_CHECK(std::strcmp(runtime.Objects().Resolve(primary.Object())->GetClass().name,"SavedMarker")==0);
    unsigned slot=0;for(unsigned n=1;n<witness.entries.count;++n)if(witness.entries.levels[n].asset==records.second)slot=n;JET_CHECK(slot&&!witness.entries.levels[slot].required);Runtime::LevelRequestReceipt loaded;JET_CHECK(runtime.RequestLevel(slot,Runtime::LevelTarget::Active,loaded));Runtime::LevelOperationStatus status;
    for(unsigned n=0;n<256;++n){JET_CHECK(runtime.Tick(.02,{}));JET_CHECK(runtime.LevelStatus(loaded.operation,status));if(status.state==Runtime::ContentOperationState::Succeeded)break;}JET_CHECK(status.actual==Runtime::LevelActualState::Active&&runtime.CurrentWorld()->Id()==world&&runtime.CurrentWorld()->TimeSeconds()>0&&witness.code==29);auto added=witness.addition;JET_CHECK(added.IsValid()&&added.Object()!=primary.Object());
    RenderCore::RenderScene scene;RenderCore::RenderSceneBuilder builder(scene);builder.Begin();runtime.CurrentWorld()->ExtractRenderScene(builder);JET_CHECK(scene.items.size()==2);bool survivor=false;for(const auto& item:scene.items)if(std::abs(float(item.world.getElem(3,2))-3.f)<.001f&&std::abs(float(item.world.getElem(3,0)))<.001f)survivor=true;JET_CHECK(survivor);
    Runtime::LevelRequestReceipt removed;JET_CHECK(runtime.RequestLevel(slot,Runtime::LevelTarget::Unloaded,removed));JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.CurrentWorld()->Id()==world&&runtime.Objects().Resolve(primary.Object())&&!runtime.Objects().Resolve(added.Object()));
    Runtime::LevelRequestReceipt opened;JET_CHECK(runtime.RequestOpenLevel(records.second,opened));for(unsigned n=0;n<256;++n){JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.LevelStatus(opened.operation,status));if(status.state==Runtime::ContentOperationState::Succeeded)break;}JET_CHECK(status.state==Runtime::ContentOperationState::Succeeded&&runtime.CurrentWorld()->Id()!=world&&!runtime.Objects().Resolve(primary.Object())&&!view.IsOpen());
    JET_CHECK(runtime.LevelStatus(removed.operation,status)&&status.state==Runtime::ContentOperationState::Succeeded&&status.kind==Runtime::ContentOperationKind::UnloadStreamLevel&&status.asset==records.second);
    auto replacement=runtime.CurrentWorld()->Id();JET_CHECK(witness.primary.Object().domain==primary.Object().domain&&witness.registrations==1);JET_CHECK(runtime.RequestOpenLevel(records.second,opened));for(unsigned n=0;n<256&&runtime.CurrentWorld()->Id()==replacement;++n)JET_CHECK(runtime.Tick(0,{}));JET_CHECK(runtime.CurrentWorld()->Id()!=replacement&&runtime.ContentResources().memory.planCurrent==0);
    std::printf("Validation entry identities: initialWorld=%llu replacementWorld=%llu restartedWorld=%llu primary=%llu:%u:%u removed=%llu:%u:%u\n",(unsigned long long)world.Value(),(unsigned long long)replacement.Value(),(unsigned long long)runtime.CurrentWorld()->Id().Value(),(unsigned long long)primary.Object().domain,primary.Object().index,primary.Object().generation,(unsigned long long)added.Object().domain,added.Object().index,added.Object().generation);
    JET_CHECK(runtime.FinalizeShutdown());JET_CHECK(runtime.Objects().AliveCount()==0);
    std::printf("Validation entry proof: kind4=0 codeA=17 codeB=29 fresh_world=1 peers_survive=1 session_configures=%u constructed=%u\n",witness.registrations,witness.objects);
}
}
}
