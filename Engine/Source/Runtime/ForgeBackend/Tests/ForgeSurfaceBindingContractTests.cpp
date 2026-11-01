#include "TestFramework.h"

#include "ForgeCommandList.h"
#include "ForgeDepthConvention.h"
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
    auto forge = ForgeBackend::CreateForgeGraphicsDevice(1);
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

// The comparison half of the convention pin (research R5). These values are
// private on purpose -- no public type can name or select them -- so this
// target, which can see inside ForgeBackend/Private, is the one place they can
// be asserted. If the compare flips to LessEqual or the clear stops being the
// far value while the projection stays reverse-Z, the far item wins every
// overlap on screen; this test fails first, and by name.
JET_TEST("An opted-in pipeline compares GreaterEqual and depth clears to the far value 0") {
    GraphicsRHI::GraphicsPipelineDesc opted{};
    opted.depthTest = true;
    opted.depthWrite = true;

    PipelineDesc pipelineDesc = {};
    pipelineDesc.mType = PIPELINE_TYPE_GRAPHICS;
    DepthStateDesc depthState = {};
    ForgeBackend::Private::ApplyDepthConvention(opted, pipelineDesc.mGraphicsDesc, depthState);

    JET_CHECK(pipelineDesc.mGraphicsDesc.pDepthState == &depthState);
    JET_CHECK(depthState.mDepthFunc == CMP_GEQUAL);
    JET_CHECK(depthState.mDepthTest);
    JET_CHECK(depthState.mDepthWrite);
    // The depth attachment's format is the pipeline's too, or the pipeline
    // cannot be used with the surface's depth target at all.
    JET_CHECK(pipelineDesc.mGraphicsDesc.mDepthStencilFormat ==
              ForgeBackend::Private::kDepthFormat);
    // Nothing else about the pipeline moved: stencil stays off.
    JET_CHECK(!depthState.mStencilTest);

    // Test alone and write alone each reach the pipeline as asked, still under
    // the one compare function.
    GraphicsRHI::GraphicsPipelineDesc testOnly{};
    testOnly.depthTest = true;
    ForgeBackend::Private::ApplyDepthConvention(testOnly, pipelineDesc.mGraphicsDesc, depthState);
    JET_CHECK(depthState.mDepthTest);
    JET_CHECK(!depthState.mDepthWrite);
    JET_CHECK(depthState.mDepthFunc == CMP_GEQUAL);

    // The clear side of the same convention: the value the bind translation
    // writes is the reverse-Z far plane, 0, and it is not a caller's to choose.
    auto* fakeDepth = reinterpret_cast<RenderTarget*>(0x50);
    BindRenderTargetsDesc binding = {};
    ForgeBackend::Private::ApplyDepthBinding(binding, fakeDepth, LOAD_ACTION_CLEAR);
    JET_CHECK(binding.mDepthStencil.pDepthStencil == fakeDepth);
    JET_CHECK(binding.mDepthStencil.mLoadAction == LOAD_ACTION_CLEAR);
    JET_CHECK(binding.mDepthStencil.mOverrideClearValue == 1);
    JET_CHECK(binding.mDepthStencil.mClearValue.depth == 0.0F);
    JET_CHECK(ForgeBackend::Private::kDepthClearValue == 0.0F);

    // Binding, as opposed to clearing, keeps what is already there.
    BindRenderTargetsDesc loadBinding = {};
    ForgeBackend::Private::ApplyDepthBinding(loadBinding, fakeDepth, LOAD_ACTION_LOAD);
    JET_CHECK(loadBinding.mDepthStencil.mLoadAction == LOAD_ACTION_LOAD);
}

JET_TEST("A colour-only pipeline and a depth-less frame produce exactly today's descriptions") {
    // Both booleans false is every description written before this feature.
    // Such a pipeline must come out byte-for-byte as it did: no depth state
    // borrowed, no depth format declared.
    const GraphicsRHI::GraphicsPipelineDesc colourOnly{};
    JET_CHECK(!colourOnly.depthTest);
    JET_CHECK(!colourOnly.depthWrite);

    PipelineDesc pipelineDesc = {};
    pipelineDesc.mType = PIPELINE_TYPE_GRAPHICS;
    DepthStateDesc depthState = {};
    ForgeBackend::Private::ApplyDepthConvention(colourOnly, pipelineDesc.mGraphicsDesc, depthState);

    JET_CHECK(pipelineDesc.mGraphicsDesc.pDepthState == nullptr);
    JET_CHECK(pipelineDesc.mGraphicsDesc.mDepthStencilFormat == TinyImageFormat_UNDEFINED);

    // A frame carrying no depth target leaves the binding's depth half exactly
    // as a zeroed binding: the headless colour-only path, unchanged.
    BindRenderTargetsDesc binding = {};
    ForgeBackend::Private::ApplyDepthBinding(binding, nullptr, LOAD_ACTION_CLEAR);
    JET_CHECK(binding.mDepthStencil.pDepthStencil == nullptr);
    JET_CHECK(binding.mDepthStencil.mOverrideClearValue == 0);
}

JET_TEST("One depth target lives per surface generation and is destroyed with it") {
    // The accounting the reload gate's "at most one surface's resources live"
    // assertion rests on (research risk 1). Natives are stored opaquely and
    // never dereferenced, so placeholder pointers exercise it without a
    // renderer.
    ForgeBackend::Private::ForgeSurfaceDepthTargets targets;
    auto* first = reinterpret_cast<RenderTarget*>(0x60);
    auto* second = reinterpret_cast<RenderTarget*>(0x70);

    JET_CHECK(targets.LiveCount() == 0);
    JET_CHECK(targets.Target() == nullptr);
    JET_CHECK(!targets.Handle().IsValid());

    JET_CHECK(targets.Track(7, first));
    JET_CHECK(targets.LiveCount() == 1);
    JET_CHECK(targets.Target() == first);
    JET_CHECK(targets.Generation() == 7);

    // The handle carries the surface generation, exactly as the colour handle
    // does, so a stale frame is rejected on both alike -- and takes an index
    // no swapchain image count can reach, so the two namespaces cannot collide.
    JET_CHECK(targets.Handle().IsValid());
    JET_CHECK(targets.Handle().Generation() == 7);
    JET_CHECK(targets.Handle().Index() == ForgeBackend::Private::kDepthTargetIndex);
    JET_CHECK(targets.Handle().Index() != 0);
    JET_CHECK(targets.Handle().Index() != 1);

    // A second generation's target may not be tracked while one is live: that
    // is the leak across surface recreation, refused rather than accumulated.
    JET_CHECK(!targets.Track(8, second));
    JET_CHECK(targets.LiveCount() == 1);
    JET_CHECK(targets.Target() == first);

    // A stale unload destroys nothing.
    JET_CHECK(targets.Untrack(6) == nullptr);
    JET_CHECK(targets.LiveCount() == 1);

    // The live generation's unload hands the native back exactly once.
    JET_CHECK(targets.Untrack(7) == first);
    JET_CHECK(targets.LiveCount() == 0);
    JET_CHECK(targets.Untrack(7) == nullptr);
    JET_CHECK(!targets.Handle().IsValid());

    // The next generation may then take its place, and teardown releases
    // whatever is live without needing to name a generation.
    JET_CHECK(targets.Track(8, second));
    JET_CHECK(targets.Handle().Generation() == 8);
    JET_CHECK(targets.ReleaseAny() == second);
    JET_CHECK(targets.LiveCount() == 0);
    JET_CHECK(targets.ReleaseAny() == nullptr);
}

} // namespace
