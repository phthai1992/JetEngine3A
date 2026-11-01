#pragma once

#include "ICommandList.h"
#include "IGraphicsDevice.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::Tests {

// Non-rendering graphics stand-in for headless lifecycle verification.
// Configurable surface-loadability and frame-acquire outcomes make surface
// gaps and failures reproducible without hardware. Defaults (loadable
// surface, always-skipped acquire) match the minimal Phase 2 behavior.
class NullGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    // Configuration knobs. Set before the call whose outcome they affect.
    bool surfaceLoadable = true;
    GraphicsRHI::FrameAcquireStatus acquireStatus = GraphicsRHI::FrameAcquireStatus::Skipped;

    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        if (!surfaceLoadable) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::SurfaceUnavailable,
                                                "NullGraphicsDevice.LoadRenderSurface",
                                                "Surface load is configured to fail.");
        }
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        loadedGeneration_ = surface.generation;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        if (generation == loadedGeneration_) { loadedGeneration_ = 0; }
    }

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc& desc, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        if(desc.usage==GraphicsRHI::BufferUsage::Index){return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"NullGraphicsDevice.CreateBuffer");}
        outBuffer = GraphicsRHI::BufferHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*,
                                     std::size_t) override {
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}

    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                  GraphicsRHI::FrameContext& outFrame) override {
        switch (acquireStatus) {
        case GraphicsRHI::FrameAcquireStatus::Ready:
            outFrame.surfaceGeneration = loadedGeneration_;
            outFrame.frameNumber = frameNumber;
            outFrame.commandList = &commandList_;
            outFrame.renderTarget = GraphicsRHI::RenderTargetHandle{1, 1};
            // depthTarget is deliberately left invalid: a device with no
            // rendering has no depth resource to lend, and a frame without one
            // is a valid frame that skips every depth behaviour. The
            // colour-only path is the feature being stood in for, not a gap.
            return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
        case GraphicsRHI::FrameAcquireStatus::Failed:
            return {GraphicsRHI::FrameAcquireStatus::Failed,
                    Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "NullGraphicsDevice.AcquireFrame",
                                                 "Frame acquisition is configured to fail.")};
        case GraphicsRHI::FrameAcquireStatus::Skipped:
        default:
            return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
        }
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

private:
    class NoopCommandList final : public GraphicsRHI::ICommandList {
    public:
        void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
        void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&,
                               GraphicsRHI::RenderTargetHandle) override {}
        void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
        void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
        void BindConstantBuffer(GraphicsRHI::BufferHandle) override {}
        void Draw(std::uint32_t, std::uint32_t, std::uint32_t) override {}
    };

    NoopCommandList commandList_;
    std::uint64_t loadedGeneration_ = 0;
};

} // namespace JetEngine::Tests
