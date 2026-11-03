#pragma once
#include "IGameInstanceSource.h"
namespace JetEngine::Sandbox {
Core::RuntimeResult CreateSandboxPlayApplication(Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
