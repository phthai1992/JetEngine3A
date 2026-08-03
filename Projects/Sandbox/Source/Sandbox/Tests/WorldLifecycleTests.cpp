#include "TestFramework.h"

#include "IGraphicsDevice.h"
#include "ReloadReason.h"
#include "RenderSurfaceDesc.h"
#include "SandboxGameModule.h"

#include <cstddef>
#include <cstdint>

namespace {

using namespace JetEngine;

class SandboxGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        outBuffer = GraphicsRHI::BufferHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override { ++destroyedBuffers; }

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{nextPipeline++, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {
        ++destroyedPipelines;
    }

    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,
                                                  GraphicsRHI::FrameContext&) override {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&) override {
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext&) noexcept override {}

    std::uint32_t nextPipeline = 1;
    std::uint32_t destroyedBuffers = 0;
    std::uint32_t destroyedPipelines = 0;
};

GraphicsRHI::RenderSurfaceDesc LoadedSurface(std::uint32_t width, std::uint32_t height,
                                             std::uint64_t generation) {
    return {width, height, GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm, 2, generation};
}

JET_TEST("Sandbox preserves its playing World across a resize surface reload") {
    SandboxGraphics graphics;
    Sandbox::SandboxGameModule sandbox;

    JET_CHECK(sandbox.OnStart(EngineRuntime::GameStartupContext{9, graphics}));
    const GameFramework::WorldId worldId = sandbox.CurrentWorldId();
    JET_CHECK(worldId.Value() != 0);
    JET_CHECK(sandbox.IsWorldPlaying());

    const auto initialSurface = LoadedSurface(1280, 720, 1);
    JET_CHECK(sandbox.OnRenderSurfaceLoaded(EngineRuntime::GameRenderSurfaceContext{
        Application::ReloadReason::InitialLoad, initialSurface}));

    sandbox.OnRenderSurfaceUnloading(EngineRuntime::GameRenderSurfaceContext{
        Application::ReloadReason::Resize, initialSurface});
    JET_CHECK(sandbox.CurrentWorldId() == worldId);
    JET_CHECK(sandbox.IsWorldPlaying());
    JET_CHECK(graphics.destroyedPipelines == 1);
    JET_CHECK(graphics.destroyedBuffers == 0);

    const auto restoredSurface = LoadedSurface(1024, 640, 2);
    JET_CHECK(sandbox.OnRenderSurfaceLoaded(EngineRuntime::GameRenderSurfaceContext{
        Application::ReloadReason::Resize, restoredSurface}));
    JET_CHECK(sandbox.CurrentWorldId() == worldId);
    JET_CHECK(sandbox.IsWorldPlaying());

    sandbox.OnStop();
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);
    JET_CHECK(graphics.destroyedPipelines == 2);
    JET_CHECK(graphics.destroyedBuffers == 1);
}

} // namespace
