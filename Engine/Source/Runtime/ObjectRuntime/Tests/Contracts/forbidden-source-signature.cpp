#include "IGameInstanceSource.h"
using namespace JetEngine;
using CheckedApplicationFactory =
    Core::RuntimeResult (*)(Core::Owned<EngineRuntime::IGameInstanceSource>&);
void WrongApplicationFactory(Core::Owned<EngineRuntime::IGameInstanceSource>&) {
}
CheckedApplicationFactory selection = &WrongApplicationFactory;
