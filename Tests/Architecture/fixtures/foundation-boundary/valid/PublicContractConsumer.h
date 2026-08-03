#pragma once

#include "ApplicationLaunchDesc.h"
#include "IGameRuntimeClient.h"
#include "IGraphicsDevice.h"

namespace JetEngine::ArchitectureFixtures {
struct PublicContractConsumer final {
    Application::ApplicationLaunchDesc launch;
    GraphicsRHI::IGraphicsDevice* graphics = nullptr;
    EngineRuntime::IGameRuntimeClient* game = nullptr;
};
} // namespace JetEngine::ArchitectureFixtures
