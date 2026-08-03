#pragma once

#include "ForgeResourceRegistry.h"
#include "ICommandList.h"

struct Cmd;
struct RenderTarget;

namespace JetEngine::ForgeBackend::Private {

class ForgeCommandList final : public GraphicsRHI::ICommandList {
public:
    explicit ForgeCommandList(ForgeResourceRegistry& resources) noexcept : resources_(&resources) {}
    void Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
               std::uint32_t width, std::uint32_t height) noexcept;
    void End() noexcept;

    void SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) override;
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                           const GraphicsRHI::Color& color) override;
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) override;
    void BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                          std::uint64_t byteOffset) override;
    void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex) override;

private:
    ForgeResourceRegistry* resources_;
    Cmd* command_ = nullptr;
    RenderTarget* target_ = nullptr;
    GraphicsRHI::RenderTargetHandle targetHandle_{};
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
};

} // namespace JetEngine::ForgeBackend::Private
