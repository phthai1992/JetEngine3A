#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
namespace { using A=PlayComponentTestAccess; }

JET_TEST("Components dynamic Prepare and Start finish before Frame on a zero delta boundary without owner restart"){
    ComponentScenario s;
    s.prepare=+[](PlayObject& owner,ComponentScenario& s){
        ComponentSpawnDesc d;d.key="runtime";auto made=owner.AddComponent<TestComponent>(d,s);
        JET_CHECK(made&&s.hooks[0]==0&&s.hooks[1]==0);s.a=made.component;
        JET_CHECK(owner.InspectComponent(s.a).state==PlayReferenceState::Pending);
        return Core::RuntimeResult::Success();
    };
    s.frame=+[](ComponentScenario& s){
        JET_CHECK(s.hooks[0]==1&&s.hooks[1]==1&&s.hooks[2]==0);
        auto found=s.receiver->FindComponent<TestComponent>(s.a);JET_CHECK(found&&found.borrow);
        return found.borrow.Use([](TestComponent& c){JET_CHECK(c.value==17);return Core::RuntimeResult::Success();});
    };
    GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s));JET_CHECK(s.hooks[0]==0);
    JET_CHECK(f.Host().Tick(0));JET_CHECK(s.ownerPrepares==1&&s.ownerStarts==1&&s.composes==1);
    JET_CHECK(f.Close()&&s.hooks[3]==1&&s.hooks[4]==1&&s.destroyed==1);
}

JET_TEST("Components created by Prepare Start Frame and Update cannot enter the frozen component cohort"){
    for(unsigned hook=0;hook<4;++hook){
        ComponentScenario s;s.context=&hook;
        s.prepare=+[](PlayObject& owner,ComponentScenario& s){ComponentSpawnDesc d;d.key="first";d.updateEnabled=true;auto r=owner.AddComponent<TestComponent>(d,s);s.a=r.component;return r.result;};
        s.componentHook=+[](PlayComponent& c,ComponentScenario& s,unsigned event,float){
            const auto trigger=*static_cast<unsigned*>(s.context);
            if(c.Reference()==s.a&&event==trigger&&trigger<3&&!s.b.IsValid()){
                auto owner=c.FindOwner<ComponentOwner>();JET_CHECK(owner&&owner.borrow);
                JET_CHECK(owner.borrow.Use([&](ComponentOwner& o){ComponentSpawnDesc d;d.key="later";auto r=o.AddComponent<TestComponent>(d,s);s.b=r.component;return r.result;}));
                JET_CHECK(s.receiver->InspectComponent(s.b).state==PlayReferenceState::Pending);
            }return Core::RuntimeResult::Success();
        };
        s.frame=+[](ComponentScenario& s){if(*static_cast<unsigned*>(s.context)==3&&!s.b.IsValid()){
            ComponentSpawnDesc d;d.key="later";auto r=s.receiver->AddComponent<TestComponent>(d,s);JET_CHECK(r);s.b=r.component;
        }return Core::RuntimeResult::Success();};
        GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s));JET_CHECK(f.Host().Tick(0.01));
        JET_CHECK(s.b.IsValid()&&s.hooks[0]==1&&s.hooks[1]==1);
        JET_CHECK(f.Host().Tick(0));JET_CHECK(s.hooks[0]==2&&s.hooks[1]==2&&s.ownerStarts==1);
        JET_CHECK(f.Close());
    }
}

JET_TEST("Components runtime rejection runs zero constructors for shared commands count bytes and sequence limits"){
    for(unsigned mode=0;mode<5;++mode){ComponentScenario s;PlayLimits l;
        if(mode==0)l.maxCommands=0;
        if(mode==1)l.maxComponents=1;
        if(mode==2)l.maxComponentsPerOwner=1;
        if(mode==3)l.nativeObjectBytes=sizeof(ComponentOwner)+sizeof(SceneComponent);
        if(mode==4)l.maxCreationSequence=3;
        GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s,l));auto& w=A::State(*s.receiver);
        {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);ComponentSpawnDesc d;d.key="rejected";
            auto r=s.receiver->AddComponent<TestComponent>(d,s);JET_CHECK(!r&&r.result.Code()==Core::RuntimeResultCode::CapacityExceeded&&s.constructors==0);}
        JET_CHECK(f.Close());
    }
}

JET_TEST("Components candidate due work keeps its shared command reservation until the permitted boundary"){
    ComponentScenario s;PlayLimits l;l.maxCommands=1;GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s,l));auto& w=A::State(*s.receiver);
    const auto boundary=A::Boundary(w);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);A::Boundary(w,boundary,true);
        ComponentSpawnDesc d;d.key="candidate";auto r=s.receiver->AddComponent<TestComponent>(d,s);s.a=r.component;JET_CHECK(r);
        A::Boundary(w,boundary,false);}
    JET_CHECK(f.Host().Tick(0)&&s.hooks[0]==0);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);ComponentSpawnDesc d;d.key="blocked";
        auto r=s.receiver->AddComponent<TestComponent>(d,s);JET_CHECK(!r&&r.result.Code()==Core::RuntimeResultCode::CapacityExceeded&&s.constructors==1);}
    JET_CHECK(f.Host().Tick(0)&&s.hooks[0]==1&&s.hooks[1]==1);JET_CHECK(f.Close());
}

JET_TEST("Components ordinary scene additions bind parent first at the next boundary"){
    ComponentScenario s;GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s));auto& w=A::State(*s.receiver);
    const auto entities=f.Host().Runtime().CurrentWorld()->AliveEntityCount();
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);ComponentSpawnDesc d;d.key="parent";
        auto a=s.receiver->AddComponent<SceneComponent>(d);JET_CHECK(a);s.a=a.component;
        d.key="child";d.scene=ScenePlacementDesc{};d.scene->parent=s.a;auto b=s.receiver->AddComponent<SceneComponent>(d);JET_CHECK(b);s.b=b.component;
        JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount()==entities);}
    JET_CHECK(f.Host().Tick(0));
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);
        JET_CHECK(s.receiver->FindComponent<SceneComponent>(s.a).borrow&&s.receiver->FindComponent<SceneComponent>(s.b).borrow);
        JET_CHECK(f.Host().Runtime().CurrentWorld()->AliveEntityCount()==entities+2);}
    JET_CHECK(f.Close());
}

// T026 removal oracles are authored now. T032-T034 supply the behavior and T036
// enables this explicit build control. These are not executed/passed by T031.
#if defined(JET_COMPONENT_REMOVAL_CONTRACT_TESTS)
JET_TEST("Components self and peer removal invalidate immediately without cleanup on the visitor stack"){
    ComponentScenario s;GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s));auto& w=A::State(*s.receiver);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);ComponentSpawnDesc d;d.key="self";
        auto a=s.receiver->AddComponent<TestComponent>(d,s);d.key="peer";auto b=s.receiver->AddComponent<TestComponent>(d,s);JET_CHECK(a&&b);s.a=a.component;s.b=b.component;}
    JET_CHECK(f.Host().Tick(0));
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);auto a=s.receiver->FindComponent<TestComponent>(s.a);
        JET_CHECK(a.borrow.Use([&](TestComponent& c){auto peer=c.FindComponent<TestComponent>(s.b);JET_CHECK(peer.borrow);
            JET_CHECK(s.receiver->RequestRemoveComponent(s.b));JET_CHECK(!peer.borrow.Use([](TestComponent&){return Core::RuntimeResult::Success();}));
            JET_CHECK(c.RequestRemove());JET_CHECK(c.RequestRemove().disposition==PlayRequestDisposition::AlreadyEnding);
            JET_CHECK(s.destroyed==0&&s.hooks[3]==0&&s.hooks[4]==0);return Core::RuntimeResult::Success();}));}
    JET_CHECK(f.Host().Tick(0));JET_CHECK(f.Close()&&s.destroyed==2);
}
JET_TEST("Components retain Ending keys until certified reap and stale refs never name the hundred replacements"){
    ComponentScenario s;GameFrameworkFixture f;JET_CHECK(OpenComponents(f,s));auto& w=A::State(*s.receiver);const auto bytes=A::Bytes(w);
    PlayComponentRef stale;
    for(unsigned cycle=0;cycle<100;++cycle){PlayComponentRef current;
        {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);ComponentSpawnDesc d;d.key="reused";
            auto made=s.receiver->AddComponent<TestComponent>(d,s);JET_CHECK(made);current=made.component;JET_CHECK(current!=stale);}
        JET_CHECK(f.Host().Tick(0));
        {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);auto found=s.receiver->FindComponent<TestComponent>(current);JET_CHECK(found.borrow);
            JET_CHECK(found.borrow.Use([](TestComponent& c){return c.RequestRemove().result;}));
            ComponentSpawnDesc d;d.key="reused";const auto born=s.constructors;JET_CHECK(!s.receiver->AddComponent<TestComponent>(d,s)&&s.constructors==born);
            JET_CHECK(s.receiver->InspectComponent(current).state==PlayReferenceState::Ending);}
        JET_CHECK(f.Host().Tick(0)&&f.Host().Tick(0));
        {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);JET_CHECK(s.receiver->InspectComponent(current).state==PlayReferenceState::Expired);}
        JET_CHECK(A::Bytes(w)==bytes);stale=current;
    }
    JET_CHECK(s.constructors==100&&s.destroyed==100&&s.hooks[0]==100&&s.hooks[1]==100&&s.hooks[3]==100&&s.hooks[4]==100&&s.ownerStarts==1);
    JET_CHECK(f.Close());
}
#endif
