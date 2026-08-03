#include "SandboxGameModule.h"

#include <type_traits>

static_assert(std::is_base_of_v<JetEngine::EngineRuntime::IGameRuntimeClient,
                                JetEngine::Sandbox::SandboxGameModule>);

int main() {
    auto game = JetEngine::Sandbox::CreateSandboxGameModule();
    return game ? 0 : 1;
}
