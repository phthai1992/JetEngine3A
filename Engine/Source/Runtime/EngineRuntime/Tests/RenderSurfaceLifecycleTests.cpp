#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "RuntimeDiagnostic.h"
#include "NullRenderBackend.h"
#include "EntityId.h"
#include "EntityTransform.h"
#include "FrameTime.h"
#include "GameContentStatus.h"
#include "InputSnapshot.h"
#include "MeshSections.h"
#include "NullRenderBackend.h"
#include "ReloadReason.h"
#include "ResidencyTestBackend.h"
#include "World.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <limits>
#include <string>
#include <thread>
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

struct GameObservation final {
    std::uint32_t factoryCalls = 0;
    std::uint32_t initCalls = 0;
    std::uint32_t shutdownCalls = 0;
    EngineRuntime::RuntimeSessionGeneration startedSession = 0;
    std::vector<std::uint64_t> tickIndices;
    std::vector<bool> tickPausedFlags;
    std::vector<double> tickDeltaSeconds;
    std::vector<double> tickRealDeltaSeconds;
};

GameObservation* gGameObservation = nullptr;
// Runtime verifies the unchanged native ownership seat. Actual managed
// component behavior is covered by the two project component suites.
class SurfaceNativeMember final : public ObjectRuntime::Object {
    JET_OBJECT_BODY(SurfaceNativeMember, ObjectRuntime::Object)
public:
    explicit SurfaceNativeMember(unsigned& destroyed) : destroyed_(destroyed) {
    }
    ~SurfaceNativeMember() override {
        ++destroyed_;
    }

private:
    unsigned& destroyed_;
};
JET_OBJECT_IMPL_NO_FACTORY(SurfaceNativeMember, ObjectRuntime::Object)

// The game no longer observes surface or render events at all (US6):
// rendering is engine-owned (Renderer::SceneRenderer). Surface-level behavior below
// is asserted through ObservedGraphics' own counters instead.
class ObservedGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        ++gGameObservation->initCalls;
        gGameObservation->startedSession = context.sessionGeneration;
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Observed";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
    
        return {};
    }

    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        gGameObservation->tickIndices.push_back(context.time.tickIndex);
        gGameObservation->tickPausedFlags.push_back(context.time.paused);
        gGameObservation->tickDeltaSeconds.push_back(context.time.deltaSeconds);
        gGameObservation->tickRealDeltaSeconds.push_back(context.time.realDeltaSeconds);
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult OnShutdown() override {
        ++gGameObservation->shutdownCalls;
    
        return {};
    }
};

EngineRuntime::GameInstancePtr CreateObservedGame() {
    ++gGameObservation->factoryCalls;
    return std::make_unique<ObservedGame>();
}

class ObservedGraphics final : public RenderBackend::IRenderBackend,
                               public RenderBackend::IRenderDevice,
                               public RenderBackend::ISceneSubmitter {
public:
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
        return inner_.Initialize();
    }
    Core::RuntimeResult WaitIdle() override {
        ++waitIdleCalls;
        teardownLog.push_back("WaitIdle");
        if (failWait) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,
                                                "WaitIdle", "Injected wait failure");
        }
        inFlight = false;
        return inner_.WaitIdle();
    }
    void Shutdown() noexcept override {
        teardownLog.push_back("DeviceShutdown");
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
        ++surfaceLoadCalls;
        surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        activeSurfaceGeneration = surface.generation;
        return inner_.LoadRenderSurface(surface);
    }

    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        ++surfaceUnloadCalls;
        unloadedGenerations.push_back(generation);
        activeSurfaceGeneration = 0;
        inner_.UnloadRenderSurface(generation);
    }

    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderFrameView& view,
                                            const RenderBackend::RenderDrawItem*, std::size_t,
                                            std::uint64_t& outSerial) override {
        outSerial = 0;
        ++acquireCalls;
        if (acquireGenerationOverride != 0 && acquireGenerationOverride != view.surfaceGeneration) {
            ++discardCalls;
            return {RenderBackend::SubmitStatus::Failed,
                    Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                 "ObservedGraphics.SubmitScene",
                                                 "Surface generation mismatch.")};
        }
        ++submitCalls;
        inFlight = true;
        outSerial = submitCalls;
        return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
    }

    bool failWait = false;
    bool inFlight = false;
    bool releasedInFlight = false;
    std::uint64_t activeSurfaceGeneration = 0;
    std::uint64_t acquireGenerationOverride = 0;
    std::uint32_t waitIdleCalls = 0;
    std::uint32_t surfaceLoadCalls = 0;
    std::uint32_t surfaceUnloadCalls = 0;
    std::uint32_t acquireCalls = 0;
    std::uint32_t submitCalls = 0;
    std::uint32_t discardCalls = 0;
    std::uint32_t createdBuffers = 0;
    std::uint32_t createdPipelines = 0;
    bool everyPipelineOptedIntoDepth = true;
    bool everyFrameCarriedDepth = true;
    std::vector<std::uint64_t> unloadedGenerations;
    std::vector<std::string> teardownLog;

private:
    Tests::NullRenderBackend inner_;
};

RenderBackend::RenderSurfaceDesc Surface(std::uint32_t width, std::uint32_t height,
                                         std::uint64_t generation) {
    return {width, height, RenderBackend::SurfaceFormat::Unknown, 0, generation};
}

JET_TEST("Submitted pipelines remain alive until resize wait confirms completion") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 101));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(640, 480, 1)));
    JET_CHECK(runtime.Tick(0.01, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(!graphics.releasedInFlight);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Failed resize and shutdown waits retain resources for a successful retry") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 102));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(640, 480, 1)));
    JET_CHECK(runtime.Tick(0.01, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    graphics.failWait = true;
    JET_CHECK(!runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);
    JET_CHECK(graphics.surfaceUnloadCalls == 0);
    JET_CHECK(!graphics.releasedInFlight);
    JET_CHECK(!runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() != EngineRuntime::SessionState::Terminated);
    JET_CHECK(graphics.teardownLog.back() == "WaitIdle");
    graphics.failWait = false;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(!graphics.releasedInFlight);
    JET_CHECK(graphics.teardownLog.back() == "DeviceShutdown");
}

JET_TEST("Non-finite dilation and scaled overflow preserve committed frame state") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 103));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    Application::InputSnapshot input{};
    input.sampleSequence = 7;
    JET_CHECK(runtime.Tick(0.25, input));
    for (const double invalid :
         {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
          -std::numeric_limits<double>::infinity()}) {
        const auto result = runtime.SetTimeDilation(invalid);
        JET_CHECK(!result);
        JET_CHECK(result.Code() == Core::RuntimeResultCode::InvalidArgument);
        JET_CHECK(runtime.Tick(0.25, input));
        JET_CHECK(game.tickDeltaSeconds.back() == 0.25);
    }
    JET_CHECK(runtime.SetTimeDilation(2.0));
    const double before = runtime.CurrentWorld()->TimeSeconds();
    const auto calls = game.tickIndices.size();
    const auto worldId = runtime.GameWorldId();
    World::WorldDesc replacement;
    replacement.name = "PendingNumericTransition";
    JET_CHECK(runtime.RequestOpenWorld(replacement));
    input.sampleSequence = 8;
    JET_CHECK(!runtime.Tick(std::numeric_limits<double>::max(), input));
    JET_CHECK(runtime.CurrentInput().sampleSequence == 7);
    JET_CHECK(game.tickIndices.size() == calls);
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == before);
    JET_CHECK(runtime.GameWorldId() == worldId);
    JET_CHECK(!runtime.Tick(std::numeric_limits<double>::infinity(), input));
    JET_CHECK(!runtime.Tick(-1.0, input));
    JET_CHECK(runtime.CurrentInput().sampleSequence == 7);
    JET_CHECK(runtime.GameWorldId() == worldId);
    runtime.SetPaused(true);
    JET_CHECK(!runtime.Tick(std::numeric_limits<double>::quiet_NaN(), input));
    JET_CHECK(runtime.CurrentInput().sampleSequence == 7);
    JET_CHECK(runtime.Tick(std::numeric_limits<double>::max(), input));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.0);
    runtime.SetPaused(false);
    JET_CHECK(runtime.SetTimeDilation(-2.0));
    JET_CHECK(runtime.Tick(1.0, input));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.0);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Resize reload preserves the runtime session and game instance") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 47));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(game.startedSession == 47);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    // The session keeps running -- a World is still playing -- even though no
    // surface exists. This is the core behavior this feature exists to add.
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(graphics.surfaceUnloadCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(1024, 640, 2)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(graphics.surfaceLoadCalls == 2);
    JET_CHECK(graphics.unloadedGenerations == std::vector<std::uint64_t>({1}));

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A zero-sized surface suppresses frame acquisition until restore") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 51));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(0, 0, 2)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(graphics.surfaceLoadCalls == 1);

    // Gameplay keeps advancing even with no surface -- User Story 2.
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(1280, 720, 2)));
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 2);
    JET_CHECK(graphics.submitCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Surface recreation preserves the runtime session and World identity") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 61));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    const std::uint64_t worldId = runtime.GameWorldId();
    JET_CHECK(worldId != 0);
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);
    JET_CHECK(runtime.SessionGeneration() == 61);
    JET_CHECK(runtime.GameWorldId() == worldId);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(graphics.surfaceUnloadCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::SurfaceRecreated,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);
    JET_CHECK(runtime.SessionGeneration() == 61);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(runtime.GameWorldId() == worldId);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(graphics.surfaceLoadCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Terminated);
    JET_CHECK(game.shutdownCalls == 1);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(game.shutdownCalls == 1);
}

JET_TEST(
    "The update counter advances during a surface gap while the presented-frame counter does not") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 71));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);

    // Three updates across the surface gap: gameplay accepts and advances
    // every one of them, and rendering is a no-error skip every time.
    for (int index = 0; index < 3; ++index) {
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());
    }
    JET_CHECK(game.tickIndices.size() == 4);
    for (std::size_t index = 0; index < game.tickIndices.size(); ++index) {
        JET_CHECK(game.tickIndices[index] == index);
    }
    // The presented-frame counter never moved during the gap: no further
    // acquire/submit calls beyond the one frame rendered before the gap.
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(1280, 720, 2)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(game.tickIndices.size() == 5);
    JET_CHECK(game.tickIndices.back() == 4);
    JET_CHECK(graphics.acquireCalls == 2);
    JET_CHECK(graphics.submitCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("World identity, generation, and accumulated time survive a surface loss and restore") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 72));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    unsigned destroyed = 0;
    const auto owner = runtime.Objects().Create<SurfaceNativeMember>(destroyed);
    const auto member = runtime.Objects().Create<SurfaceNativeMember>(destroyed);
    JET_CHECK(owner.IsValid() && member.IsValid());
    const std::uint64_t worldId = runtime.CurrentWorld()->Id().Value();
    const World::WorldGeneration worldGeneration = runtime.CurrentWorld()->Generation();
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));

    JET_CHECK(runtime.Tick(0.5, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.5);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    // World time keeps accumulating across the gap -- it does not reset for a
    // surface change, only for a new World's begin-play.
    JET_CHECK(runtime.Tick(0.25, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.75);
    JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGeneration);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(1280, 720, 2)));
    JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGeneration);
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.75);
    JET_CHECK(runtime.SessionGeneration() == 72);
    JET_CHECK(runtime.Objects().Resolve(owner) && runtime.Objects().Resolve(member) &&
              destroyed == 0);

    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(destroyed == 2 && !runtime.Objects().Resolve(owner) &&
              !runtime.Objects().Resolve(member));
}

JET_TEST("Pause zeroes the scaled delta and dilation scales only the scaled delta") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 73));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    JET_CHECK(runtime.Tick(0.1, Application::InputSnapshot{}));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.1);
    JET_CHECK(game.tickRealDeltaSeconds.back() == 0.1);
    JET_CHECK(!game.tickPausedFlags.back());

    runtime.SetPaused(true);
    JET_CHECK(runtime.Tick(0.1, Application::InputSnapshot{}));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.0);
    // realDeltaSeconds is never affected by pause.
    JET_CHECK(game.tickRealDeltaSeconds.back() == 0.1);
    JET_CHECK(game.tickPausedFlags.back());
    // World time does not advance while paused (deltaSeconds is zero).
    const double worldTimeWhilePaused = runtime.CurrentWorld()->TimeSeconds();

    runtime.SetPaused(false);
    JET_CHECK(runtime.SetTimeDilation(2.0));
    JET_CHECK(runtime.Tick(0.1, Application::InputSnapshot{}));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.2);
    // realDeltaSeconds is never affected by dilation either.
    JET_CHECK(game.tickRealDeltaSeconds.back() == 0.1);
    JET_CHECK(!game.tickPausedFlags.back());
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == worldTimeWhilePaused + 0.2);

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// US4: a presentation-surface replacement is a presentation event, never a
// gameplay event. Driven by the null graphics device above -- no GPU, no
// window -- which makes this the primary, continuously-run proof behind
// SC-003; the Windows and Android integration scripts extend it to real
// surfaces.
// ---------------------------------------------------------------------------

// Bit-identical, not epsilon-equal: "unchanged across the reload" must mean
// the stored values were never touched, not that they were recomputed to
// something close.
bool MatricesAreBitIdentical(const Math::Mat4& lhs, const Math::Mat4& rhs) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (lhs.Elem(column, row) != rhs.Elem(column, row)) {
                return false;
            }
        }
    }
    return true;
}

bool TransformsAreBitIdentical(const Math::Transform& lhs, const Math::Transform& rhs) {
    return lhs.translation.x == rhs.translation.x && lhs.translation.y == rhs.translation.y &&
           lhs.translation.z == rhs.translation.z && lhs.rotation.x == rhs.rotation.x &&
           lhs.rotation.y == rhs.rotation.y && lhs.rotation.z == rhs.rotation.z &&
           lhs.rotation.w == rhs.rotation.w && lhs.scale.x == rhs.scale.x &&
           lhs.scale.y == rhs.scale.y && lhs.scale.z == rhs.scale.z;
}

JET_TEST("Entity identities, liveness, and transforms survive a surface replacement") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 74));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    const std::uint64_t worldId = runtime.CurrentWorld()->Id().Value();
    const World::WorldGeneration worldGeneration = runtime.CurrentWorld()->Generation();

    // A parent with a non-identity TRS and a child under it, so the surviving
    // state covers a composed world placement, not just a stored one.
    const World::EntityId parent = runtime.CurrentWorld()->CreateEntity();
    const World::EntityId child = runtime.CurrentWorld()->CreateEntity();
    JET_CHECK(parent.IsValid());
    JET_CHECK(child.IsValid());

    Math::Transform parentLocal = Math::Transform::Identity();
    parentLocal.translation = Math::Vec3(3.0f, -4.0f, 5.0f);
    parentLocal.rotation = Math::Quaternion::RotationZ(0.375f);
    parentLocal.scale = Math::Vec3(2.0f, 3.0f, 0.5f);

    Math::Transform childLocal = Math::Transform::Identity();
    childLocal.translation = Math::Vec3(1.0f, 2.0f, -1.0f);

    JET_CHECK(runtime.CurrentWorld()->SetLocalTransform(parent, parentLocal));
    JET_CHECK(runtime.CurrentWorld()->SetLocalTransform(child, childLocal));
    JET_CHECK(runtime.CurrentWorld()->SetParent(child, parent));
    runtime.CurrentWorld()->UpdateTransforms();

    Math::Mat4 parentWorldBefore = Math::Mat4::Identity();
    Math::Mat4 childWorldBefore = Math::Mat4::Identity();
    JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(parent, parentWorldBefore));
    JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(child, childWorldBefore));

    // Everything below re-reads through the same identities: if a surface
    // event disturbed storage, the identity itself would stop resolving.
    const auto CheckSurvived = [&]() {
        JET_CHECK(runtime.CurrentWorld() != nullptr);
        JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
        JET_CHECK(runtime.CurrentWorld()->Generation() == worldGeneration);
        JET_CHECK(runtime.GameWorldId() == worldId);

        JET_CHECK(runtime.CurrentWorld()->IsAlive(parent));
        JET_CHECK(runtime.CurrentWorld()->IsAlive(child));
        JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 2);

        World::EntityId observedParent{};
        JET_CHECK(runtime.CurrentWorld()->GetParent(child, observedParent));
        JET_CHECK(observedParent == parent);

        Math::Transform observedParentLocal = Math::Transform::Identity();
        Math::Transform observedChildLocal = Math::Transform::Identity();
        JET_CHECK(runtime.CurrentWorld()->GetLocalTransform(parent, observedParentLocal));
        JET_CHECK(runtime.CurrentWorld()->GetLocalTransform(child, observedChildLocal));
        JET_CHECK(TransformsAreBitIdentical(observedParentLocal, parentLocal));
        JET_CHECK(TransformsAreBitIdentical(observedChildLocal, childLocal));

        Math::Mat4 observedParentWorld = Math::Mat4::Identity();
        Math::Mat4 observedChildWorld = Math::Mat4::Identity();
        JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(parent, observedParentWorld));
        JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(child, observedChildWorld));
        JET_CHECK(MatricesAreBitIdentical(observedParentWorld, parentWorldBefore));
        JET_CHECK(MatricesAreBitIdentical(observedChildWorld, childWorldBefore));
    };

    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    CheckSurvived();

    // The surface goes away -- an Android-style teardown.
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated));
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);
    CheckSurvived();

    // Gameplay keeps updating through the gap without a surface.
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    CheckSurvived();

    // The surface comes back as a new generation.
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::SurfaceRecreated,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    CheckSurvived();

    // The session never restarted: the replacement was never a gameplay event.
    JET_CHECK(runtime.SessionGeneration() == 74);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);

    // Final shutdown still destroys the World, and its entities with it.
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.CurrentWorld() == nullptr);
    JET_CHECK(runtime.GameWorldId() == 0);
    JET_CHECK(game.shutdownCalls == 1);
}

JET_TEST("A destruction requested during a surface gap still applies at the release safe point") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 75));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));

    const World::EntityId doomed = runtime.CurrentWorld()->CreateEntity();
    const World::EntityId survivor = runtime.CurrentWorld()->CreateEntity();

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated));

    // The release safe point is driven by Tick, not by rendering, so it keeps
    // working with no surface at all.
    JET_CHECK(runtime.CurrentWorld()->DestroyEntity(doomed));
    JET_CHECK(runtime.CurrentWorld()->IsAlive(doomed));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(!runtime.CurrentWorld()->IsAlive(doomed));
    JET_CHECK(runtime.CurrentWorld()->IsAlive(survivor));

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::SurfaceRecreated,
                                        Surface(1280, 720, 2)));
    JET_CHECK(!runtime.CurrentWorld()->IsAlive(doomed));
    JET_CHECK(runtime.CurrentWorld()->IsAlive(survivor));
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 1);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Unbound headless scenes do not allocate built-in geometry before device shutdown") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 76));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.FinalizeShutdown());

    // The renderer created two buffers (vertex, scene constants) and one
    // pipeline; every destruction must precede the device's own shutdown, or
    // handles would be released against a dead device.
    std::size_t destroyedBuffers = 0;
    std::size_t destroyedPipelines = 0;
    bool sawDeviceShutdown = false;
    for (const std::string& event : graphics.teardownLog) {
        if (event == "DeviceShutdown") {
            sawDeviceShutdown = true;
        }
        if (event == "DestroyBuffer") {
            JET_CHECK(!sawDeviceShutdown);
            ++destroyedBuffers;
        }
        if (event == "DestroyPipeline") {
            JET_CHECK(!sawDeviceShutdown);
            ++destroyedPipelines;
        }
    }
    JET_CHECK(sawDeviceShutdown);
    JET_CHECK(destroyedBuffers == 0);
    JET_CHECK(destroyedPipelines == 0);
}

// US4: the depth-opted pipeline is a per-generation resource like every other,
// and depth changes nothing about the lifecycle it already followed.
JET_TEST("Depth surfaces recreate without synthesizing a pipeline for missing material content") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 78));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    for (std::uint64_t generation = 1; generation <= 3; ++generation) {
        JET_CHECK(runtime.LoadRenderSurface(generation == 1 ? Application::ReloadReason::InitialLoad
                                                            : Application::ReloadReason::Resize,
                                            Surface(1280, 720, generation)));
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());
        if (generation < 3) {
            JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
        }
    }

    // One pipeline per generation, no more and no fewer: depth did not turn a
    // per-surface resource into an accumulating one.
    JET_CHECK(graphics.createdPipelines == 0);
    JET_CHECK(graphics.everyPipelineOptedIntoDepth);
    // And every frame those generations rendered actually carried a depth
    // target, so this is the depth-present path, not the colour-only one.
    JET_CHECK(graphics.everyFrameCarriedDepth);
    JET_CHECK(graphics.acquireCalls == 3);

    JET_CHECK(runtime.FinalizeShutdown());

    // The ordering the renderer has always kept, unchanged with depth present:
    // every renderer resource goes back to the device before the device shuts
    // down, and each generation's pipeline was destroyed along the way.
    std::size_t destroyedPipelines = 0;
    bool sawDeviceShutdown = false;
    for (const std::string& event : graphics.teardownLog) {
        if (event == "DeviceShutdown") {
            sawDeviceShutdown = true;
        }
        if (event == "DestroyPipeline" || event == "DestroyBuffer") {
            JET_CHECK(!sawDeviceShutdown);
        }
        if (event == "DestroyPipeline") {
            ++destroyedPipelines;
        }
    }
    JET_CHECK(sawDeviceShutdown);
    JET_CHECK(destroyedPipelines == graphics.createdPipelines);
}

JET_TEST("A surface replaced between Extract and Render abandons the frame safely") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateObservedGame, 77));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.submitCalls == 1);

    const std::uint64_t worldId = runtime.CurrentWorld()->Id().Value();

    // The frame lease reports a generation the renderer's resources do not
    // belong to -- what a surface replaced mid-frame looks like from the
    // Render phase. The frame must be discarded, never submitted.
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    graphics.acquireGenerationOverride = 99;
    JET_CHECK(!runtime.RenderFrame());
    graphics.acquireGenerationOverride = 0;
    JET_CHECK(graphics.discardCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);

    // Abandonment touched nothing: the world is intact, the session still
    // runs, and the very next frame renders normally.
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.submitCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

struct MeshSectionsFixtureCatalog final {
    std::array<std::string, 7> paths{};
    std::array<Asset::CookedFileDesc, 7> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};

    static bool Load(MeshSectionsFixtureCatalog& out) {
        const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = env ? env : "DerivedData/CookedFixtures";
        const char* targets[] = {"MeshSections/tex_a.jec",     "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",     "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",     "MeshSections/mat_unused.jec",
                                 "MeshSections/mesh_valid.jec"};
        std::size_t shaderCount = 0;
        std::ifstream idx(root + "/MeshSections/index.txt");
        if (!idx.good())
            return false;
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        unsigned matched = 0;
        while (idx >> p >> kind >> id >> k >> d >> sz) {
            for (std::size_t i = 0; i < 7; ++i) {
                if (p != targets[i])
                    continue;
                out.paths[i] = "Cooked/" + p;
                out.files[i].path = out.paths[i].c_str();
                if (!Asset::TryParseAssetId(id, out.files[i].payload.id) ||
                    !Asset::TryParseContentKey(k, out.files[i].payload.key) ||
                    !Asset::TryParseContentKey(d, out.files[i].payload.digest)) {
                    return false;
                }
                out.files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                out.files[i].payload.byteSize = sz;
                ++matched;
                if (kind == 3) {
                    std::ifstream f(root + "/" + p, std::ios::binary);
                    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view;
                    if (!Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                      out.files[i].payload, {}, view)) {
                        return false;
                    }
                    Asset::ContentKey sk{};
                    std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s) {
                        if (out.shaders[s].key == sk)
                            seen = true;
                    }
                    if (!seen && shaderCount < out.shaders.size()) {
                        auto& sh = out.shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
        }
        return matched == 7 && Asset::SetProjectCatalog(out.files.data(), 7, out.shaders.data(),
                                                        shaderCount, out.descriptor);
    }

    EngineRuntime::GameMeshSelectionRequest MakeRequest(Asset::AssetScope scope,
                                                        bool alternateMat = false) const {
        EngineRuntime::GameMeshSelectionRequest req{};
        req.scope = scope;
        req.mesh = files[6].payload.id;
        req.meshKey = files[6].payload.key;
        req.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
        req.slotCount = 5u;
        req.usedSlotMask = 0b00111u;
        req.materials[0] = alternateMat ? files[5].payload.id : files[3].payload.id;
        req.materials[1] = files[2].payload.id;
        req.materials[2] = files[4].payload.id;
        return req;
    }
};

struct MeshSelectionProbe final {
    const MeshSectionsFixtureCatalog* catalog = nullptr;
    bool reserveOnFirstOpen = true;
    EngineRuntime::RuntimeSessionGeneration session = 0;
    EngineRuntime::IGameMeshSelectionAccess* selections = nullptr;
    Asset::AssetAccess worldAssets{};
    Asset::AssetScope prevScope{};
    World::WorldId worldId{};
    World::WorldGeneration worldGen = 0;
    RenderCore::RenderSelectionId prevSel{};
    EngineRuntime::GameMeshSelectionTicket abandoned{};
    bool closingObserved = false;
    bool closingChecksOk = false;
    unsigned openCount = 0;
};

MeshSelectionProbe* gMeshSelectionProbe = nullptr;

class MeshSelectionGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        gMeshSelectionProbe->session = context.sessionGeneration;
        gMeshSelectionProbe->selections = context.meshSelections;
        if (!context.meshSelections) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Test.MeshSel", "Missing meshSelections.");
        }
        // Session asset scope is not a World/Level selection scope.
        RenderCore::RenderSelectionId badId{};
        EngineRuntime::GameMeshSelectionTicket badTk{};
        auto r = context.meshSelections->ReserveSelection(
            gMeshSelectionProbe->catalog->MakeRequest(context.assets.Scope()), badId, badTk);
        if (r) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Test.MeshSel",
                                                "Expected non-world scope rejection in OnInit.");
        }
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "MeshSelectionWorld1";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&,
                                       JetEngine::Asset::AssetAccess access) override {
        if (gMeshSelectionProbe->worldAssets.Scope().IsValid()) {
            gMeshSelectionProbe->prevScope = gMeshSelectionProbe->worldAssets.Scope();
        }
        gMeshSelectionProbe->worldAssets = access;

        ++gMeshSelectionProbe->openCount;
        gMeshSelectionProbe->worldId = world.Id();
        gMeshSelectionProbe->worldGen = world.Generation();
        if (gMeshSelectionProbe->openCount == 1u && gMeshSelectionProbe->reserveOnFirstOpen) {
            auto* sel = gMeshSelectionProbe->selections;
            const auto scope = gMeshSelectionProbe->worldAssets.Scope();
            RenderCore::RenderSelectionId idA{};
            EngineRuntime::GameMeshSelectionTicket tkA{};
            auto r =
                sel->ReserveSelection(gMeshSelectionProbe->catalog->MakeRequest(scope), idA, tkA);
            if (!r || !idA.IsValid() || !tkA.IsValid())
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                    "Test.MeshSel", "Reserve A failed.");
            if (!sel->CancelSelection(tkA))
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                    "Test.MeshSel", "Cancel A failed.");
            if (sel->CommitSelection(tkA).Code() != Core::RuntimeResultCode::NotFound)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                    "Test.MeshSel", "Stale ticket A committed.");
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess, EngineRuntime::WorldCloseReason) override {
        auto* p = gMeshSelectionProbe;
        if (!p || !p->selections || !p->worldAssets.Scope().IsValid())
            return {};
        if (p->openCount == 1u) {
            p->closingObserved = true;
            RenderCore::RenderSelectionId id{};
            EngineRuntime::GameMeshSelectionTicket tk{};
            EngineRuntime::GameVisualQuery q{};
            q.sessionGeneration = p->session;
            q.world = p->worldId;
            q.worldGeneration = p->worldGen;
            q.sceneScope = p->worldAssets.Scope();
            q.selection = p->prevSel;
            EngineRuntime::GameVisualObservation out{};
            p->closingChecksOk =
                p->selections
                        ->ReserveSelection(p->catalog->MakeRequest(p->worldAssets.Scope()), id, tk)
                        .Code() == Core::RuntimeResultCode::Cancelled &&
                p->selections->QuerySelection(q, out).Code() == Core::RuntimeResultCode::Cancelled;
        }
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }
};

std::unique_ptr<EngineRuntime::IGameInstance> CreateMeshSelectionGame() {
    return std::make_unique<MeshSelectionGame>();
}

JET_TEST("Runtime mesh selections reject NullRenderBackend as Unsupported") {
    MeshSectionsFixtureCatalog catalog;
    JET_CHECK(MeshSectionsFixtureCatalog::Load(catalog));
    MeshSelectionProbe probe;
    probe.catalog = &catalog;
    probe.reserveOnFirstOpen = false;
    gMeshSelectionProbe = &probe;
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMeshSelectionGame, 1701,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &catalog.descriptor));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(probe.selections != nullptr && probe.worldAssets.IsOpen());

    RenderCore::RenderSelectionId id{};
    EngineRuntime::GameMeshSelectionTicket tk{};
    const auto beforeSurface =
        probe.selections->ReserveSelection(catalog.MakeRequest(probe.worldAssets.Scope()), id, tk);
    JET_CHECK(!beforeSurface && beforeSurface.Code() == Core::RuntimeResultCode::Unsupported &&
              !id.IsValid() && !tk.IsValid());

    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(640, 480, 1)));
    const auto afterSurface = probe.selections->ReserveSelection(
        catalog.MakeRequest(probe.worldAssets.Scope(), true), id, tk);
    JET_CHECK(!afterSurface && afterSurface.Code() == Core::RuntimeResultCode::Unsupported);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Runtime mesh selections operate before surface load, across surface gaps, and validate scope and threads") {
    MeshSectionsFixtureCatalog catalog;
    JET_CHECK(MeshSectionsFixtureCatalog::Load(catalog));
    MeshSelectionProbe probe;
    probe.catalog = &catalog;
    gMeshSelectionProbe = &probe;
    Tests::CookedFixtureSource bytes;
    Tests::ResidencyTestBackend graphics;
    graphics.submitReady = true;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMeshSelectionGame, 1702,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &catalog.descriptor));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(probe.selections != nullptr && probe.worldAssets.IsOpen());

    const auto scope1 = probe.worldAssets.Scope();
    RenderCore::RenderSelectionId sel1{};
    EngineRuntime::GameMeshSelectionTicket tk1{};
    JET_CHECK(probe.selections->ReserveSelection(catalog.MakeRequest(scope1), sel1, tk1));
    JET_CHECK(probe.selections->CommitSelection(tk1));

    EngineRuntime::GameVisualQuery query{};
    query.sessionGeneration = probe.session;
    query.world = probe.worldId;
    query.worldGeneration = probe.worldGen;
    query.sceneScope = scope1;
    query.selection = sel1;

    // Admission-free QuerySelection before LoadRenderSurface.
    const auto statsBefore = runtime.AssetStats();
    EngineRuntime::GameVisualObservation obs{};
    JET_CHECK(probe.selections->QuerySelection(query, obs));
    JET_CHECK(obs.state == EngineRuntime::GameVisualState::Unavailable);
    JET_CHECK(obs.sceneScope.index == scope1.index &&
              obs.sceneScope.generation == scope1.generation);
    JET_CHECK(runtime.AssetStats().demands == statsBefore.demands &&
              runtime.AssetStats().requests == statsBefore.requests);

    // Invalid argument leaves output unchanged.
    auto badQuery = query;
    badQuery.world = World::WorldId{query.world.Value() + 1u};
    obs.frame = 777u;
    JET_CHECK(probe.selections->QuerySelection(badQuery, obs).Code() ==
              Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(obs.frame == 777u);

    // Owner-thread enforcement on selection entry points.
    Core::RuntimeResultCode threadQuery = Core::RuntimeResultCode::Success;
    Core::RuntimeResultCode threadReserve = Core::RuntimeResultCode::Success;
    std::thread offThread([&] {
        EngineRuntime::GameVisualObservation offObs{};
        RenderCore::RenderSelectionId offSel{};
        EngineRuntime::GameMeshSelectionTicket offTk{};
        threadQuery = probe.selections->QuerySelection(query, offObs).Code();
        threadReserve =
            probe.selections->ReserveSelection(catalog.MakeRequest(scope1, true), offSel, offTk)
                .Code();
    });
    offThread.join();
    JET_CHECK(threadQuery == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(threadReserve == Core::RuntimeResultCode::ThreadViolation);

    // Load surface -> QuerySelection remains admission-free and reflects admitted Loading prior to render.
    JET_CHECK(
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1280, 720, 1)));
    EngineRuntime::GameVisualObservation loadedObs{};
    JET_CHECK(probe.selections->QuerySelection(query, loadedObs));
    JET_CHECK(loadedObs.state == EngineRuntime::GameVisualState::Loading);
    JET_CHECK(runtime.AssetStats().demands == statsBefore.demands &&
              runtime.AssetStats().requests == statsBefore.requests);

    // Unload surface (resize gap) -> Reacquire, Commit, Reacquire+Cancel, Release still work cleanly.
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    EngineRuntime::GameMeshSelectionTicket reTk1{};
    JET_CHECK(probe.selections->ReacquireSelection(scope1, sel1, reTk1));
    JET_CHECK(probe.selections->CommitSelection(reTk1));
    EngineRuntime::GameMeshSelectionTicket reTk2{};
    JET_CHECK(probe.selections->ReacquireSelection(scope1, sel1, reTk2));
    JET_CHECK(probe.selections->CancelSelection(reTk2));
    JET_CHECK(probe.selections->ReleaseSelection(scope1, sel1));
    JET_CHECK(probe.selections->ReleaseSelection(scope1, sel1));
    JET_CHECK(probe.selections->ReleaseSelection(scope1, sel1).Code() ==
              Core::RuntimeResultCode::NotFound);

    // Reload surface, commit another selection and leave one ticket uncommitted across world replacement.
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(1280, 720, 2)));
    JET_CHECK(
        probe.selections->ReserveSelection(catalog.MakeRequest(scope1), probe.prevSel, reTk1));
    JET_CHECK(probe.selections->CommitSelection(reTk1));
    RenderCore::RenderSelectionId tempSel{};
    JET_CHECK(probe.selections->ReserveSelection(catalog.MakeRequest(scope1, true), tempSel,
                                                 probe.abandoned));

    JET_CHECK(runtime.RequestOpenWorld({"MeshSelectionWorld2"}));
    JET_CHECK(runtime.Tick(0.01, Application::InputSnapshot{}));
    JET_CHECK(probe.closingObserved && probe.closingChecksOk);
    JET_CHECK(probe.openCount == 2u);
    JET_CHECK(probe.selections->CommitSelection(probe.abandoned).Code() ==
              Core::RuntimeResultCode::Cancelled);
    JET_CHECK(probe.selections->CommitSelection(probe.abandoned).Code() ==
              Core::RuntimeResultCode::NotFound);
    JET_CHECK(probe.selections->QuerySelection(query, loadedObs).Code() ==
              Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(probe.selections->ReleaseSelection(probe.prevScope, probe.prevSel).Code() ==
              Core::RuntimeResultCode::Cancelled);

    // Reserve + commit inside new world, then verify clean teardown before DeviceShutdown.
    RenderCore::RenderSelectionId sel2{};
    EngineRuntime::GameMeshSelectionTicket tk2{};
    JET_CHECK(probe.selections->ReserveSelection(
        catalog.MakeRequest(probe.worldAssets.Scope(), true), sel2, tk2));
    JET_CHECK(probe.selections->CommitSelection(tk2));
    JET_CHECK(runtime.FinalizeShutdown());
}

} // namespace
