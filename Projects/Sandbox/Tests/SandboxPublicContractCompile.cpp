#include "SandboxGameInstance.h"

#include <type_traits>

static_assert(std::is_base_of_v<JetEngine::EngineRuntime::IGameInstance,
                                JetEngine::Sandbox::SandboxGameInstance>);

// This target's build manifest entry deliberately omits
// Engine/Source/Runtime/GraphicsRHI/Public from its include path (T059): the
// game entry contract must be reachable -- and this file must compile --
// without any graphics device, frame, command-recording, or
// presentation-surface type in scope.

int main() {
    auto game = JetEngine::Sandbox::CreateSandboxGameInstance();
    return game ? 0 : 1;
}
