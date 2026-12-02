#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "RuntimeDiagnostic.h"
#include "NullRenderBackend.h"
#include "InputSnapshot.h"
#include "World.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

struct LifecycleObservation final {
    std::vector<std::string> events;
    EngineRuntime::RuntimeSessionGeneration sessionGeneration = 0;
    World::WorldId worldId{0};
    std::uint64_t inputSequence = 0;
};

LifecycleObservation* gObservation = nullptr;

std::size_t EventIndex(const LifecycleObservation& observation, const char* event) {
    const auto iterator = std::find(observation.events.begin(), observation.events.end(), event);
    return iterator == observation.events.end()
               ? observation.events.size()
               : static_cast<std::size_t>(iterator - observation.events.begin());
}

std::size_t EventCount(const LifecycleObservation& observation, const char* event) {
    return static_cast<std::size_t>(
        std::count(observation.events.begin(), observation.events.end(), event));
}

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
std::size_t DiagnosticIndex(const Core::DiagnosticRecorder& diagnostics, const char* stage) {
    const auto& events = diagnostics.Events();
    const auto iterator = std::find_if(events.begin(), events.end(),
                                       [stage](const auto& event) { return event.stage == stage; });
    return iterator == events.end() ? events.size()
                                    : static_cast<std::size_t>(iterator - events.begin());
}
#endif

class ObserverGraphicsDevice final : public RenderBackend::IRenderBackend,
                                     public RenderBackend::IRenderDevice,
                                     public RenderBackend::ISceneSubmitter {
public:
    explicit ObserverGraphicsDevice(LifecycleObservation& observation) : observation_(observation) {
    }

    RenderBackend::IRenderDevice& Device() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return inner_.Resources();
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return inner_.Resources();
    }
    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return inner_.Uploads();
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return inner_.Uploads();
    }
    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return *this;
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return inner_.Diagnostics();
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return inner_.Diagnostics();
    }

    Core::RuntimeResult Initialize() override {
        observation_.events.emplace_back("Graphics.Initialize");
        return inner_.Initialize();
    }

    Core::RuntimeResult WaitIdle() override {
        observation_.events.emplace_back("Graphics.WaitIdle");
        return inner_.WaitIdle();
    }

    void Shutdown() noexcept override {
        observation_.events.emplace_back("Graphics.Shutdown");
        inner_.Shutdown();
    }

    std::uint64_t DeviceEpoch() const noexcept override {
        return inner_.DeviceEpoch();
    }
    RenderBackend::DeviceHealth Health() const noexcept override {
        return inner_.Health();
    }
    Core::RuntimeResult AttachNativeSurface(std::uintptr_t h) override {
        return inner_.AttachNativeSurface(h);
    }
    void DetachNativeSurface() noexcept override {
        inner_.DetachNativeSurface();
    }

    Core::RuntimeResult LoadRenderSurface(RenderBackend::RenderSurfaceDesc& surface) override {
        observation_.events.emplace_back("Graphics.SurfaceLoad");
        surfaceGeneration_ = surface.generation;
        return inner_.LoadRenderSurface(surface);
    }

    void UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept override {
        observation_.events.emplace_back("Graphics.SurfaceUnload");
        if (surfaceGeneration == surfaceGeneration_) {
            surfaceGeneration_ = 0;
        }
        inner_.UnloadRenderSurface(surfaceGeneration);
    }

    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderFrameView&,
                                            const RenderBackend::RenderDrawItem*, std::size_t,
                                            std::uint64_t& outSerial) override {
        observation_.events.emplace_back("Graphics.SubmitScene");
        outSerial = ++serial_;
        return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
    }

private:
    LifecycleObservation& observation_;
    Tests::NullRenderBackend inner_;
    std::uint64_t surfaceGeneration_ = 0;
    std::uint64_t serial_ = 0;
};

class LifecycleObserverInstance final : public EngineRuntime::IGameInstance {
public:
    explicit LifecycleObserverInstance() : observation_(*gObservation) {
    }

    ~LifecycleObserverInstance() override {
        observation_.events.emplace_back("Game.InstanceDestroyed");
    }

    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        observation_.events.emplace_back("Game.Init");
        observation_.sessionGeneration = context.sessionGeneration;
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Observed";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        observation_.events.emplace_back("World.Opening");
        observation_.worldId = world.Id();
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
        observation_.events.emplace_back("World.Closing");
    
        return {};
    }

    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        observation_.events.emplace_back("Game.Tick");
        observation_.inputSequence = context.input.sampleSequence;
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult OnShutdown() override {
        observation_.events.emplace_back("Game.Shutdown");
    
        return {};
    }

private:
    LifecycleObservation& observation_;
};

EngineRuntime::GameInstancePtr CreateLifecycleObserverInstance() {
    return std::make_unique<LifecycleObserverInstance>();
}

JET_TEST("Lifecycle observer records normal launch tick render close and full unload order") {
    LifecycleObservation observation;
    gObservation = &observation;
    ObserverGraphicsDevice graphics(observation);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateLifecycleObserverInstance, 17));

    Application::ApplicationLaunchDesc launch;
    JET_CHECK(runtime.Initialize(launch));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    JET_CHECK(runtime.CurrentWorld()->Phase() == World::WorldPhase::Playing);

    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 1280;
    surface.height = 720;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));

    Application::InputSnapshot input;
    input.sampleSequence = 9;
    JET_CHECK(runtime.Tick(1.0 / 60.0, input));
    JET_CHECK(runtime.CurrentWorld()->Phase() == World::WorldPhase::Playing);
    JET_CHECK(runtime.RenderFrame());

    // A close is a full shutdown: World/game stop, then surface teardown, then
    // durable services and the runtime session finalize.
    JET_CHECK(runtime.BeginShutdown());
    JET_CHECK(runtime.CurrentWorld() == nullptr);
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Shutdown));
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Terminated);

    JET_CHECK(observation.sessionGeneration == 17);
    JET_CHECK(observation.worldId.Value() != 0);
    JET_CHECK(observation.inputSequence == 9);

    // Rendering is engine-owned (Renderer::SceneRenderer) since 004's US6: the game
    // observes World and Tick events only, never surface/frame events --
    // those show up here only through the graphics device's own
    // instrumentation (Graphics.SurfaceLoad/AcquireFrame/SubmitFrame/
    // SurfaceUnload), not through any Game.* callback.
    const std::vector<const char*> requiredOrder = {
        "Graphics.Initialize",
        "Game.Init",
        "World.Opening",
        "Graphics.SurfaceLoad",
        "Game.Tick",
        "Graphics.SubmitScene",
        "Graphics.WaitIdle",
        "World.Closing",
        "Graphics.SurfaceUnload",
        "Game.Shutdown",
        "Game.InstanceDestroyed",
        "Graphics.Shutdown",
    };

    for (std::size_t index = 0; index < requiredOrder.size(); ++index) {
        JET_CHECK(EventCount(observation, requiredOrder[index]) == 1);
        if (index > 0) {
            JET_CHECK(EventIndex(observation, requiredOrder[index - 1]) <
                      EventIndex(observation, requiredOrder[index]));
        }
    }

    // This is the principal full-unload invariant: World end-play is complete
    // before the graphics presentation surface is released.
    JET_CHECK(EventIndex(observation, "World.Closing") <
              EventIndex(observation, "Graphics.SurfaceUnload"));

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    const auto& diagnostics = runtime.Diagnostics();
    for (const char* stage : {
             "Initialize.Begin",
             "Game.Init",
             "Game.Tick",
             "Extract",
             "Present",
             "BeginShutdown",
             "World.Closed",
             "GraphicsSurface.Unload",
             "FinalizeShutdown",
         }) {
        JET_CHECK(DiagnosticIndex(diagnostics, stage) < diagnostics.Events().size());
    }
    JET_CHECK(DiagnosticIndex(diagnostics, "Initialize.Begin") <
              DiagnosticIndex(diagnostics, "Game.Init"));
    JET_CHECK(DiagnosticIndex(diagnostics, "Game.Tick") < DiagnosticIndex(diagnostics, "Extract"));
    JET_CHECK(DiagnosticIndex(diagnostics, "Extract") < DiagnosticIndex(diagnostics, "Present"));
    JET_CHECK(DiagnosticIndex(diagnostics, "BeginShutdown") <
              DiagnosticIndex(diagnostics, "World.Closed"));
    JET_CHECK(DiagnosticIndex(diagnostics, "World.Closed") <
              DiagnosticIndex(diagnostics, "GraphicsSurface.Unload"));
    JET_CHECK(DiagnosticIndex(diagnostics, "GraphicsSurface.Unload") <
              DiagnosticIndex(diagnostics, "FinalizeShutdown"));
#endif

    gObservation = nullptr;
}

} // namespace
