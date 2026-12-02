#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "InputSnapshot.h"
#include "RuntimeDiagnostic.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "LifecycleTransitionTable.h"

#include <algorithm>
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

std::vector<std::string>* gOrder = nullptr;

struct FakeGameConfig final {
    bool failOnInit = false;
    bool failOnTick = false;
    Core::RuntimeResultSeverity tickFailureSeverity = Core::RuntimeResultSeverity::Fatal;
};

FakeGameConfig* gFakeGameConfig = nullptr;

class FakeGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        if (gOrder) {
            gOrder->push_back("Game.Init");
        }
        if (gFakeGameConfig && gFakeGameConfig->failOnInit) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Init",
                                                "Configured to fail.");
        }
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Startup";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        if (gOrder) {
            gOrder->push_back("World.Opening");
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
        if (gOrder) {
            gOrder->push_back("World.Closing");
        }
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        if (gFakeGameConfig && gFakeGameConfig->failOnTick) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Tick",
                                                "Configured to fail.",
                                                gFakeGameConfig->tickFailureSeverity);
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
        if (gOrder) {
            gOrder->push_back("Game.Shutdown");
        }
    
        return {};
    }
};

EngineRuntime::GameInstancePtr CreateFakeGame() {
    return std::make_unique<FakeGame>();
}

class FakeGraphics final : public RenderBackend::IRenderBackend,
                           public RenderBackend::IRenderDevice {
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
        return inner_.Submitter();
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return inner_.Submitter();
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
        if (gOrder) {
            gOrder->push_back("Graphics.WaitIdle");
        }
        return inner_.WaitIdle();
    }
    void Shutdown() noexcept override {
        ++shutdownCalls;
        if (gOrder) {
            gOrder->push_back("Graphics.Shutdown");
        }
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
        if (failOnLoadSurface) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::SurfaceUnavailable,
                                                "Graphics.LoadRenderSurface",
                                                "Configured to fail.");
        }
        return inner_.LoadRenderSurface(surface);
    }
    void UnloadRenderSurface(std::uint64_t gen) noexcept override {
        if (gOrder) {
            gOrder->push_back("Graphics.SurfaceUnload");
        }
        inner_.UnloadRenderSurface(gen);
    }

    std::uint32_t shutdownCalls = 0;
    bool failOnLoadSurface = false;

private:
    Tests::NullRenderBackend inner_;
};

RenderBackend::RenderSurfaceDesc Surface(std::uint64_t generation = 1) {
    return {1280, 720, RenderBackend::SurfaceFormat::Unknown, 0, generation};
}

// Hand-authored oracle mirroring data-model.md's transition table exactly, so
// the exhaustive test below catches any drift between the table's
// implementation and its documented specification.
bool ExpectedAllowed(EngineRuntime::LifecycleOperation operation,
                     EngineRuntime::SessionState session, EngineRuntime::SurfaceState surface) {
    using EngineRuntime::LifecycleOperation;
    using EngineRuntime::SessionState;
    using EngineRuntime::SurfaceState;
    switch (operation) {
    case LifecycleOperation::Initialize:
        return session == SessionState::Constructed;
    case LifecycleOperation::RequestOpenWorld:
        return session == SessionState::Initialized || session == SessionState::Running;
    case LifecycleOperation::LoadRenderSurface:
        return (session == SessionState::Initialized || session == SessionState::Running) &&
               (surface == SurfaceState::None || surface == SurfaceState::Bound);
    case LifecycleOperation::Tick:
        return session == SessionState::Running;
    case LifecycleOperation::RenderFrame:
        return session == SessionState::Running && surface == SurfaceState::Loaded;
    case LifecycleOperation::UnloadRenderSurface:
        return session != SessionState::Terminated && surface == SurfaceState::Loaded;
    case LifecycleOperation::BeginShutdown:
        return session != SessionState::Terminated;
    case LifecycleOperation::FinalizeShutdown:
        return true;
    }
    return false;
}

JET_TEST("EngineRuntime accepts the basic initialize run shutdown path") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 7));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Constructed);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.CanTick());
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface()));
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);
    JET_CHECK(runtime.CanRender());
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Terminated);
}

JET_TEST("EngineRuntime rejects a surface load before initialization") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 1));
    const auto result =
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface());
    JET_CHECK(!result);
    JET_CHECK(result.Code() == Core::RuntimeResultCode::InvalidTransition);
}

JET_TEST("EngineRuntime finalization is idempotent") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 2));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(graphics.shutdownCalls == 1);
}

JET_TEST("EngineRuntime stops the game before releasing the surface on full shutdown") {
    std::vector<std::string> order;
    gOrder = &order;
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 11));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface()));
    JET_CHECK(runtime.BeginShutdown());
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Shutdown));
    JET_CHECK(runtime.FinalizeShutdown());
    const auto worldClosing = std::find(order.begin(), order.end(), "World.Closing");
    const auto surfaceUnload = std::find(order.begin(), order.end(), "Graphics.SurfaceUnload");
    JET_CHECK(worldClosing != order.end());
    JET_CHECK(surfaceUnload != order.end());
    JET_CHECK(worldClosing < surfaceUnload);
    gOrder = nullptr;
}

JET_TEST("The lifecycle transition table matches the documented allow-list exhaustively") {
    constexpr EngineRuntime::SessionState sessions[] = {
        EngineRuntime::SessionState::Constructed, EngineRuntime::SessionState::Initialized,
        EngineRuntime::SessionState::Running,     EngineRuntime::SessionState::ShuttingDown,
        EngineRuntime::SessionState::Terminated,
    };
    constexpr EngineRuntime::SurfaceState surfaces[] = {
        EngineRuntime::SurfaceState::None,
        EngineRuntime::SurfaceState::Bound,
        EngineRuntime::SurfaceState::Loaded,
    };
    constexpr EngineRuntime::LifecycleOperation operations[] = {
        EngineRuntime::LifecycleOperation::Initialize,
        EngineRuntime::LifecycleOperation::RequestOpenWorld,
        EngineRuntime::LifecycleOperation::LoadRenderSurface,
        EngineRuntime::LifecycleOperation::Tick,
        EngineRuntime::LifecycleOperation::RenderFrame,
        EngineRuntime::LifecycleOperation::UnloadRenderSurface,
        EngineRuntime::LifecycleOperation::BeginShutdown,
        EngineRuntime::LifecycleOperation::FinalizeShutdown,
    };
    for (auto operation : operations) {
        for (auto session : sessions) {
            for (auto surface : surfaces) {
                const bool expected = ExpectedAllowed(operation, session, surface);
                const bool actual = EngineRuntime::IsTransitionAllowed(operation, session, surface);
                JET_CHECK(actual == expected);
            }
        }
    }
}

JET_TEST(
    "Operations attempted before Initialize return InvalidTransition and mutate nothing observable") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 99));
    const auto sessionBefore = runtime.Session();
    const auto surfaceBefore = runtime.Surface();
    const auto surfaceGenerationBefore = runtime.SurfaceGeneration();

    auto tickResult = runtime.Tick(1.0 / 60.0, Application::InputSnapshot{});
    JET_CHECK(!tickResult);
    JET_CHECK(tickResult.Code() == Core::RuntimeResultCode::InvalidTransition);

    World::WorldDesc desc;
    desc.name = "TooEarly";
    auto requestResult = runtime.RequestOpenWorld(desc);
    JET_CHECK(!requestResult);
    JET_CHECK(requestResult.Code() == Core::RuntimeResultCode::InvalidTransition);

    auto surfaceResult =
        runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface());
    JET_CHECK(!surfaceResult);
    JET_CHECK(surfaceResult.Code() == Core::RuntimeResultCode::InvalidTransition);

    // RenderFrame's documented exception: an unusable precondition is a
    // no-error skip, never a rejection.
    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(runtime.Session() == sessionBefore);
    JET_CHECK(runtime.Surface() == surfaceBefore);
    JET_CHECK(runtime.SurfaceGeneration() == surfaceGenerationBefore);
    JET_CHECK(runtime.CurrentWorld() == nullptr);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A failed startup releases only the stages that succeeded, in reverse order, and does "
         "not finalize itself") {
    FakeGameConfig config;
    config.failOnInit = true;
    gFakeGameConfig = &config;
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 21));

    const auto result = runtime.Initialize(Application::ApplicationLaunchDesc{});
    JET_CHECK(!result);
    // Graphics succeeded before the game-init failure, so it was rolled back;
    // the session was never finalized -- it is back at Constructed, not
    // Terminated, which is what makes a retry possible below.
    JET_CHECK(graphics.shutdownCalls == 1);
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Constructed);

    config.failOnInit = false;
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);

    JET_CHECK(runtime.FinalizeShutdown());
    gFakeGameConfig = nullptr;
}

JET_TEST("A recoverable Tick failure does not begin shutdown, and the next Tick call succeeds") {
    FakeGameConfig config;
    config.failOnTick = true;
    config.tickFailureSeverity = Core::RuntimeResultSeverity::Recoverable;
    gFakeGameConfig = &config;
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateFakeGame, 22));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    const auto failed = runtime.Tick(1.0 / 60.0, Application::InputSnapshot{});
    JET_CHECK(!failed);
    JET_CHECK(failed.Severity() == Core::RuntimeResultSeverity::Recoverable);
    // The engine did not begin shutdown on its own: the session is still
    // Running, and further operations are accepted.
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);

    config.failOnTick = false;
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);

    JET_CHECK(runtime.FinalizeShutdown());
    gFakeGameConfig = nullptr;
}

JET_TEST(
    "Final teardown completes exactly once, including after failure at each injectable stage") {
    // "Injectable stage" here means the stages this test double can be
    // configured to fail at (Game.Init and Graphics.LoadRenderSurface), not
    // literally EngineRuntime::RuntimeFailureInjection: that mechanism is
    // compiled out under JETENGINE_ENABLE_AUTOMATION=0, which is how unit
    // tests build, so it cannot be exercised from a JET_TEST case. The
    // production Automation-config integration run
    // (Tests/Integration/startup-failure-lifecycle.ps1) covers that path.
    FakeGraphics graphics1;
    EngineRuntime::EngineRuntime runtimeAfterGoodStartup(MakeTestRuntimeConfig(graphics1, &CreateFakeGame, 23));
    JET_CHECK(runtimeAfterGoodStartup.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtimeAfterGoodStartup.FinalizeShutdown());
    JET_CHECK(runtimeAfterGoodStartup.FinalizeShutdown());
    JET_CHECK(runtimeAfterGoodStartup.FinalizeShutdown());
    JET_CHECK(graphics1.shutdownCalls == 1);

    FakeGameConfig config;
    config.failOnInit = true;
    gFakeGameConfig = &config;
    FakeGraphics graphics2;
    EngineRuntime::EngineRuntime runtimeAfterInitializeFailure(MakeTestRuntimeConfig(graphics2, &CreateFakeGame, 24));
    JET_CHECK(!runtimeAfterInitializeFailure.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtimeAfterInitializeFailure.Session() == EngineRuntime::SessionState::Constructed);
    JET_CHECK(runtimeAfterInitializeFailure.FinalizeShutdown());
    JET_CHECK(runtimeAfterInitializeFailure.FinalizeShutdown());
    JET_CHECK(runtimeAfterInitializeFailure.Session() == EngineRuntime::SessionState::Terminated);
    JET_CHECK(graphics2.shutdownCalls == 1);
    gFakeGameConfig = nullptr;

    FakeGraphics graphics3;
    graphics3.failOnLoadSurface = true;
    EngineRuntime::EngineRuntime runtimeAfterSurfaceFailure(MakeTestRuntimeConfig(graphics3, &CreateFakeGame, 25));
    JET_CHECK(runtimeAfterSurfaceFailure.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(!runtimeAfterSurfaceFailure.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                                            Surface()));
    // LoadRenderSurface failure ownership is out of this feature's scope
    // (T056/T057 cover only Initialize/Tick/RenderFrame); it still
    // self-finalizes today.
    JET_CHECK(runtimeAfterSurfaceFailure.Session() == EngineRuntime::SessionState::Terminated);
    JET_CHECK(runtimeAfterSurfaceFailure.FinalizeShutdown());
    JET_CHECK(runtimeAfterSurfaceFailure.FinalizeShutdown());
    JET_CHECK(graphics3.shutdownCalls == 1);
}

} // namespace
