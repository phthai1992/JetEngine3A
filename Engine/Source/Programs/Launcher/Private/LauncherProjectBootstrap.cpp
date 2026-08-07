#include "LauncherProjectBootstrap.h"

#include "SandboxGameInstance.h"

#if JETENGINE_ENABLE_AUTOMATION
#include <cstring>
#endif

namespace JetEngine::Launcher::Private {

LauncherProjectBootstrap BuildLauncherProjectBootstrap(int argc, const char* const* argv) {
#if JETENGINE_ENABLE_AUTOMATION
    bool automation = false;
    bool capture = false;
    bool reset = false;
    AutomationFailureStage failure = AutomationFailureStage::None;
    for (int index = 1; index < argc; ++index) {
        const char* argument = argv[index];
        if (!argument) { continue; }
        if (std::strcmp(argument, "--automation") == 0) { automation = true; }
        else if (std::strcmp(argument, "--capture-triangle") == 0) { capture = true; }
        else if (std::strcmp(argument, "--fail-stage=initialize") == 0) { failure = AutomationFailureStage::Initialize; }
        else if (std::strcmp(argument, "--fail-stage=load-surface") == 0) { failure = AutomationFailureStage::LoadSurface; }
        else if (std::strcmp(argument, "--inject-device-reset") == 0) { reset = true; }
    }
#else
    (void)argc;
    (void)argv;
#endif
    Application::ApplicationLaunchDesc launch;
    launch.windowTitle = "JetEngine Sandbox";
    launch.clientWidth = 1280;
    launch.clientHeight = 720;
#if JETENGINE_ENABLE_AUTOMATION
    return LauncherProjectBootstrap{launch, &Sandbox::CreateSandboxGameInstance,
                                    AutomationOptions{automation, capture, failure, reset}};
#else
    return LauncherProjectBootstrap{launch, &Sandbox::CreateSandboxGameInstance};
#endif
}

} // namespace JetEngine::Launcher::Private
