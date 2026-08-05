#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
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
    std::uint32_t startCalls = 0;
    std::uint32_t stopCalls = 0;
    std::uint32_t surfaceLoadCalls = 0;
    std::uint32_t surfaceUnloadCalls = 0;
    std::uint32_t renderCalls = 0;
    EngineRuntime::RuntimeSessionGeneration startedSession = 0;
    std::vector<Application::ReloadReason> loadReasons;
    std::vector<Application::ReloadReason> unloadReasons;
};

GameObservation* gGameObservation = nullptr;

class ObservedGame final : public EngineRuntime::IGameRuntimeClient {
public:
    Core::RuntimeResult OnStart(const EngineRuntime::GameStartupContext& context) override {
        ++gGameObservation->startCalls;
        gGameObservation->startedSession = context.sessionGeneration;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext& context) override {
        ++gGameObservation->surfaceLoadCalls;
        gGameObservation->loadReasons.push_back(context.reason);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnTick(const EngineRuntime::GameTickContext&) override {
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

    void OnStop() noexcept override { ++gGameObservation->stopCalls; }

    std::uint64_t StableWorldId() const noexcept override { return 9001; }
};

EngineRuntime::GameRuntimeClientPtr CreateObservedGame() {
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

JET_TEST("Resize reload preserves the runtime session and game client") {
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
    JET_CHECK(game.startCalls == 1);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Initialized);
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(game.stopCalls == 0);
    JET_CHECK(game.surfaceUnloadCalls == 1);
    JET_CHECK(game.unloadReasons.back() == Application::ReloadReason::Resize);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1024, 640, 2)));
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Running);
    JET_CHECK(runtime.SessionGeneration() == 47);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.startCalls == 1);
    JET_CHECK(game.stopCalls == 0);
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
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Initialized);
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 1);
    JET_CHECK(game.startCalls == 1);
    JET_CHECK(game.stopCalls == 0);
    JET_CHECK(game.surfaceLoadCalls == 1);
    JET_CHECK(graphics.surfaceLoadCalls == 1);

    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 1);
    JET_CHECK(graphics.submitCalls == 1);
    JET_CHECK(game.renderCalls == 1);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.SessionGeneration() == 51);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.startCalls == 1);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.acquireCalls == 2);
    JET_CHECK(graphics.submitCalls == 2);
    JET_CHECK(game.renderCalls == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Surface recreation preserves the runtime session and World") {
    GameObservation game;
    gGameObservation = &game;
    ObservedGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateObservedGame, 61);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.GameWorldId() == 9001);
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,
                                        Surface(1280, 720, 1)));
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Running);

    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::SurfaceRecreated));
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Initialized);
    JET_CHECK(runtime.SessionGeneration() == 61);
    JET_CHECK(runtime.GameWorldId() == 9001);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.startCalls == 1);
    JET_CHECK(game.stopCalls == 0);
    JET_CHECK(game.unloadReasons.back() == Application::ReloadReason::SurfaceRecreated);

    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::SurfaceRecreated,
                                        Surface(1280, 720, 2)));
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Running);
    JET_CHECK(runtime.SessionGeneration() == 61);
    JET_CHECK(runtime.SurfaceGeneration() == 2);
    JET_CHECK(runtime.GameWorldId() == 9001);
    JET_CHECK(game.factoryCalls == 1);
    JET_CHECK(game.startCalls == 1);
    JET_CHECK(game.stopCalls == 0);
    JET_CHECK(game.loadReasons.back() == Application::ReloadReason::SurfaceRecreated);

    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Terminated);
    JET_CHECK(game.stopCalls == 1);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(game.stopCalls == 1);
}

} // namespace
