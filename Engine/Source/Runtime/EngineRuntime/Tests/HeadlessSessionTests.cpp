#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "World.h"
#include "HeadlessHost.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"

#include <memory>
#include <string>
#include <vector>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace

namespace {

using namespace JetEngine;

struct SessionObservation final {
    std::vector<std::string> events;
};

SessionObservation* gObservation = nullptr;

class ScriptedGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        gObservation->events.emplace_back("OnInit");
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Alpha";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc& desc, JetEngine::Asset::AssetAccess) override {
        gObservation->events.emplace_back("OnWorldOpening:" + desc.name);
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
        gObservation->events.emplace_back("OnWorldClosing");
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        gObservation->events.emplace_back("OnTick");
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
        gObservation->events.emplace_back("OnShutdown");
    
        return {};
    }
};

EngineRuntime::GameInstancePtr CreateScriptedGameInstance() {
    return std::make_unique<ScriptedGameInstance>();
}

RenderBackend::RenderSurfaceDesc Surface(std::uint32_t width, std::uint32_t height,
                                         std::uint64_t generation) {
    return {width, height, RenderBackend::SurfaceFormat::Unknown, 0, generation};
}

} // namespace

JET_TEST("HeadlessHost drives a full session: startup world, surface gap, second world, shutdown") {
    SessionObservation observation;
    gObservation = &observation;
    Tests::HeadlessHost host(&CreateScriptedGameInstance, 1);

    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(host.Runtime().CurrentWorld() != nullptr);
    const auto firstWorldId = host.Runtime().CurrentWorld()->Id();

    JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(640, 480, 1)));
    JET_CHECK(host.Tick(1.0 / 60.0));
    JET_CHECK(host.RenderFrame());

    // Lose the surface; gameplay keeps updating across the gap with no GPU.
    JET_CHECK(host.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(host.Runtime().Surface() == EngineRuntime::SurfaceState::None);
    for (int index = 0; index < 3; ++index) {
        JET_CHECK(host.Tick(1.0 / 60.0));
        JET_CHECK(host.RenderFrame()); // no-error skip
    }
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Running);

    // Restore the surface.
    JET_CHECK(host.LoadRenderSurface(Application::ReloadReason::Resize, Surface(640, 480, 2)));
    JET_CHECK(host.Tick(1.0 / 60.0));
    JET_CHECK(host.RenderFrame());
    JET_CHECK(host.Runtime().CurrentWorld()->Id() == firstWorldId);

    // Open a second world.
    World::WorldDesc second;
    second.name = "Beta";
    JET_CHECK(host.RequestOpenWorld(second));
    JET_CHECK(host.Tick(1.0 / 60.0));
    JET_CHECK(host.Runtime().CurrentWorld() != nullptr);
    JET_CHECK(host.Runtime().CurrentWorld()->Id() != firstWorldId);

    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);

    JET_CHECK(observation.events.front() == "OnInit");
    JET_CHECK(observation.events.back() == "OnShutdown");
    JET_CHECK(observation.events[1] == "OnWorldOpening:Alpha");
    bool sawSecondWorldOpening = false;
    for (const auto& event : observation.events) {
        if (event == "OnWorldOpening:Beta") {
            sawSecondWorldOpening = true;
        }
    }
    JET_CHECK(sawSecondWorldOpening);

    gObservation = nullptr;
}

JET_TEST("A scripted session produces the same outcome whether driven through HeadlessHost "
         "or directly against EngineRuntime with an equivalent graphics device") {
    // This is the parity claim User Story 3 exists to prove: EngineRuntime's
    // observable behavior does not depend on which host drives it. A literal
    // comparison against the production foundation host (JetEngineApp.cpp)
    // is not automatable here (it requires a real window/GPU); this compares
    // the two public entry points this repository can drive without one.
    auto runScript = [](auto&& initialize, auto&& load, auto&& tick, auto&& render, auto&& unload) {
        JET_CHECK(initialize(Application::ApplicationLaunchDesc{}));
        JET_CHECK(load(Application::ReloadReason::InitialLoad, Surface(320, 240, 1)));
        JET_CHECK(tick(1.0 / 30.0));
        JET_CHECK(render());
        JET_CHECK(unload(Application::ReloadReason::Resize));
        JET_CHECK(tick(1.0 / 30.0));
        JET_CHECK(load(Application::ReloadReason::Resize, Surface(320, 240, 2)));
        JET_CHECK(tick(1.0 / 30.0));
        JET_CHECK(render());
    };

    SessionObservation viaHeadlessHost;
    gObservation = &viaHeadlessHost;
    {
        Tests::HeadlessHost host(&CreateScriptedGameInstance, 5);
        runScript(
            [&](const auto& launch) { return host.Initialize(launch); },
            [&](auto reason, auto surface) { return host.LoadRenderSurface(reason, surface); },
            [&](double delta) { return host.Tick(delta); }, [&]() { return host.RenderFrame(); },
            [&](auto reason) { return host.UnloadRenderSurface(reason); });
        JET_CHECK(host.Shutdown());
    }

    SessionObservation viaDirectRuntime;
    gObservation = &viaDirectRuntime;
    {
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateScriptedGameInstance, 5));
        runScript(
            [&](const auto& launch) { return runtime.Initialize(launch); },
            [&](auto reason, auto surface) { return runtime.LoadRenderSurface(reason, surface); },
            [&](double delta) { return runtime.Tick(delta, Application::InputSnapshot{}); },
            [&]() { return runtime.RenderFrame(); },
            [&](auto reason) { return runtime.UnloadRenderSurface(reason); });
        JET_CHECK(runtime.FinalizeShutdown());
    }

    JET_CHECK(viaHeadlessHost.events == viaDirectRuntime.events);
    gObservation = nullptr;
}
