#include "IGameInstance.h"
void Misuse(JetEngine::EngineRuntime::EngineRuntime& engine) {
    JetEngine::EngineRuntime::SessionObjects(engine).FlushPendingDestroy();
}
