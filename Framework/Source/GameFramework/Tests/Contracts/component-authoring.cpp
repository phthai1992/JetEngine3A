#if __has_include("EngineRuntime.h") || __has_include("World.h")
#error Component authoring acquired native authority.
#endif
#include "PlayObject.h"
#include "PlayTypeRegistry.h"
using namespace JetEngine::GameFramework;
class UserBehavior final:public PlayComponent {JET_OBJECT_BODY(UserBehavior,PlayComponent)};
class UserOwner final:public PlayObject {
    JET_OBJECT_BODY(UserOwner,PlayObject)
    JetEngine::Core::RuntimeResult OnCompose(ComponentBuilder& b)override{ComponentSpawnDesc d;d.key="user";return b.AddComponent<UserBehavior>(d).result;}
    JetEngine::Core::RuntimeResult OnStart()override{auto c=FindComponentByKey<UserBehavior>("user");return c.borrow.Use([](UserBehavior&){return JetEngine::Core::RuntimeResult::Success();});}
};
void Author(PlayTypeRegistry& t,PlayObject& owner){t.RegisterComponent<UserBehavior>();ComponentSpawnDesc d;d.key="second";auto made=owner.AddComponent<UserBehavior>(d);owner.RequestRemoveComponent(made.component);ComponentDiagnosticStatus status;owner.GetComponentDiagnostic(owner.GetRootComponent(),status);}
void Access(UserBehavior& component){
    auto reference=component.Reference();auto owner=component.GetOwnerRef();auto key=component.GetKey();
    auto found=component.FindOwner<UserOwner>();
    if(found.borrow)found.borrow.Use([](UserOwner&){return JetEngine::Core::RuntimeResult::Success();});
    auto world=component.GetWorld();auto level=component.GetLevel();auto manager=component.GetLevelManager();auto input=component.Input();
    component.SetUpdateEnabled(false);component.RequestRemove();
    (void)reference;(void)owner;(void)key;(void)world;(void)level;(void)manager;(void)input;
}
