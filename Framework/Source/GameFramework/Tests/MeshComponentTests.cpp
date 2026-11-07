#include "PlayComponentTestFixture.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "CookedCatalogFixture.h"
#include "RenderSceneBuilder.h"
#include "TestFramework.h"
#include <thread>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;
namespace {
using A=PlayComponentTestAccess;
template<class F> void Mesh(ComponentScenario& s,PlayComponentRef ref,F&& f){auto found=s.receiver->FindComponent<StaticMeshComponent>(ref);JET_CHECK(found&&found.borrow);JET_CHECK(found.borrow.Use(std::forward<F>(f)));}
Core::RuntimeResult OpenMeshes(GameFrameworkFixture& f,ComponentScenario& s,JetEngine::Tests::CookedFixtureSource& bytes,const Asset::ProjectContentDesc& content,const PlayLimits& limits={}){
    componentSeed=&s;s.configure=+[](PlayTypeRegistry& t){return t.RegisterComponent<StaticMeshComponent>();};return f.Open(&MakeComponentGame,limits,true,&bytes,&content);
}
JET_TEST("Mesh pair selection is atomic and conveniences require the opposite selection"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords project("Sandbox");ComponentScenario s;
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){auto made=b.AddComponent<StaticMeshComponent>({"mesh"});s.a=made.component;return made.result;};
    GameFrameworkFixture f;JET_CHECK(OpenMeshes(f,s,bytes,project.descriptor));auto& w=A::State(*s.receiver);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);PlayVisual visual;JET_CHECK(s.world.StartupVisual(visual));
        Mesh(s,s.a,[&](StaticMeshComponent& c){
            PlayVisual read;JET_CHECK(!c.SetMesh(visual.mesh)&&!c.SetMaterial(visual.material));JET_CHECK(c.GetVisual(read)&&!read.mesh.IsValid()&&!read.material.IsValid());
            JET_CHECK(c.SetVisual(visual));JET_CHECK(!c.SetVisual({visual.material,visual.mesh})&&!c.SetVisual({visual.mesh,{}}));
            JET_CHECK(c.GetVisual(read)&&read.mesh==visual.mesh&&read.material==visual.material);
            JET_CHECK(c.SetMesh(visual.mesh)&&c.SetMaterial(visual.material));JET_CHECK(c.ClearVisual());
            PlayVisualStatus status;JET_CHECK(c.GetVisualStatus(status)&&status.state==PlayVisualState::None);return Core::RuntimeResult::Success();});}
    JET_CHECK(f.Close());
}
JET_TEST("Mesh local and owner visibility restore content independently of parent visibility and legacy root visual"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords project("Sandbox");ComponentScenario s;
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){auto a=b.AddComponent<StaticMeshComponent>({"parent"});JET_CHECK(a);s.a=a.component;
        ComponentSpawnDesc d;d.key="child";d.scene=ScenePlacementDesc{};d.scene->parent=s.a;auto child=b.AddComponent<StaticMeshComponent>(d);s.b=child.component;return child.result;};
    GameFrameworkFixture f;JET_CHECK(OpenMeshes(f,s,bytes,project.descriptor));auto& w=A::State(*s.receiver);auto& native=A::Native(w);
    const auto count=[&](){RenderCore::RenderScene scene;RenderCore::RenderSceneBuilder b(scene);b.Begin();native.UpdateTransforms();native.ExtractRenderScene(b);for(const auto& item:scene.items)JET_CHECK(item.content.mesh.IsValid()&&item.content.material.IsValid());return scene.items.size();};
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);PlayVisual visual;JET_CHECK(s.world.StartupVisual(visual));
        for(auto ref:{s.a,s.b})Mesh(s,ref,[&](StaticMeshComponent& c){return c.SetVisual(visual);});JET_CHECK(s.receiver->SetVisual(visual));JET_CHECK(count()==3);
        Mesh(s,s.a,[](StaticMeshComponent& c){return c.SetVisible(false);});JET_CHECK(count()==2);
        JET_CHECK(s.receiver->SetVisible(false)&&count()==0);JET_CHECK(s.receiver->SetVisible(true)&&count()==2);
        JET_CHECK(s.receiver->ClearVisual()&&count()==1);Mesh(s,s.a,[](StaticMeshComponent& c){return c.SetVisible(true);});JET_CHECK(count()==2);
        Mesh(s,s.b,[&](StaticMeshComponent& c){JET_CHECK(c.SetVisible(false)&&count()==1);JET_CHECK(c.SetVisible(true)&&count()==2);return Core::RuntimeResult::Success();});}
    JET_CHECK(f.Close());
}
JET_TEST("Mesh components and legacy visuals share the exact aggregate tuple cap including hidden selections"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureCatalogRecords project("Sandbox");ComponentScenario s;PlayLimits limits;limits.maxVisualTuples=2;
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){auto a=b.AddComponent<StaticMeshComponent>({"first"});JET_CHECK(a);s.a=a.component;auto c=b.AddComponent<StaticMeshComponent>({"second"});s.b=c.component;return c.result;};
    GameFrameworkFixture f;JET_CHECK(OpenMeshes(f,s,bytes,project.descriptor,limits));auto& w=A::State(*s.receiver);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);PlayVisualChoices choices;JET_CHECK(s.world.AvailableVisuals(choices)&&choices.meshCount>=3&&choices.materialCount);
        const PlayVisual a{choices.meshes[0],choices.materials[0]},b{choices.meshes[1],choices.materials[0]},c{choices.meshes[2],choices.materials[0]};
        JET_CHECK(s.receiver->SetVisual(a));Mesh(s,s.a,[&](StaticMeshComponent& m){return m.SetVisual(a);});Mesh(s,s.b,[&](StaticMeshComponent& m){JET_CHECK(m.SetVisual(b));return m.SetVisible(false);});
        JET_CHECK(s.receiver->SetVisual(c).Code()==Core::RuntimeResultCode::CapacityExceeded);
        Mesh(s,s.a,[&](StaticMeshComponent& m){JET_CHECK(m.SetVisual(c).Code()==Core::RuntimeResultCode::CapacityExceeded);PlayVisual out;JET_CHECK(m.GetVisual(out)&&out.mesh==a.mesh);return Core::RuntimeResult::Success();});
        Mesh(s,s.b,[](StaticMeshComponent& m){return m.ClearVisual();});JET_CHECK(s.receiver->SetVisual(c));}
    JET_CHECK(f.Close());
}
JET_TEST("Mesh aggregate admits exactly 64 shared tuples across root and 63 mesh components"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureCatalogRecords project("Sandbox");ComponentScenario s;
    s.compose=+[](ComponentBuilder& b,ComponentScenario&){for(unsigned i=0;i<63;++i){const auto key=std::string("part_")+std::to_string(i);auto made=b.AddComponent<StaticMeshComponent>({key});if(!made)return made.result;}return Core::RuntimeResult::Success();};
    GameFrameworkFixture f;JET_CHECK(OpenMeshes(f,s,bytes,project.descriptor));auto& w=A::State(*s.receiver);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);PlayVisualChoices choices;JET_CHECK(s.world.AvailableVisuals(choices)&&choices.meshCount==9&&choices.materialCount==9);
        std::array<PlayComponentRef,63> refs{};auto list=s.receiver->FindComponents<StaticMeshComponent>(refs.data(),refs.size());JET_CHECK(list&&list.written==63);
        JET_CHECK(s.receiver->SetVisual({choices.meshes[0],choices.materials[0]}));
        for(unsigned i=0;i<refs.size();++i)Mesh(s,refs[i],[&](StaticMeshComponent& m){return m.SetVisual({choices.meshes[(i+1)/9],choices.materials[(i+1)%9]});});
        JET_CHECK(s.receiver->SetVisual({choices.meshes[8],choices.materials[8]}).Code()==Core::RuntimeResultCode::CapacityExceeded);
        Mesh(s,refs.back(),[&](StaticMeshComponent& m){JET_CHECK(m.SetVisual({choices.meshes[8],choices.materials[8]}).Code()==Core::RuntimeResultCode::CapacityExceeded);return m.SetVisual({choices.meshes[0],choices.materials[0]});});
        JET_CHECK(s.receiver->SetVisual({choices.meshes[8],choices.materials[8]}));}
    JET_CHECK(f.Close());
}
JET_TEST("Mesh constructor settings apply before author Prepare and wrong thread or removed issuers leave outputs unchanged"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords project("Sandbox");PlayVisual visual{project.descriptor.files[0].payload.id,project.descriptor.files[2].payload.id};ComponentScenario s;s.context=&visual;
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){auto made=b.AddComponent<StaticMeshComponent>({"configured"},StaticMeshSettings{*static_cast<PlayVisual*>(s.context),false});s.a=made.component;return made.result;};
    GameFrameworkFixture f;JET_CHECK(OpenMeshes(f,s,bytes,project.descriptor));auto& w=A::State(*s.receiver);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);JET_CHECK(!A::Native(w).IsDrawable(A::Member(w,s.a).entity));
        Mesh(s,s.a,[&](StaticMeshComponent& m){PlayVisual out;JET_CHECK(m.GetVisual(out)&&out.mesh==visual.mesh&&out.material==visual.material);JET_CHECK(m.SetVisible(true)&&A::Native(w).IsDrawable(A::Member(w,s.a).entity));
            Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;std::thread t([&]{PlayVisual copied;copied.mesh=visual.material;code=m.GetVisual(copied).Code();JET_CHECK(copied.mesh==visual.material);});t.join();JET_CHECK(code==Core::RuntimeResultCode::ThreadViolation);
            auto saved=m.GetWorld();JET_CHECK(m.RequestRemove());PlayVisual unchanged;unchanged.mesh=visual.material;JET_CHECK(!m.GetVisual(unchanged)&&unchanged.mesh==visual.material);JET_CHECK(!saved.ClearCamera());return Core::RuntimeResult::Success();});}
    // Private receiver access isolates the final-read ceiling without claiming
    // that this synthetic invocation dispatched a lifecycle callback.
    {Invocation call(A::Arena(w),A::Key(w),Stage::Stop,nullptr,true);PlayVisualStatus final;
        auto& mesh=static_cast<StaticMeshComponent&>(*A::Member(w,s.a).object);JET_CHECK(mesh.GetVisualStatus(final)&&final.state==PlayVisualState::NotRequested);}
    JET_CHECK(f.Close());
}
JET_TEST("Mesh incomplete constructor selection fails before owner Prepare"){
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords project("Sandbox");PlayVisual visual{project.descriptor.files[0].payload.id,{}};ComponentScenario s;s.context=&visual;
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){return b.AddComponent<StaticMeshComponent>({"invalid"},StaticMeshSettings{*static_cast<PlayVisual*>(s.context)}).result;};
    GameFrameworkFixture f;auto result=OpenMeshes(f,s,bytes,project.descriptor);JET_CHECK(!result&&result.Code()==Core::RuntimeResultCode::InvalidArgument&&s.ownerPrepares==0);JET_CHECK(f.Close());
}
JET_TEST("Four managed mesh parts and one camera extract once and Ending parts cannot be restored by owner visibility"){
    struct Assembly {std::array<PlayComponentRef,4> parts{};PlayComponentRef camera{};PlayVisual visual{};} assembly;
    JetEngine::Tests::CookedFixtureSource bytes;JetEngine::Tests::FixtureProjectRecords project("Sandbox");assembly.visual={project.descriptor.files[0].payload.id,project.descriptor.files[2].payload.id};ComponentScenario s;s.context=&assembly;
    s.configure=+[](PlayTypeRegistry& t){auto r=t.RegisterComponent<StaticMeshComponent>();return r?t.RegisterComponent<CameraComponent>():r;};
    s.compose=+[](ComponentBuilder& b,ComponentScenario& s){auto& a=*static_cast<Assembly*>(s.context);
        for(unsigned i=0;i<a.parts.size();++i){const auto key=std::string("part_")+std::to_string(i);ComponentSpawnDesc d;d.key=key;d.scene=ScenePlacementDesc{};d.scene->local.translation=Math::Vec3(static_cast<float>(i),0,5);auto made=b.AddComponent<StaticMeshComponent>(d,StaticMeshSettings{a.visual});if(!made)return made.result;a.parts[i]=made.component;}
        auto made=b.AddComponent<CameraComponent>({"camera"});a.camera=made.component;return made.result;};
    componentSeed=&s;GameFrameworkFixture f;JET_CHECK(f.Open(&MakeComponentGame,{},false,&bytes,&project.descriptor));auto& w=A::State(*s.receiver);
    GraphicsRHI::RenderSurfaceDesc surface;surface.width=640;surface.height=480;surface.generation=1;f.Host().Graphics().acquireStatus=GraphicsRHI::FrameAcquireStatus::Ready;JET_CHECK(f.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad,surface));
    JET_CHECK(f.Host().RenderFrame()&&f.Host().Runtime().LastExtractedItemCount()==0);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);JET_CHECK(s.world.SetCamera(assembly.camera));}
    // NullGraphics rejects actual uploads; the native extraction count is the
    // oracle here, not display/GPU readiness.
    JET_CHECK(!f.Host().RenderFrame()&&f.Host().Runtime().LastExtractedItemCount()==4);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);const auto removed=A::Member(w,assembly.parts[0]).entity;JET_CHECK(s.receiver->RequestRemoveComponent(assembly.parts[0]));JET_CHECK(!A::Native(w).IsDrawable(removed));
        JET_CHECK(s.receiver->SetVisible(false)&&s.receiver->SetVisible(true));JET_CHECK(!A::Native(w).IsDrawable(removed));}
    JET_CHECK(f.Host().Tick(0));JET_CHECK(!f.Host().RenderFrame()&&f.Host().Runtime().LastExtractedItemCount()==3);
    {Invocation call(A::Arena(w),A::Key(w),Stage::GameFrame);JET_CHECK(s.receiver->RequestRemoveComponent(assembly.camera));}
    JET_CHECK(f.Host().Tick(0)&&f.Host().RenderFrame()&&f.Host().Runtime().LastExtractedItemCount()==0);JET_CHECK(f.Close());
}
}
