// Pre-fix counterexample, compiled only against the archived original headers.
#include "IGameInstance.h"
#include "ObjectTable.h"
void Misuse(JetEngine::EngineRuntime::EngineRuntime& engine) {
    auto& objects = JetEngine::EngineRuntime::SessionObjects(engine);
    JetEngine::ObjectRuntime::ObjectTable::SafePointScope scope(objects);
    objects.FlushPendingDestroy();
}
