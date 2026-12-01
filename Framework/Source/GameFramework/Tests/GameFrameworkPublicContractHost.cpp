// Native test driver only. Its include roots are scoped to this file; the
// authoring example is independently compiled with ordinary public roots.
#include "Host/PlayApplication.h"
#include "HeadlessHost.h"
namespace JetEngine::GameFramework::ContractExample {
Core::Owned<PlayGame> CreateGame();
bool Verified();
}
int main() {
    using namespace JetEngine;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    if (!GameFramework::CreatePlayApplication(&GameFramework::ContractExample::CreateGame, {},
                                              source))
        return 1;
    Tests::HeadlessHost host(*source, 1200);
    if (!host.Initialize({}))
        return 2;
    Application::InputSnapshot input;
    input.sampleSequence = 77;
    input.down = Application::ToInputButtonMask(Application::InputButton::D);
    if (!host.Tick(0.25, input) || !host.Tick(0, input))
        return 3;
    if (!host.Shutdown())
        return 4;
    return GameFramework::ContractExample::Verified() ? 0 : 5;
}
