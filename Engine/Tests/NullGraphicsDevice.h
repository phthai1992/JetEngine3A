#pragma once

#include "IGraphicsDevice.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::Tests {

// Non-rendering graphics stand-in for headless lifecycle verification. Reports
// a loadable surface -- so surface load/unload sequencing stays exercisable --
// but always skips frame acquisition, since there is no real backend to
// present with. Configurable failure/skip outcomes arrive with T043 (Phase 5);
// through Phase 3 a deterministic skip is sufficient.
class NullGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        outBuffer = GraphicsRHI::BufferHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{1, 1};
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

} // namespace JetEngine::Tests
