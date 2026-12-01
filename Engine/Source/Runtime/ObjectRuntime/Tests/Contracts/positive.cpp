#include "IGameInstance.h"
#include "ObjectAccess.h"
#include <type_traits>
using namespace JetEngine;
static_assert(sizeof(ObjectRuntime::ObjectId) == 16);
static_assert(
    !std::is_constructible_v<ObjectRuntime::ObjectApplyScope, ObjectRuntime::ObjectAccess>);
static_assert(!std::is_constructible_v<ObjectRuntime::ObjectControl, ObjectRuntime::ObjectAccess>);
void Client(EngineRuntime::EngineRuntime& engine, ObjectRuntime::ObjectCloseAccess close) {
    auto access = EngineRuntime::SessionObjects(engine);
    (void)access.Resolve({});
    (void)access.Destroy({});
    (void)close.DestroyImmediate({});
    ObjectRuntime::ObjectTable independent;
    auto scope = independent.Control().OpenCloseScope();
    (void)scope.CloseAccess();
}
