#include "PlayObject.h"
#include "PlayTypeRegistry.h"
using namespace JetEngine::GameFramework;
class Declared : public PlayObject {
    JET_OBJECT_BODY(Declared, PlayObject)
};
class MissingDeclaration final : public Declared {};
void Check(PlayWorld world, PlayTypeRegistry& types, PlayObjectRef ref) {
    (void)world.Create<MissingDeclaration>({});
    (void)world.Find<MissingDeclaration>(ref);
    (void)types.Register<MissingDeclaration>();
}

void CheckLevel(PlayLevel level, PlayObjectRef ref) {
    (void)level.Create<MissingDeclaration>({});
    (void)level.Find<MissingDeclaration>(ref);
}
