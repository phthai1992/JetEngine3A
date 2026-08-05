#include "TestFramework.h"

#include "ForgeGraphicsDevice.h"

#include <cstddef>
#include <cstdint>
#include <thread>

namespace {

using namespace JetEngine;

class OtherGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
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

JET_TEST("Forge surface adapters reject a non-Forge backend") {
    OtherGraphicsDevice other;
    const auto bind = ForgeBackend::BindForgeApplicationWindow(other, 0x1234);
    JET_CHECK(!bind);
    JET_CHECK(bind.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(bind.Stage() == "ForgeSurface.Bind");

    const auto clear = ForgeBackend::ClearForgeApplicationWindow(other);
    JET_CHECK(!clear);
    JET_CHECK(clear.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(clear.Stage() == "ForgeSurface.Clear");
}

JET_TEST("Forge surface adapters preserve unbound state after failures") {
    auto forge = ForgeBackend::CreateForgeGraphicsDevice();
    JET_CHECK(forge != nullptr);

    const auto zero = ForgeBackend::BindForgeApplicationWindow(*forge, 0);
    JET_CHECK(!zero);
    JET_CHECK(zero.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(ForgeBackend::ClearForgeApplicationWindow(*forge));
    JET_CHECK(ForgeBackend::ClearForgeApplicationWindow(*forge));

#if JETENGINE_ENABLE_THREAD_VALIDATION
    Core::RuntimeResult wrongThread = Core::RuntimeResult::Success();
    std::thread worker([&forge, &wrongThread]() {
        wrongThread = ForgeBackend::BindForgeApplicationWindow(*forge, 0x1234);
    });
    worker.join();
    JET_CHECK(!wrongThread);
    JET_CHECK(wrongThread.Code() == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(ForgeBackend::ClearForgeApplicationWindow(*forge));
#endif
}

} // namespace
