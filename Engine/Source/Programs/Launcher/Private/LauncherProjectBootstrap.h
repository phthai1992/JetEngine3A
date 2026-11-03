#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
#include "IGameInstance.h"
#include "IGameInstanceSource.h"
#include "ProjectContent.h"

namespace JetEngine::Launcher::Private {

struct LauncherProjectBootstrap final {
    Application::ApplicationLaunchDesc launch;
    EngineRuntime::GameInstanceFactory gameFactory = nullptr;
    // Application root: outlives Runtime/device resets and supported view use.
    Core::Owned<EngineRuntime::IGameInstanceSource> applicationSource;
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation;
#endif
    const Asset::ProjectContentDesc* content=nullptr;
    const char* resourceProfileHash="";
};

using ApplicationSourceFactory = Core::RuntimeResult (*)(Core::Owned<EngineRuntime::IGameInstanceSource>&);
// Checked creation leaves output unchanged on all failed/throwing/null paths.
[[nodiscard]] inline Core::RuntimeResult CreateLauncherApplicationSource(ApplicationSourceFactory factory,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if (!factory) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
        "Bootstrap.Source", "Application factory is absent.");
    Core::Owned<EngineRuntime::IGameInstanceSource> provisional;
    try {
        auto result = factory(provisional);
        if (!result) return result;
        if (!provisional) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
            "Bootstrap.Source", "Application factory returned success without a source.");
    } catch (...) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
            "Bootstrap.Source", "Application factory threw.");
    }
    out = std::move(provisional);
    return Core::RuntimeResult::Success();
}
[[nodiscard]] Core::RuntimeResult BuildLauncherProjectBootstrap(int argc,
    const char* const* argv, LauncherProjectBootstrap& out);

} // namespace JetEngine::Launcher::Private
