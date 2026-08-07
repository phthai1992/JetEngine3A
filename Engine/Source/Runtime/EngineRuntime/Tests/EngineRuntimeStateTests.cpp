#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {
using namespace JetEngine;

std::vector<std::string>* gOrder = nullptr;

class FakeGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        if (gOrder) { gOrder->push_back("Game.Init"); }
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Startup";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&) override {
        if (gOrder) { gOrder->push_back("World.Opening"); }
        return Core::RuntimeResult::Success();
    }
    void OnWorldClosing(World::World&) noexcept override {
        if (gOrder) { gOrder->push_back("World.Closing"); }
    }
    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext&) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext&) override {
        return Core::RuntimeResult::Success();
    }
    void OnRenderSurfaceUnloading(
        const EngineRuntime::GameRenderSurfaceContext&) noexcept override {
        if (gOrder) { gOrder->push_back("Game.SurfaceUnloading"); }
    }
    void OnShutdown() noexcept override {
        if (gOrder) { gOrder->push_back("Game.Shutdown"); }
    }
};

EngineRuntime::GameInstancePtr CreateFakeGame() {
    return std::make_unique<FakeGame>();
}

class FakeGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override {
        if (gOrder) { gOrder->push_back("Graphics.WaitIdle"); }
        return Core::RuntimeResult::Success();
    }
    void Shutdown() noexcept override {
        ++shutdownCalls;
        if (gOrder) { gOrder->push_back("Graphics.Shutdown"); }
    }
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {
        if (gOrder) { gOrder->push_back("Graphics.SurfaceUnload"); }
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
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,
                                                  GraphicsRHI::FrameContext&) override {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&) override {
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext&) noexcept override {}

    std::uint32_t shutdownCalls = 0;
};

GraphicsRHI::RenderSurfaceDesc Surface(std::uint64_t generation = 1) {
    return {1280, 720, GraphicsRHI::GraphicsFormat::Unknown, 0, generation};
}

JET_TEST("EngineRuntime accepts the basic initialize run shutdown path") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateFakeGame, 7);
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
    EngineRuntime::EngineRuntime runtime(graphics, &CreateFakeGame, 1);
    const auto result = runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface());
    JET_CHECK(!result);
    JET_CHECK(result.Code() == Core::RuntimeResultCode::InvalidTransition);
}

JET_TEST("EngineRuntime finalization is idempotent") {
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateFakeGame, 2);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(graphics.shutdownCalls == 1);
}

JET_TEST("EngineRuntime stops the game before releasing the surface on full shutdown") {
    std::vector<std::string> order;
    gOrder = &order;
    FakeGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateFakeGame, 11);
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

} // namespace
