#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
#include "IGameInstance.h"
#include "ProjectContent.h"

namespace JetEngine::Launcher::Private {

struct LauncherProjectBootstrap final {
    Application::ApplicationLaunchDesc launch;
    EngineRuntime::GameInstanceFactory gameFactory = nullptr;
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation;
#endif
    const Asset::ProjectContentDesc* content=nullptr;
    const char* resourceProfileHash="";
};

[[nodiscard]] LauncherProjectBootstrap BuildLauncherProjectBootstrap(int argc, const char* const* argv);

} // namespace JetEngine::Launcher::Private
