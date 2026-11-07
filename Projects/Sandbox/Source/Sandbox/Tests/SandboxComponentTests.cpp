#include "../Private/SandboxComponents.h"
#include "Host/PlayApplication.h"
#include "PlayGame.h"
#include "HeadlessHost.h"
#include "TestFramework.h"
#include <climits>
using namespace JetEngine;using namespace GameFramework;using namespace Sandbox;
namespace {
int maximum=100;unsigned visits=0;
class HealthSettingsOwner final:public PlayObject {
    JET_OBJECT_BODY(HealthSettingsOwner,PlayObject)
protected:Core::RuntimeResult OnCompose(ComponentBuilder& b)override{ComponentSpawnDesc d;d.key="health";return b.AddComponent<SandboxHealthComponent>(d,maximum).result;}
};
JET_OBJECT_IMPL(HealthSettingsOwner,PlayObject)
class HealthGame final:public PlayGame {
    PlayObjectRef player{},destructible{};
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t)override{auto r=RegisterSandboxComponents(t);return r?t.Register<HealthSettingsOwner>():r;}
    Core::RuntimeResult OnLevelSetup(PlayWorld w)override{auto a=w.Create<SandboxPlayer>({});player=a.object;if(!a)return a.result;auto b=w.Create<SandboxDestructible>({});destructible=b.object;if(!b)return b.result;return w.Create<HealthSettingsOwner>({}).result;}
    Core::RuntimeResult OnFrame(float)override{
        for(auto ref:{player,destructible}){auto o=GetWorld().Find<PlayObject>(ref);if(!o||!o.borrow)return o.result;
            auto r=o.borrow.Use([](PlayObject& owner){auto c=owner.FindComponentByKey<SandboxHealthComponent>("health");JET_CHECK(c&&c.borrow);
                return c.borrow.Use([](SandboxHealthComponent& health){JET_CHECK(health.Current()==health.Maximum());health.ApplyDamage(-1);JET_CHECK(health.Current()==health.Maximum());health.ApplyDamage(INT_MAX);JET_CHECK(health.Current()==0);++visits;return Core::RuntimeResult::Success();});});if(!r)return r;
        }return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeHealth(){return std::make_unique<HealthGame>();}
}
JET_TEST("Sandbox health is reused by two owners with public checked borrows and clamped damage"){
    maximum=1;visits=0;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeHealth,{},source));
    Tests::HeadlessHost host(*source,1410);JET_CHECK(host.Initialize({})&&host.Tick(0));JET_CHECK(visits==2);JET_CHECK(host.Shutdown());
}
JET_TEST("Sandbox health maximum validates integer boundaries during Prepare"){
    for(auto value:{0,10001,INT_MAX,1,10000}){maximum=value;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeHealth,{},source));
        Tests::HeadlessHost host(*source,1411);auto r=host.Initialize({});JET_CHECK(bool(r)==(value>=1&&value<=10000));JET_CHECK(host.Shutdown());}
}
