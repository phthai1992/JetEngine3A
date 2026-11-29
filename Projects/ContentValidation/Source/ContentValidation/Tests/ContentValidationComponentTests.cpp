#include "../Private/ContentValidationComponents.h"
#include "Host/PlayApplication.h"
#include "PlayGame.h"
#include "HeadlessHost.h"
#include "LevelStartupFixture.h"
#include "ResidencyTestBackend.h"
#include "TestFramework.h"
#include "ReloadReason.h"
#include <limits>
#include <string>
#include <vector>
using namespace JetEngine;using namespace GameFramework;using namespace ContentValidation;
namespace {
float duration=1;unsigned observations=0;float lastElapsed=0;
std::array<PlayComponentRef,2> lifetimeRefs{};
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
        unsigned index=0;for(auto ref:{marker,probe}){auto o=GetWorld().Find<PlayObject>(ref);JET_CHECK(o&&o.borrow);
            auto r=o.borrow.Use([&](PlayObject& owner){auto c=owner.FindComponentByKey<ValidationLifetimeComponent>("lifetime");JET_CHECK(c&&c.borrow);lifetimeRefs[index++]=c.component;
                return c.borrow.Use([](ValidationLifetimeComponent& lifetime){JET_CHECK(lifetime.Duration()==5||lifetime.Duration()==10);lastElapsed=lifetime.Elapsed();++observations;return Core::RuntimeResult::Success();});});if(!r)return r;
        }return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeLifetime(){return std::make_unique<LifetimeGame>();}
struct ExpiryState {std::array<PlayObjectRef,2> owners{};std::array<PlayComponentRef,2> members{},old{};unsigned step=0,endings=0;};
ExpiryState* expiry=nullptr;
class ExpiryObserver final:public PlayComponent {
    JET_OBJECT_BODY(ExpiryObserver,PlayComponent)
public:ExpiryObserver(PlayComponentRef member,unsigned& endings):member_(member),endings_(endings){}
private:
    Core::RuntimeResult OnUpdate(float)override{
        auto state=InspectComponent(member_);JET_CHECK(state);
        if(state.state==PlayReferenceState::Ending){++endings_;JET_CHECK(!FindComponent<ValidationLifetimeComponent>(member_).borrow);return RequestRemove().result;}
        return Core::RuntimeResult::Success();
    }
    PlayComponentRef member_;unsigned& endings_;
};
JET_OBJECT_IMPL_NO_FACTORY(ExpiryObserver,PlayComponent)
class ExpiryGame final:public PlayGame {
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t)override{auto r=RegisterValidationComponents(t);return r?t.RegisterComponent<ExpiryObserver>():r;}
    Core::RuntimeResult OnLevelSetup(PlayWorld w)override{auto a=w.Create<ValidationMarker>({});if(!a)return a.result;auto b=w.Create<ValidationProbe>({});expiry->owners={a.object,b.object};return b.result;}
    Core::RuntimeResult OnFrame(float)override{
        auto& s=*expiry;
        for(unsigned i=0;i<2;++i){
            if(s.step==5&&i==0){JET_CHECK(GetWorld().RequestDestroy(s.owners[i]));continue;}
            auto owner=GetWorld().Find<PlayObject>(s.owners[i]);JET_CHECK(owner.borrow);
            JET_CHECK(owner.borrow.Use([&](PlayObject& o){
                if(s.step==0){if(s.old[i].IsValid())JET_CHECK(o.InspectComponent(s.old[i]).state==PlayReferenceState::Expired);
                    ComponentSpawnDesc d;d.key="short_lifetime";d.updateEnabled=true;auto made=o.AddComponent<ValidationLifetimeComponent>(d,.05f);
                    JET_CHECK(made&&made.component!=s.old[i]);s.members[i]=made.component;JET_CHECK(o.InspectComponent(made.component).state==PlayReferenceState::Pending);
                    d.key="expiry_observer";JET_CHECK(o.AddComponent<ExpiryObserver>(d,made.component,s.endings));
                }else if(s.step==1||s.step==2){auto found=o.FindComponent<ValidationLifetimeComponent>(s.members[i]);JET_CHECK(found.borrow);
                    JET_CHECK(found.borrow.Use([&](ValidationLifetimeComponent& c){JET_CHECK(c.Duration()==.05f&&c.Elapsed()==0);return Core::RuntimeResult::Success();}));
                }else if(s.step==3){JET_CHECK(o.InspectComponent(s.members[i]).state==PlayReferenceState::Expired);
                }else if(s.step==4){JET_CHECK(o.InspectComponent(s.members[i]).state==PlayReferenceState::Expired);}
                return Core::RuntimeResult::Success();
            }));
        }
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeExpiry(){return std::make_unique<ExpiryGame>();}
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
JET_TEST("Validation components survive a surface gap while World and session replacement expire native identities"){
    duration=1;observations=0;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeLifetime,{},source));
    std::array<PlayComponentRef,2> previous;
    {Tests::HeadlessHost host(*source,1422);JET_CHECK(host.Initialize({})&&host.Tick(.1));previous=lifetimeRefs;
        RenderBackend::RenderSurfaceDesc surface;surface.width=640;surface.height=480;surface.generation=1;
        JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::InitialLoad,surface));
        JET_CHECK(host.UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated)&&host.Tick(.1));surface.generation=2;
        JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::SurfaceRecreated,surface)&&host.Tick(0));
        JET_CHECK(lifetimeRefs==previous&&lastElapsed>=.2f);
        JET_CHECK(host.RequestOpenWorld({"Replacement"})&&host.Tick(0));
        for(unsigned i=0;i<2;++i)JET_CHECK(lifetimeRefs[i]!=previous[i]&&!host.Runtime().Objects().Resolve(previous[i].Object()));
        previous=lifetimeRefs;JET_CHECK(host.Shutdown());}
    {Tests::HeadlessHost host(*source,1423);JET_CHECK(host.Initialize({})&&host.Tick(0));
        for(unsigned i=0;i<2;++i)JET_CHECK(lifetimeRefs[i].Object().domain!=previous[i].Object().domain&&!host.Runtime().Objects().Resolve(previous[i].Object()));
        JET_CHECK(host.Shutdown());}
}
JET_TEST("Validation lifetime self removal zero delta key reuse and owner close use both real owner classes"){
    ExpiryState state;expiry=&state;Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(CreatePlayApplication(&MakeExpiry,{},source));
    Tests::HeadlessHost host(*source,1424);JET_CHECK(host.Initialize({}));const auto baseline=host.Runtime().Objects().AliveCount();
    for(unsigned n=0;n<3;++n){state.step=0;JET_CHECK(host.Tick(0));state.step=1;JET_CHECK(host.Tick(0)&&host.Tick(0));
        state.step=2;JET_CHECK(host.Tick(.1));state.step=3;JET_CHECK(host.Tick(0));
        state.step=4;JET_CHECK(host.Tick(0));JET_CHECK(host.Runtime().Objects().AliveCount()==baseline);state.old=state.members;
        JET_CHECK(state.endings==2*(n+1));
    }
    state.step=0;JET_CHECK(host.Tick(0));state.step=1;JET_CHECK(host.Tick(0));state.step=5;JET_CHECK(host.Tick(0));
    JET_CHECK(!host.Runtime().Objects().Resolve(state.members[0].Object())&&host.Runtime().Objects().Resolve(state.members[1].Object()));
    JET_CHECK(host.Shutdown()&&!host.Runtime().Objects().Resolve(state.members[1].Object()));
}
JET_TEST("T059 ContentValidation opt-in four-part assembly model prototype executes end-to-end with chained hierarchy"){
    Tests::FixtureLevelRecords content("ContentValidation");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreateContentValidationModelPrototypeApplication(content.boot,source));
    Tests::CookedFixtureSource bytes;Tests::ResidencyTestBackend graphics;graphics.submitReady=true;
    struct Witness final : EngineRuntime::IGameDiagnosticSink {
        std::vector<std::string> logs;
        bool done=false;
        void Record(const char* s,const char* m)noexcept override{
            if(s&&m&&std::string_view(s)=="ContentValidation.ModelPrototype"){logs.emplace_back(m);if(logs.back().find("event=done;")!=std::string::npos)done=true;}
        }
    } witness;
    EngineRuntime::EngineRuntime runtime(graphics,*source,15900,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor,{},&witness);
    JET_CHECK(runtime.Initialize({}));
    RenderBackend::RenderSurfaceDesc surf{};surf.width=640;surf.height=480;surf.generation=1;
    surf.colorFormat=RenderBackend::SurfaceFormat::R8G8B8A8Unorm;surf.imageCount=2;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,surf));
    for(int i=0;i<256&&!witness.done;++i)JET_CHECK(runtime.Tick(.016,{})&&runtime.RenderFrame());
    for(const auto& l:witness.logs)std::printf("[T059.ContentValidation] %s\n",l.c_str());
    if(!witness.done){
        const auto st=runtime.GetStartupStatus();
        std::printf("[T059.Fail] startupState=%u code=%u world=%d\n",
            unsigned(st.state),unsigned(st.code),runtime.CurrentWorld()!=nullptr);
        for(const auto& e:runtime.Diagnostics().Events())std::printf("[T059.Diag] %s: %s\n",e.stage.c_str(),e.message.c_str());
    }
    JET_CHECK(witness.done);
    JET_CHECK(runtime.FinalizeShutdown());
}
