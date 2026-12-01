#pragma once
#include "PlayGame.h"
#include "PlayLevelContent.h"
#include "IGameInstanceSource.h"
namespace JetEngine::GameFramework {
// Optional factory ownership transfers on entry. Root storage/factory outlive
// every created adapter/provider and supported view. Failure preserves out.
Core::RuntimeResult CreatePlayApplication(PlayGameFactory, const PlayLimits&,
                                          Core::Owned<IPlayLevelContentFactory>,
                                          EngineRuntime::SourceBootOptions,
                                          Core::Owned<EngineRuntime::IGameInstanceSource>& out);

// Separate host integration surface. Output transfers the application root;
// it must outlive all sessions and supported uses of issued views, including
// across session resets. Failure leaves out unchanged. No graphics API.
Core::RuntimeResult CreatePlayApplication(PlayGameFactory, const PlayLimits&,
                                          Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
