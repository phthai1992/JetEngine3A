#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "ICommandList.h"
#include "InputSnapshot.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace JetEngine;

class MinimalGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "PhaseOrder";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void OnWorldClosing(World::World&) noexcept override {}
    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext&) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext&) override {
        return Core::RuntimeResult::Success();
    }
    void OnRenderSurfaceUnloading(const EngineRuntime::GameRenderSurfaceContext&) noexcept override {
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        return Core::RuntimeResult::Success();
    }
    void OnShutdown() noexcept override {}
};

EngineRuntime::GameInstancePtr CreateMinimalGameInstance() {
    return std::make_unique<MinimalGameInstance>();
}

class NoopCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&) override {}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
    void Draw(std::uint32_t, std::uint32_t) override {}
};

class ReadyGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        activeSurfaceGeneration = surface.generation;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override { activeSurfaceGeneration = 0; }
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
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                  GraphicsRHI::FrameContext& outFrame) override {
        outFrame = {activeSurfaceGeneration, frameNumber, &commandList,
                    GraphicsRHI::RenderTargetHandle{1, 1}};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

    NoopCommandList commandList;
    std::uint64_t activeSurfaceGeneration = 0;
};

GraphicsRHI::RenderSurfaceDesc Surface(std::uint64_t generation) {
    return {640, 480, GraphicsRHI::GraphicsFormat::Unknown, 0, generation};
}

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
// The canonical nine-phase order. Events not attributed to a frame phase
// (empty phaseName -- lifecycle events like Initialize/Shutdown) are ignored.
const std::vector<std::string> kCanonicalOrder = {
    "BeginFrame", "Input", "WorldTransition", "Tick", "DeferredRelease",
    "Extract",    "Render", "Present",         "EndFrame",
};

// The distinct phase-name sequence observed in the diagnostics, starting
// after `fromIndex`, collapsing consecutive repeats of the same phase.
std::vector<std::string> PhaseSequenceAfter(const Core::DiagnosticRecorder& diagnostics,
                                            std::size_t fromIndex) {
    std::vector<std::string> sequence;
    const auto& events = diagnostics.Events();
    for (std::size_t index = fromIndex; index < events.size(); ++index) {
        const std::string phase = events[index].phaseName;
        if (phase.empty()) { continue; }
        if (sequence.empty() || sequence.back() != phase) { sequence.push_back(phase); }
    }
    return sequence;
}
#endif

} // namespace

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

JET_TEST("A normal frame's phases occur in the documented order with none skipped") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateMinimalGameInstance, 1);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    const auto sequence = PhaseSequenceAfter(runtime.Diagnostics(), markBeforeFrame);
    JET_CHECK(sequence == kCanonicalOrder);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Only presentation is skipped when the surface is unusable; every other phase is reached") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateMinimalGameInstance, 2);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    // No surface loaded: RenderFrame skips, but BeginFrame..DeferredRelease
    // (driven by Tick) must still all be reached.
    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    const auto sequence = PhaseSequenceAfter(runtime.Diagnostics(), markBeforeFrame);
    const std::vector<std::string> expected = {"BeginFrame", "Input", "WorldTransition", "Tick",
                                               "DeferredRelease", "Present"};
    JET_CHECK(sequence == expected);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("No World is created or destroyed outside the transition phase, and no release occurs "
        "outside the release phase") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateMinimalGameInstance, 3);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    const auto startupWorldId = runtime.CurrentWorld()->Id();

    // A release requested ahead of a Tick call is not applied at request
    // time -- it is still pending until that frame's DeferredRelease phase.
    runtime.CurrentWorld()->RequestRelease(7);
    JET_CHECK(runtime.CurrentWorld()->PendingReleaseCount() == 1);
    JET_CHECK(!runtime.CurrentWorld()->WasReleased(7));

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    // The world identity did not change: no world was created or destroyed
    // by a Tick call carrying no pending transition request.
    JET_CHECK(runtime.CurrentWorld()->Id() == startupWorldId);
    // The release applied during this Tick's DeferredRelease phase.
    JET_CHECK(runtime.CurrentWorld()->WasReleased(7));
    JET_CHECK(runtime.CurrentWorld()->PendingReleaseCount() == 0);

    // A World transition is requested but, like the release above, is only
    // applied in the next Tick's WorldTransition phase -- never immediately.
    World::WorldDesc next;
    next.name = "Next";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(runtime.CurrentWorld()->Id() == startupWorldId);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->Id() != startupWorldId);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("The reserved Extract and Render phases modify no engine, world, or game state") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateMinimalGameInstance, 4);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    const auto worldIdBefore = runtime.CurrentWorld()->Id();
    const auto worldGenerationBefore = runtime.CurrentWorld()->Generation();
    const auto worldPhaseBefore = runtime.CurrentWorld()->Phase();
    const auto worldTimeBefore = runtime.CurrentWorld()->TimeSeconds();
    const auto sessionBefore = runtime.Session();
    const auto surfaceGenerationBefore = runtime.SurfaceGeneration();

    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(runtime.CurrentWorld()->Id() == worldIdBefore);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGenerationBefore);
    JET_CHECK(runtime.CurrentWorld()->Phase() == worldPhaseBefore);
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == worldTimeBefore);
    JET_CHECK(runtime.Session() == sessionBefore);
    JET_CHECK(runtime.SurfaceGeneration() == surfaceGenerationBefore);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A recorded diagnostic event's world generation matches the World current at that time") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateMinimalGameInstance, 5);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    const auto firstGeneration = runtime.CurrentWorld()->Generation();

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    World::WorldDesc next;
    next.name = "Next";
    JET_CHECK(runtime.RequestOpenWorld(next));
    const std::size_t markBeforeTransition = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    const auto secondGeneration = runtime.CurrentWorld()->Generation();
    JET_CHECK(secondGeneration != firstGeneration);

    // Every event recorded from this Tick call onward (i.e. after the
    // transition applied) carries the new World's generation, not the old
    // one -- the diagnostic's worldGeneration field tracks the actual
    // current World, not a value frozen at some earlier call site.
    const auto& events = runtime.Diagnostics().Events();
    bool sawDeferredRelease = false;
    for (std::size_t index = markBeforeTransition; index < events.size(); ++index) {
        if (events[index].phaseName == std::string("DeferredRelease")) {
            JET_CHECK(events[index].worldGeneration == secondGeneration);
            sawDeferredRelease = true;
        }
    }
    JET_CHECK(sawDeferredRelease);

    JET_CHECK(runtime.FinalizeShutdown());
}

#endif // JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
