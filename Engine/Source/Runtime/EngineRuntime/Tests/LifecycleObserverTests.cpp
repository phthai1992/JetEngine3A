#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "ICommandList.h"
#include "InputSnapshot.h"
#include "World.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace JetEngine;

struct LifecycleObservation final {
    std::vector<std::string> events;
    EngineRuntime::RuntimeSessionGeneration sessionGeneration = 0;
    GameFramework::WorldId worldId{0};
    std::uint64_t tickFrameNumber = 0;
    std::uint64_t inputSequence = 0;
    bool worldWasPlayingDuringTick = false;
    bool renderFrameWasValid = false;
    bool worldWasStoppedBeforeSurfaceUnloadCallback = false;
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
    const auto iterator = std::find_if(events.begin(), events.end(), [stage](const auto& event) {
        return event.stage == stage;
    });
    return iterator == events.end()
        ? events.size()
        : static_cast<std::size_t>(iterator - events.begin());
}
#endif

class ObserverCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&) override {}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
    void Draw(std::uint32_t, std::uint32_t) override {}
};

class ObserverGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    explicit ObserverGraphicsDevice(LifecycleObservation& observation)
        : observation_(observation) {}

    Core::RuntimeResult Initialize() override {
        observation_.events.emplace_back("Graphics.Initialize");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult WaitIdle() override {
        observation_.events.emplace_back("Graphics.WaitIdle");
        return Core::RuntimeResult::Success();
    }

    void Shutdown() noexcept override {
        observation_.events.emplace_back("Graphics.Shutdown");
    }

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        observation_.events.emplace_back("Graphics.SurfaceLoad");
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        surfaceGeneration_ = surface.generation;
        return Core::RuntimeResult::Success();
    }

    void UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept override {
        observation_.events.emplace_back("Graphics.SurfaceUnload");
        if (surfaceGeneration == surfaceGeneration_) { surfaceGeneration_ = 0; }
    }

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        outBuffer = GraphicsRHI::BufferHandle{0, 1};
        return Core::RuntimeResult::Success();
    }

    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}

    Core::RuntimeResult CreateGraphicsPipeline(
        const GraphicsRHI::GraphicsPipelineDesc&,
        GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{0, 1};
        return Core::RuntimeResult::Success();
    }

    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}

    GraphicsRHI::FrameAcquireResult AcquireFrame(
        std::uint64_t frameNumber,
        GraphicsRHI::FrameContext& outFrame) override {
        observation_.events.emplace_back("Graphics.AcquireFrame");
        outFrame.surfaceGeneration = surfaceGeneration_;
        outFrame.frameNumber = frameNumber;
        outFrame.commandList = &commandList_;
        outFrame.renderTarget = GraphicsRHI::RenderTargetHandle{0, 1};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }

    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        observation_.events.emplace_back("Graphics.SubmitFrame");
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }

    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override {
        observation_.events.emplace_back("Graphics.DiscardFrame");
        frame.Invalidate();
    }

private:
    LifecycleObservation& observation_;
    ObserverCommandList commandList_;
    std::uint64_t surfaceGeneration_ = 0;
};

class LifecycleObserverClient final : public EngineRuntime::IGameRuntimeClient {
public:
    LifecycleObserverClient()
        : observation_(*gObservation), world_(GameFramework::WorldId{41}) {}

    ~LifecycleObserverClient() override {
        observation_.events.emplace_back("Game.ClientDestroyed");
    }

    Core::RuntimeResult OnStart(const EngineRuntime::GameStartupContext& context) override {
        observation_.events.emplace_back("Game.Start");
        observation_.sessionGeneration = context.sessionGeneration;
        observation_.worldId = world_.Id();
        world_.BeginPlay();
        observation_.events.emplace_back("World.BeginPlay");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext&) override {
        observation_.events.emplace_back("Game.SurfaceLoaded");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnTick(const EngineRuntime::GameTickContext& context) override {
        observation_.events.emplace_back("Game.Tick");
        observation_.tickFrameNumber = context.frameNumber;
        observation_.inputSequence = context.input.sampleSequence;
        observation_.worldWasPlayingDuringTick = world_.IsPlaying();
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext& context) override {
        observation_.events.emplace_back("Game.RenderFrame");
        observation_.renderFrameWasValid = context.frame.IsValid();
        return Core::RuntimeResult::Success();
    }

    void OnRenderSurfaceUnloading(
        const EngineRuntime::GameRenderSurfaceContext& context) noexcept override {
        observation_.events.emplace_back("Game.SurfaceUnloading");
        observation_.worldWasStoppedBeforeSurfaceUnloadCallback =
            context.reason == Application::ReloadReason::Shutdown && !world_.IsPlaying();
    }

    void OnStop() noexcept override {
        observation_.events.emplace_back("Game.Stop");
        world_.EndPlay();
        observation_.events.emplace_back("World.EndPlay");
    }

private:
    LifecycleObservation& observation_;
    GameFramework::World world_;
};

EngineRuntime::GameRuntimeClientPtr CreateLifecycleObserverClient() {
    return std::make_unique<LifecycleObserverClient>();
}

JET_TEST("Lifecycle observer records normal launch tick render close and full unload order") {
    LifecycleObservation observation;
    gObservation = &observation;
    ObserverGraphicsDevice graphics(observation);
    EngineRuntime::EngineRuntime runtime(graphics, &CreateLifecycleObserverClient, 17);

    Application::ApplicationLaunchDesc launch;
    JET_CHECK(runtime.Initialize(launch));

    GraphicsRHI::RenderSurfaceDesc surface;
    surface.width = 1280;
    surface.height = 720;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));

    Application::InputSnapshot input;
    input.sampleSequence = 9;
    JET_CHECK(runtime.Tick(1.0 / 60.0, input));
    JET_CHECK(runtime.RenderFrame());

    // A close is a full shutdown: game/World stop, then surface teardown, then
    // durable services and the runtime session finalize.
    JET_CHECK(runtime.BeginShutdown());
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Shutdown));
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.State() == EngineRuntime::RuntimeSessionState::Terminated);

    JET_CHECK(observation.sessionGeneration == 17);
    JET_CHECK(observation.worldId == GameFramework::WorldId{41});
    JET_CHECK(observation.tickFrameNumber == 0);
    JET_CHECK(observation.inputSequence == 9);
    JET_CHECK(observation.worldWasPlayingDuringTick);
    JET_CHECK(observation.renderFrameWasValid);
    JET_CHECK(observation.worldWasStoppedBeforeSurfaceUnloadCallback);

    const std::vector<const char*> requiredOrder = {
        "Graphics.Initialize",
        "Game.Start",
        "World.BeginPlay",
        "Graphics.SurfaceLoad",
        "Game.SurfaceLoaded",
        "Game.Tick",
        "Graphics.AcquireFrame",
        "Game.RenderFrame",
        "Graphics.SubmitFrame",
        "Graphics.WaitIdle",
        "Game.Stop",
        "World.EndPlay",
        "Game.SurfaceUnloading",
        "Graphics.SurfaceUnload",
        "Game.ClientDestroyed",
        "Graphics.Shutdown",
    };

    for (std::size_t index = 0; index < requiredOrder.size(); ++index) {
        JET_CHECK(EventCount(observation, requiredOrder[index]) == 1);
        if (index > 0) {
            JET_CHECK(EventIndex(observation, requiredOrder[index - 1]) <
                      EventIndex(observation, requiredOrder[index]));
        }
    }

    // This is the principal full-unload invariant: EndPlay/World end is complete
    // before the graphics presentation surface is released.
    JET_CHECK(EventIndex(observation, "World.EndPlay") <
              EventIndex(observation, "Graphics.SurfaceUnload"));

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    const auto& diagnostics = runtime.Diagnostics();
    for (const char* stage : {
             "Initialize.Begin",
             "Game.Start",
             "Game.Tick",
             "RenderExtraction",
             "Submission",
             "BeginShutdown",
             "Game.Stop",
             "GraphicsSurface.Unload",
             "FinalizeShutdown",
         }) {
        JET_CHECK(DiagnosticIndex(diagnostics, stage) < diagnostics.Events().size());
    }
    JET_CHECK(DiagnosticIndex(diagnostics, "Initialize.Begin") <
              DiagnosticIndex(diagnostics, "Game.Start"));
    JET_CHECK(DiagnosticIndex(diagnostics, "Game.Tick") <
              DiagnosticIndex(diagnostics, "RenderExtraction"));
    JET_CHECK(DiagnosticIndex(diagnostics, "RenderExtraction") <
              DiagnosticIndex(diagnostics, "Submission"));
    JET_CHECK(DiagnosticIndex(diagnostics, "BeginShutdown") <
              DiagnosticIndex(diagnostics, "Game.Stop"));
    JET_CHECK(DiagnosticIndex(diagnostics, "Game.Stop") <
              DiagnosticIndex(diagnostics, "GraphicsSurface.Unload"));
    JET_CHECK(DiagnosticIndex(diagnostics, "GraphicsSurface.Unload") <
              DiagnosticIndex(diagnostics, "FinalizeShutdown"));
#endif

    gObservation = nullptr;
}

} // namespace
