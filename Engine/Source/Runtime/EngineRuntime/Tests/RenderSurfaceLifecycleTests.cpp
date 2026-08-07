#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "FrameTime.h"
#include "ICommandList.h"
#include "InputSnapshot.h"
#include "ReloadReason.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace {

using namespace JetEngine;

struct GameObservation final {
    std::uint32_t factoryCalls = 0;
    std::uint32_t initCalls = 0;
    std::uint32_t shutdownCalls = 0;
    std::uint32_t surfaceLoadCalls = 0;
    std::uint32_t surfaceUnloadCalls = 0;
    std::uint32_t renderCalls = 0;
    EngineRuntime::RuntimeSessionGeneration startedSession = 0;
    std::vector<Application::ReloadReason> loadReasons;
    std::vector<Application::ReloadReason> unloadReasons;
    std::vector<std::uint64_t> tickIndices;
    std::vector<bool> tickPausedFlags;
    std::vector<double> tickDeltaSeconds;
    std::vector<double> tickRealDeltaSeconds;
};

GameObservation* gGameObservation = nullptr;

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

    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&) override {
        return Core::RuntimeResult::Success();
    }

    void OnWorldClosing(World::World&) noexcept override {}

    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext& context) override {
        ++gGameObservation->surfaceLoadCalls;
        gGameObservation->loadReasons.push_back(context.reason);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        gGameObservation->tickIndices.push_back(context.time.tickIndex);
        gGameObservation->tickPausedFlags.push_back(context.time.paused);
        gGameObservation->tickDeltaSeconds.push_back(context.time.deltaSeconds);
        gGameObservation->tickRealDeltaSeconds.push_back(context.time.realDeltaSeconds);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext&) override {
        ++gGameObservation->renderCalls;
        return Core::RuntimeResult::Success();
    }

    void OnRenderSurfaceUnloading(
        const EngineRuntime::GameRenderSurfaceContext& context) noexcept override {
        ++gGameObservation->surfaceUnloadCalls;
        gGameObservation->unloadReasons.push_back(context.reason);
    }

    void OnShutdown() noexcept override { ++gGameObservation->shutdownCalls; }
};

EngineRuntime::GameInstancePtr CreateObservedGame() {
    ++gGameObservation->factoryCalls;
    return std::make_unique<ObservedGame>();
}

class NoopCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&) override {}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
    void Draw(std::uint32_t, std::uint32_t) override {}
};

class ObservedGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override {
        ++waitIdleCalls;
        return Core::RuntimeResult::Success();
    }
    void Shutdown() noexcept override {}

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        ++surfaceLoadCalls;
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        activeSurfaceGeneration = surface.generation;
        return Core::RuntimeResult::Success();
    }

    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        ++surfaceUnloadCalls;
        unloadedGenerations.push_back(generation);
        activeSurfaceGeneration = 0;
    }

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle&) override {
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle&) override {
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}

    GraphicsRHI::FrameAcquireResult AcquireFrame(
        std::uint64_t frameNumber, GraphicsRHI::FrameContext& outFrame) override {
        ++acquireCalls;
        outFrame = {activeSurfaceGeneration, frameNumber, &commandList,
                    GraphicsRHI::RenderTargetHandle{1, 1}};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }

    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        ++submitCalls;
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

    NoopCommandList commandList;
    std::uint64_t activeSurfaceGeneration = 0;
    std::uint32_t waitIdleCalls = 0;
    std::uint32_t surfaceLoadCalls = 0;
    std::uint32_t surfaceUnloadCalls = 0;
    std::uint32_t acquireCalls = 0;
    std::uint32_t submitCalls = 0;
    std::vector<std::uint64_t> unloadedGenerations;
};

GraphicsRHI::RenderSurfaceDesc Surface(std::uint32_t width, std::uint32_t height,
                                       std::uint64_t generation) {
    return {width, height, GraphicsRHI::GraphicsFormat::Unknown, 0, generation};
}

JET_TEST("Resize reload preserves the runtime session and game instance") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 47);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));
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
    JET_CHECK(game.surfaceUnloadCalls == 1);
    JET_CHECK(game.unloadReasons.back() == Application::ReloadReason::Resize);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1024, 640, 2)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::Loaded);
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(game.surfaceLoadCalls == 2);
    JET_CHECK(game.loadReasons.back() == Application::ReloadReason::Resize);
    JET_CHECK(graphics.unloadedGenerations == std::vector<std::uint64_t>({1}));

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A zero-sized surface suppresses frame acquisition until restore") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 51);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);
    JET_CHECK(game.renderCalls == 1);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, Surface(0, 0, 2)));
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);
    JET_CHECK(runtime.Surface() == EngineRuntime::SurfaceState::None);
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(game.shutdownCalls == 0);
    JET_CHECK(game.surfaceLoadCalls == 1);
    JET_CHECK(graphics.surfaceLoadCalls == 1);

    // Gameplay keeps advancing even with no surface -- User Story 2.
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);
    JET_CHECK(game.renderCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.initCalls == 1);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 2);
    JET_CHECK(graphics.submitCalls == 2);
    JET_CHECK(game.renderCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Surface recreation preserves the runtime session and World identity") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 61);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    const std::uint64_t worldId = runtime.GameWorldId();
    JET_CHECK(worldId != 0);
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));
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
    JET_CHECK(game.unloadReasons.back() == Application::ReloadReason::SurfaceRecreated);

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
    JET_CHECK(game.loadReasons.back() == Application::ReloadReason::SurfaceRecreated);

    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Terminated);
    JET_CHECK(game.shutdownCalls == 1);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(game.shutdownCalls == 1);
}

JET_TEST("The update counter advances during a surface gap while the presented-frame counter does not") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 71);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));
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

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1280, 720, 2)));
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
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 72);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    const std::uint64_t worldId = runtime.CurrentWorld()->Id().Value();
    const World::WorldGeneration worldGeneration = runtime.CurrentWorld()->Generation();
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));

    JET_CHECK(runtime.Tick(0.5, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.5);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    // World time keeps accumulating across the gap -- it does not reset for a
    // surface change, only for a new World's begin-play.
    JET_CHECK(runtime.Tick(0.25, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.75);
    JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGeneration);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.CurrentWorld()->Id().Value() == worldId);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGeneration);
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == 0.75);
    JET_CHECK(runtime.SessionGeneration() == 72);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Pause zeroes the scaled delta and dilation scales only the scaled delta") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 73);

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
    runtime.SetTimeDilation(2.0);
    JET_CHECK(runtime.Tick(0.1, Application::InputSnapshot{}));
    JET_CHECK(game.tickDeltaSeconds.back() == 0.2);
    // realDeltaSeconds is never affected by dilation either.
    JET_CHECK(game.tickRealDeltaSeconds.back() == 0.1);
    JET_CHECK(!game.tickPausedFlags.back());
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == worldTimeWhilePaused + 0.2);

    JET_CHECK(runtime.FinalizeShutdown());
}

} // namespace
