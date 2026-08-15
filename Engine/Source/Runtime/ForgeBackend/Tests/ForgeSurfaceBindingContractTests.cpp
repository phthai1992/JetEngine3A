#include "TestFramework.h"

#include "ForgeCommandList.h"
#include "ForgeGraphicsDevice.h"
#include "ForgeResourceRegistry.h"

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

// The registry stores natives opaquely and never dereferences them, so the
// UpdateBuffer rejection rules -- which live in the registry precisely so
// they need no live renderer -- are exercised with placeholder pointers.
JET_TEST("UpdateBuffer rejects an unknown handle, a non-CPU-write buffer, and a size mismatch") {
    ForgeBackend::Private::ForgeResourceRegistry registry;
    auto* fakeNative = reinterpret_cast<Buffer*>(0x10);
    Buffer* fakeFrames[ForgeBackend::Private::kFramesInFlight] = {
        reinterpret_cast<Buffer*>(0x20), reinterpret_cast<Buffer*>(0x30)};
    auto* fakeSet = reinterpret_cast<DescriptorSet*>(0x40);
    const std::uint32_t bytes[4] = {};

    // Unknown and stale handles never reach a native object.
    JET_CHECK(!registry.ValidateBufferUpdate(GraphicsRHI::BufferHandle{}, bytes, sizeof(bytes)));
    JET_CHECK(!registry.ValidateBufferUpdate(GraphicsRHI::BufferHandle{5, 1}, bytes, sizeof(bytes)));

    // A vertex buffer was not created for CPU writes.
    const auto vertexHandle = registry.AddBuffer(fakeNative);
    const auto vertexRejected = registry.ValidateBufferUpdate(vertexHandle, bytes, sizeof(bytes));
    JET_CHECK(!vertexRejected);
    JET_CHECK(vertexRejected.Stage() == "Graphics.UpdateBuffer");

    // A uniform buffer accepts only its exact declared size, with data.
    const auto uniformHandle = registry.AddUniformBuffer(fakeFrames, fakeSet, sizeof(bytes));
    JET_CHECK(registry.ValidateBufferUpdate(uniformHandle, bytes, sizeof(bytes)));
    JET_CHECK(!registry.ValidateBufferUpdate(uniformHandle, bytes, sizeof(bytes) - 1));
    JET_CHECK(!registry.ValidateBufferUpdate(uniformHandle, bytes, sizeof(bytes) + 1));
    JET_CHECK(!registry.ValidateBufferUpdate(uniformHandle, nullptr, sizeof(bytes)));

    // Each frame in flight resolves to its own native instance; the vertex
    // path never resolves through the uniform accessor.
    JET_CHECK(registry.ResolveUniform(uniformHandle, 0) == fakeFrames[0]);
    JET_CHECK(registry.ResolveUniform(uniformHandle, 1) == fakeFrames[1]);
    JET_CHECK(registry.ResolveUniform(uniformHandle,
                                      ForgeBackend::Private::kFramesInFlight) == nullptr);
    JET_CHECK(registry.ResolveUniform(vertexHandle, 0) == nullptr);
    JET_CHECK(registry.ResolveDescriptorSet(uniformHandle) == fakeSet);

    // Destruction hands every native back exactly once, and the stale handle
    // is rejected afterwards.
    ForgeBackend::Private::ForgeResourceRegistry::RemovedBuffer removed{};
    JET_CHECK(registry.Remove(uniformHandle, removed));
    JET_CHECK(removed.frameCount == ForgeBackend::Private::kFramesInFlight);
    JET_CHECK(removed.frames[0] == fakeFrames[0]);
    JET_CHECK(removed.frames[1] == fakeFrames[1]);
    JET_CHECK(removed.descriptorSet == fakeSet);
    JET_CHECK(!registry.ValidateBufferUpdate(uniformHandle, bytes, sizeof(bytes)));
}

JET_TEST("Command-list binds outside a frame lease record nothing and never crash") {
    // BindConstantBuffer before BindGraphicsPipeline is ordered
    // deterministically: commands apply exactly as recorded within a frame
    // lease, and outside one -- as here, with no Cmd begun -- every recording
    // call is a defined no-op.
    ForgeBackend::Private::ForgeResourceRegistry registry;
    Buffer* fakeFrames[ForgeBackend::Private::kFramesInFlight] = {
        reinterpret_cast<Buffer*>(0x20), reinterpret_cast<Buffer*>(0x30)};
    const auto uniformHandle =
        registry.AddUniformBuffer(fakeFrames, reinterpret_cast<DescriptorSet*>(0x40), 16);

    ForgeBackend::Private::ForgeCommandList commandList(registry);
    commandList.BindConstantBuffer(uniformHandle);
    commandList.BindGraphicsPipeline(GraphicsRHI::PipelineHandle{1, 1});
    commandList.BindVertexBuffer(GraphicsRHI::BufferHandle{1, 1}, 16, 0);
    commandList.Draw(3, 0, 2);
    commandList.Draw(3, 0, 0);
    commandList.SetRenderTarget(GraphicsRHI::RenderTargetHandle{1, 1});
}

} // namespace
