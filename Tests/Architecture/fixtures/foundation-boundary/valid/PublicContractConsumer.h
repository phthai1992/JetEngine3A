#pragma once

#include "ApplicationLaunchDesc.h"
#include "IGameInstance.h"
#include "IGraphicsDevice.h"

namespace JetEngine::ArchitectureFixtures {
struct PublicContractConsumer final {
    Application::ApplicationLaunchDesc launch;
    GraphicsRHI::IGraphicsDevice* graphics = nullptr;
    EngineRuntime::IGameInstance* game = nullptr;
};
} // namespace JetEngine::ArchitectureFixtures
