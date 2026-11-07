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
void Author(PlayTypeRegistry& t,PlayObject& owner){t.RegisterComponent<UserBehavior>();ComponentSpawnDesc d;d.key="second";owner.AddComponent<UserBehavior>(d);ComponentDiagnosticStatus status;owner.GetComponentDiagnostic(owner.GetRootComponent(),status);}
