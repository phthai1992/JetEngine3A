#include "IGameInstance.h"
void Misuse(JetEngine::EngineRuntime::EngineRuntime& engine) {
    JetEngine::ObjectRuntime::ObjectApplyScope scope(
        JetEngine::EngineRuntime::SessionObjects(engine));
}
