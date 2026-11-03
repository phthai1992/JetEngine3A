#pragma once
#include "IGameInstanceSource.h"
namespace JetEngine::ContentValidation {
Core::RuntimeResult CreateContentValidationPlayApplication(Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
