#include "LauncherProjectBootstrap.h"

#if !defined(JETENGINE_PROJECT_COMPOSITION)
#error Generated project composition is required.
#endif
#include "JetEngineProjectSelection.h"

#if JETENGINE_ENABLE_AUTOMATION
#include <cstring>
#endif

namespace JetEngine::Launcher::Private {

Core::RuntimeResult BuildLauncherProjectBootstrap(int argc, const char* const* argv,
                                                  LauncherProjectBootstrap& out, bool resourceProbe,
                                                  bool componentProbe, bool meshModelProbe) {
    if ((resourceProbe ? 1 : 0) + (componentProbe ? 1 : 0) + (meshModelProbe ? 1 : 0) > 1)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Bootstrap.Probe", "Probes are mutually exclusive.");
    try {
#if JETENGINE_ENABLE_AUTOMATION
        bool automation = false;
        bool capture = false;
        bool reset = false;
        AutomationFailureStage failure = AutomationFailureStage::None;
        for (int index = 1; index < argc; ++index) {
            const char* argument = argv[index];
            if (!argument) {
                continue;
            }
            if (std::strcmp(argument, "--automation") == 0) {
                automation = true;
            } else if (std::strcmp(argument, "--capture-triangle") == 0) {
                capture = true;
            } else if (std::strcmp(argument, "--fail-stage=initialize") == 0) {
                failure = AutomationFailureStage::Initialize;
            } else if (std::strcmp(argument, "--fail-stage=load-surface") == 0) {
                failure = AutomationFailureStage::LoadSurface;
            } else if (std::strcmp(argument, "--inject-device-reset") == 0) {
                reset = true;
            }
        }
#else
        (void)argc;
        (void)argv;
#endif
        Application::ApplicationLaunchDesc launch;
        launch.windowTitle = SelectedProjectTitle();
        launch.clientWidth = 1280;
        launch.clientHeight = 720;
        LauncherProjectBootstrap result;
        result.launch = launch;
        result.content = &SelectedProjectContent();
        auto factory = SelectedProjectBootApplicationFactory();
        if (!factory) {
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InitializationFailed, "Bootstrap.Create",
                "LevelStreaming project boot application factory is required.");
        }
        auto boot = SelectedProjectBootOptions();
        boot.resourceProbe = resourceProbe;
        boot.componentProbe = componentProbe;
        boot.meshModelProbe = meshModelProbe;
        auto created = CreateLauncherApplicationSource(factory, boot, result.applicationSource);
        if (!created) {
            return created;
        }
        result.gameFactory = nullptr;
        result.resourceProfileHash = SelectedResourceProfileHash();
#if JETENGINE_ENABLE_AUTOMATION
        result.automation = AutomationOptions{automation, capture, failure, reset};
#endif
        out = std::move(result);
        return Core::RuntimeResult::Success();
    } catch (...) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                            "Bootstrap.Create",
                                            "Checked bootstrap construction failed.");
    }
}

} // namespace JetEngine::Launcher::Private
