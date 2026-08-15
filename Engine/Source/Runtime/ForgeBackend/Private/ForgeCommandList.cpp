#include "ForgeCommandList.h"

#include "ForgeDepthConvention.h"

#include "Common_3/Graphics/Interfaces/IGraphics.h"

namespace JetEngine::ForgeBackend::Private {

void ForgeCommandList::Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
                             RenderTarget* depthTarget,
                             GraphicsRHI::RenderTargetHandle depthHandle, std::uint32_t width,
                             std::uint32_t height, std::uint32_t frameIndex) noexcept {
    command_ = command; target_ = target; targetHandle_ = handle; width_ = width; height_ = height;
    frameIndex_ = frameIndex;
    depthTarget_ = depthTarget; depthHandle_ = depthHandle;
}

void ForgeCommandList::End() noexcept {
    command_ = nullptr; target_ = nullptr; targetHandle_ = {};
    depthTarget_ = nullptr; depthHandle_ = {};
}

void ForgeCommandList::SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) {
    if (!command_ || renderTarget != targetHandle_) { return; }
    BindRenderTargetsDesc binding = {};
    binding.mRenderTargetCount = 1;
    binding.mRenderTargets[0] = {target_, LOAD_ACTION_LOAD};
    // Depth joins the bind whenever this frame carries one, keeping whatever
    // is already there; a frame without depth binds exactly as it does today.
    ApplyDepthBinding(binding, depthTarget_, LOAD_ACTION_LOAD);
    cmdBindRenderTargets(command_, &binding);
    cmdSetViewport(command_, 0.0F, 0.0F, static_cast<float>(width_), static_cast<float>(height_), 0.0F, 1.0F);
    cmdSetScissor(command_, 0, 0, width_, height_);
}

void ForgeCommandList::ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                                         const GraphicsRHI::Color& color,
                                         GraphicsRHI::RenderTargetHandle depthTarget) {
    if (!command_ || renderTarget != targetHandle_) { return; }
    BindRenderTargetsDesc binding = {};
    binding.mRenderTargetCount = 1;
    binding.mRenderTargets[0] = {target_, LOAD_ACTION_CLEAR};
    binding.mRenderTargets[0].mOverrideClearValue = true;
    binding.mRenderTargets[0].mClearValue.r = color.red;
    binding.mRenderTargets[0].mClearValue.g = color.green;
    binding.mRenderTargets[0].mClearValue.b = color.blue;
    binding.mRenderTargets[0].mClearValue.a = color.alpha;
    // Depth clears with colour only when the caller passed this frame's own
    // depth handle; its value is the convention's, never the caller's. Any
    // other handle -- an invalid one above all -- is exactly today's
    // colour-only clear.
    if (depthTarget.IsValid() && depthTarget == depthHandle_) {
        ApplyDepthBinding(binding, depthTarget_, LOAD_ACTION_CLEAR);
    }
    cmdBindRenderTargets(command_, &binding);
    cmdSetViewport(command_, 0.0F, 0.0F, static_cast<float>(width_), static_cast<float>(height_), 0.0F, 1.0F);
    cmdSetScissor(command_, 0, 0, width_, height_);
}

void ForgeCommandList::BindGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) {
    if (command_) { if (Pipeline* native = resources_->Resolve(pipeline)) { cmdBindPipeline(command_, native); } }
}

void ForgeCommandList::BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                                        std::uint64_t byteOffset) {
    if (!command_) { return; }
    if (Buffer* native = resources_->Resolve(buffer)) { cmdBindVertexBuffer(command_, 1, &native, &stride, &byteOffset); }
}

void ForgeCommandList::BindConstantBuffer(GraphicsRHI::BufferHandle buffer) {
    if (!command_) { return; }
    // The descriptor set was created and filled when the uniform buffer was;
    // binding selects the frame-in-flight instance and updates nothing --
    // never a descriptor update per draw (research R2).
    if (DescriptorSet* set = resources_->ResolveDescriptorSet(buffer)) {
        cmdBindDescriptorSet(command_, frameIndex_, set);
    }
}

void ForgeCommandList::Draw(std::uint32_t vertexCount, std::uint32_t firstVertex,
                            std::uint32_t instanceCount) {
    if (!command_ || instanceCount == 0) { return; }
    cmdDrawInstanced(command_, vertexCount, firstVertex, instanceCount, 0);
}

} // namespace JetEngine::ForgeBackend::Private
