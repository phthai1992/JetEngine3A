#include "IGameInstance.h"
void Misuse(JetEngine::EngineRuntime::EngineRuntime& engine) {
    (void)JetEngine::EngineRuntime::SessionObjects(engine).Control();
}
