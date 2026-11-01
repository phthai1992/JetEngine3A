#pragma once

#include "ForgeResourceRegistry.h"
#include "ICommandList.h"

struct Cmd;
struct RenderTarget;

namespace JetEngine::ForgeBackend::Private {
class ForgeBindingRegistry;

class ForgeCommandList final : public GraphicsRHI::ICommandList {
public:
    explicit ForgeCommandList(ForgeResourceRegistry& resources) noexcept : resources_(&resources) {}
    // frameIndex selects which per-frame uniform-buffer instance this frame's
    // descriptor bind addresses; it must be the ring slot AcquireFrame waited
    // on, or the CPU write and the GPU read race.
    //
    // depthTarget is the surface generation's depth target, borrowed for the
    // frame exactly as the colour target is, and null for a frame with no
    // depth resource -- in which case every bind is exactly today's
    // colour-only bind.
    void Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
               RenderTarget* depthTarget, GraphicsRHI::RenderTargetHandle depthHandle,
               std::uint32_t width, std::uint32_t height, std::uint32_t frameIndex) noexcept;
    void End() noexcept;
    const Core::RuntimeResult& ValidationResult() const noexcept{return validation_;}
    void SetBindingRegistry(ForgeBindingRegistry* bindings) noexcept{bindings_=bindings;}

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
    Core::RuntimeResult BindIndexBuffer(GraphicsRHI::BufferHandle,GraphicsRHI::IndexFormat,std::uint64_t)override;
    Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle)override;
    Core::RuntimeResult DrawIndexed(std::uint32_t,std::uint32_t,std::int32_t,std::uint32_t)override;

private:
    ForgeResourceRegistry* resources_;
    Cmd* command_ = nullptr;
    RenderTarget* target_ = nullptr;
    GraphicsRHI::RenderTargetHandle targetHandle_{};
    RenderTarget* depthTarget_ = nullptr;
    GraphicsRHI::RenderTargetHandle depthHandle_{};
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t frameIndex_ = 0;
    Core::RuntimeResult validation_=Core::RuntimeResult::Success();
    ForgeBindingRegistry* bindings_=nullptr;
    GpuUseId pipelineLayout_{};
    std::uint64_t vertexCount_=0,indexCount_=0;
    std::uint32_t pipelineStride_=0,vertexStride_=0;
    bool pipelineBound_=false,setBound_=false,indexBound_=false;
};

} // namespace JetEngine::ForgeBackend::Private
