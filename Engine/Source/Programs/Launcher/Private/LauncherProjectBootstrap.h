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
    const Asset::ProjectContentDesc* content = nullptr;
    const char* resourceProfileHash = "";
    EngineRuntime::SourceResourceRequirements SourceResources() const noexcept {
        return applicationSource ? applicationSource->ResourceRequirements()
                                 : EngineRuntime::SourceResourceRequirements{};
    }
};

// Source-owned plan/config/boot bytes are deducted from the existing remainder,
// not added above the accepted profile. Failed admission preserves limits.
inline Core::RuntimeResult
ReserveSourceResources(EngineRuntime::SourceResourceRequirements requirements,
                       Asset::ProjectContentLimits& limits) {
    if (requirements.planBytes > 4ULL * 1024 * 1024)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Bootstrap.Resources",
                                            "Source plan reservation exceeds the accepted cap.");
    if (requirements.planBytes > limits.maxCpuBytes)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Bootstrap.Resources",
                                            "Source plan reservation does not fit.");
    limits.maxCpuBytes -= requirements.planBytes;
    return Core::RuntimeResult::Success();
}
using BootApplicationSourceFactory = Core::RuntimeResult (*)(
    const EngineRuntime::SourceBootOptions&, Core::Owned<EngineRuntime::IGameInstanceSource>&);
inline Core::RuntimeResult
CreateLauncherApplicationSource(BootApplicationSourceFactory factory,
                                const EngineRuntime::SourceBootOptions& boot,
                                Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if ((boot.resourceProbe ? 1 : 0) + (boot.componentProbe ? 1 : 0) +
            (boot.meshModelProbe ? 1 : 0) >
        1)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Bootstrap.Probe", "Probes are mutually exclusive.");
    if (!factory)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Bootstrap.Source", "Boot factory is absent.");
    if (boot.policy == EngineRuntime::WorldStartupPolicy::Deferred && !boot.HasValidRoot())
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidArgument, "Bootstrap.Root",
            "Deferred boot requires exactly one explicitly tagged content root.");
    Core::Owned<EngineRuntime::IGameInstanceSource> next;
    try {
        auto result = factory(boot, next);
        if (!result)
            return result;
        if (!next)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "Bootstrap.Source", "Boot factory returned null.");
        out = std::move(next);
        return Core::RuntimeResult::Success();
    } catch (...) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Bootstrap.Source", "Boot factory threw.");
    }
}
using ApplicationSourceFactory =
    Core::RuntimeResult (*)(Core::Owned<EngineRuntime::IGameInstanceSource>&);
// Checked creation leaves output unchanged on all failed/throwing/null paths.
[[nodiscard]] inline Core::RuntimeResult
CreateLauncherApplicationSource(ApplicationSourceFactory factory,
                                Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if (!factory)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Bootstrap.Source", "Application factory is absent.");
    Core::Owned<EngineRuntime::IGameInstanceSource> provisional;
    try {
        auto result = factory(provisional);
        if (!result)
            return result;
        if (!provisional)
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InitializationFailed, "Bootstrap.Source",
                "Application factory returned success without a source.");
    } catch (...) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                            "Bootstrap.Source", "Application factory threw.");
    }
    out = std::move(provisional);
    return Core::RuntimeResult::Success();
}
[[nodiscard]] Core::RuntimeResult BuildLauncherProjectBootstrap(int argc, const char* const* argv,
                                                                LauncherProjectBootstrap& out,
                                                                bool resourceProbe = false,
                                                                bool componentProbe = false,
                                                                bool meshModelProbe = false);

} // namespace JetEngine::Launcher::Private
