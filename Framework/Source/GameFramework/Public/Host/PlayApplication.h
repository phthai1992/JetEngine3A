#pragma once
#include "PlayGame.h"
#include "IGameInstanceSource.h"
namespace JetEngine::GameFramework {
// Separate host integration surface. Output transfers the application root;
// it must outlive all sessions and supported uses of issued views, including
// across session resets. Failure leaves out unchanged. No graphics API.
Core::RuntimeResult CreatePlayApplication(PlayGameFactory,const PlayLimits&,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
