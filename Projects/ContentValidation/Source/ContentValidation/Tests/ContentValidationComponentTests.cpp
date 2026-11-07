#include "../Private/ContentValidationComponents.h"
#include "Host/PlayApplication.h"
#include "PlayGame.h"
#include "HeadlessHost.h"
#include "TestFramework.h"
#include <limits>
using namespace JetEngine;using namespace GameFramework;using namespace ContentValidation;
namespace {
float duration=1;unsigned observations=0;float lastElapsed=0;
class LifetimeSettingsOwner final:public PlayObject {
    JET_OBJECT_BODY(LifetimeSettingsOwner,PlayObject)
protected:Core::RuntimeResult OnCompose(ComponentBuilder& b)override{ComponentSpawnDesc d;d.key="lifetime";return b.AddComponent<ValidationLifetimeComponent>(d,duration).result;}
};
JET_OBJECT_IMPL(LifetimeSettingsOwner,PlayObject)
class LifetimeGame final:public PlayGame {
    PlayObjectRef marker{},probe{};
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t)override{auto r=RegisterValidationComponents(t);return r?t.Register<LifetimeSettingsOwner>():r;}
    Core::RuntimeResult OnLevelSetup(PlayWorld w)override{auto a=w.Create<ValidationMarker>({});marker=a.object;if(!a)return a.result;auto b=w.Create<ValidationProbe>({});probe=b.object;if(!b)return b.result;return w.Create<LifetimeSettingsOwner>({}).result;}
    Core::RuntimeResult OnFrame(float)override{
        for(auto ref:{marker,probe}){auto o=GetWorld().Find<PlayObject>(ref);JET_CHECK(o&&o.borrow);
            auto r=o.borrow.Use([](PlayObject& owner){auto c=owner.FindComponentByKey<ValidationLifetimeComponent>("lifetime");JET_CHECK(c&&c.borrow);
                return c.borrow.Use([](ValidationLifetimeComponent& lifetime){JET_CHECK(lifetime.Duration()==5||lifetime.Duration()==10);lastElapsed=lifetime.Elapsed();++observations;return Core::RuntimeResult::Success();});});if(!r)return r;
        }return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeLifetime(){return std::make_unique<LifetimeGame>();}
}
JET_TEST("Validation lifetime reuses public authoring on two owners and updates independently of owner flags"){
    duration=1;observations=0;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeLifetime,{},source));
    Tests::HeadlessHost host(*source,1420);JET_CHECK(host.Initialize({})&&host.Tick(0)&&lastElapsed==0);
    JET_CHECK(host.Tick(0.1)&&host.Tick(0)&&lastElapsed>0&&observations==6);JET_CHECK(host.Shutdown());
}
JET_TEST("Validation lifetime rejects nonfinite zero negative and above sixty settings"){
    for(float value:{0.f,-1.f,60.1f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN(),0.01f,60.f}){
        duration=value;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeLifetime,{},source));
        Tests::HeadlessHost host(*source,1421);auto r=host.Initialize({});JET_CHECK(bool(r)==(value>0&&value<=60));JET_CHECK(host.Shutdown());}
}
