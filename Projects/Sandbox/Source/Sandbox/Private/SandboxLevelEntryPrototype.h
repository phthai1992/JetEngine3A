#pragma once
#include "Host/PlayApplication.h"
namespace JetEngine::Sandbox {
struct SandboxEntryWitness {
    EngineRuntime::InitialLevelSet set{};
    GameFramework::PlayObjectRef main{}, stream{};
    GameFramework::PlayLevel mainView{};
    unsigned configured = 0, constructed = 0;
    double speed = 0;
};
// Project-private non-shipping proof composition. The catalog/witness borrow
// outlives this source, Runtime and every supported copied view use.
Core::RuntimeResult
CreateSandboxLevelEntryPrototype(const EngineRuntime::SourceBootOptions&, SandboxEntryWitness&,
                                 Core::Owned<EngineRuntime::IGameInstanceSource>&);
}
