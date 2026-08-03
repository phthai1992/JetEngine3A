#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
#include "IGameRuntimeClient.h"

namespace JetEngine::Launcher::Private {

struct LauncherProjectBootstrap final {
    Application::ApplicationLaunchDesc launch;
    EngineRuntime::GameRuntimeClientFactory gameFactory = nullptr;
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation;
#endif
};

[[nodiscard]] LauncherProjectBootstrap BuildLauncherProjectBootstrap(int argc, const char* const* argv);

} // namespace JetEngine::Launcher::Private
