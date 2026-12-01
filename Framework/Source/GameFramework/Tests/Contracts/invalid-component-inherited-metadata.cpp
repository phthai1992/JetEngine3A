#include "PlayObject.h"
#include "PlayTypeRegistry.h"
using namespace JetEngine::GameFramework;
class Declared : public PlayComponent {
    JET_OBJECT_BODY(Declared, PlayComponent)
};
class Undeclared final : public Declared {};
void Invalid(PlayTypeRegistry& t, PlayObject& o, ComponentBuilder& b) {
    t.RegisterComponent<Undeclared>();
    o.AddComponent<Undeclared>({});
    b.AddComponent<Undeclared>({});
    o.FindComponent<Undeclared>({});
}
