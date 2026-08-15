#include "TestFramework.h"

#include "EngineRuntime.h"
#include "IGraphicsDevice.h"
#include "SandboxGameInstance.h"
#include "World.h"

#include <cstddef>
#include <cstdint>

namespace {

using namespace JetEngine;

// EngineRuntime::EngineRuntime requires a graphics device to construct even
// though the game contract no longer sees one; this stand-in exists only to
// give GameInstanceContext a valid EngineRuntime& while unit-testing
// SandboxGameInstance in isolation.
class NoopGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle&) override {
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*,
                                     std::size_t) override {
        return Core::RuntimeResult::Success();
    }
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
};

EngineRuntime::GameInstancePtr NoopGameFactory() { return nullptr; }

JET_TEST("SandboxGameInstance's World identity survives population and closing") {
    NoopGraphics graphics;
    // Never Initialize()'d; see NoopGraphics comment above.
    EngineRuntime::EngineRuntime engineForContext(graphics, &NoopGameFactory, 0);
    Sandbox::SandboxGameInstance sandbox;
    World::World world(World::WorldId{1}, 1);

    JET_CHECK(sandbox.OnInit(EngineRuntime::GameInstanceContext{9, engineForContext}));
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    const auto desc = sandbox.StartupWorld();
    JET_CHECK(desc.IsUsable());
    JET_CHECK(sandbox.OnWorldOpening(world, desc));
    const World::WorldId worldId = sandbox.CurrentWorldId();
    JET_CHECK(worldId.Value() != 0);
    JET_CHECK(sandbox.IsWorldPlaying());

    sandbox.OnWorldClosing(world);
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    sandbox.OnShutdown();
    JET_CHECK(!sandbox.IsWorldPlaying());
}

} // namespace
