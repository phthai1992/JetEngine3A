#pragma once
#include "IGameInstanceSource.h"
namespace JetEngine::ContentValidation {
Core::RuntimeResult CreateContentValidationLevelStreamingApplication(const EngineRuntime::SourceBootOptions&,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
