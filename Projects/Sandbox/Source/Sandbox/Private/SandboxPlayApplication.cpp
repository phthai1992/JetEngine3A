#include "SandboxPlayApplication.h"
#include "SandboxPlayGame.h"
#include "Host/PlayApplication.h"
namespace JetEngine::Sandbox {
Core::RuntimeResult
CreateSandboxPlayApplication(Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    return GameFramework::CreatePlayApplication(&CreateSandboxPlayGame, {}, out);
}
}
