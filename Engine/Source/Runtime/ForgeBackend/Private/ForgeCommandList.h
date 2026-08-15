#pragma once

#include "ForgeResourceRegistry.h"
#include "ICommandList.h"

struct Cmd;
struct RenderTarget;

namespace JetEngine::ForgeBackend::Private {

class ForgeCommandList final : public GraphicsRHI::ICommandList {
public:
    explicit ForgeCommandList(ForgeResourceRegistry& resources) noexcept : resources_(&resources) {}
    // frameIndex selects which per-frame uniform-buffer instance this frame's
    // descriptor bind addresses; it must be the ring slot AcquireFrame waited
    // on, or the CPU write and the GPU read race.
    void Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
               std::uint32_t width, std::uint32_t height, std::uint32_t frameIndex) noexcept;
    void End() noexcept;

    void SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) override;
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                           const GraphicsRHI::Color& color,
                           GraphicsRHI::RenderTargetHandle depthTarget) override;
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) override;
    void BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                          std::uint64_t byteOffset) override;
    void BindConstantBuffer(GraphicsRHI::BufferHandle buffer) override;
    void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex,
              std::uint32_t instanceCount) override;

private:
    ForgeResourceRegistry* resources_;
    Cmd* command_ = nullptr;
    RenderTarget* target_ = nullptr;
    GraphicsRHI::RenderTargetHandle targetHandle_{};
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t frameIndex_ = 0;
};

} // namespace JetEngine::ForgeBackend::Private
