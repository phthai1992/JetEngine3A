#include "ForgeCommandList.h"

#include "Common_3/Graphics/Interfaces/IGraphics.h"

namespace JetEngine::ForgeBackend::Private {

void ForgeCommandList::Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
                             std::uint32_t width, std::uint32_t height) noexcept {
    command_ = command; target_ = target; targetHandle_ = handle; width_ = width; height_ = height;
}

void ForgeCommandList::End() noexcept { command_ = nullptr; target_ = nullptr; targetHandle_ = {}; }

void ForgeCommandList::SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) {
    if (!command_ || renderTarget != targetHandle_) { return; }
    BindRenderTargetsDesc binding = {};
    binding.mRenderTargetCount = 1;
    binding.mRenderTargets[0] = {target_, LOAD_ACTION_LOAD};
    cmdBindRenderTargets(command_, &binding);
    cmdSetViewport(command_, 0.0F, 0.0F, static_cast<float>(width_), static_cast<float>(height_), 0.0F, 1.0F);
    cmdSetScissor(command_, 0, 0, width_, height_);
}

void ForgeCommandList::ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                                         const GraphicsRHI::Color& color) {
    if (!command_ || renderTarget != targetHandle_) { return; }
    BindRenderTargetsDesc binding = {};
    binding.mRenderTargetCount = 1;
    binding.mRenderTargets[0] = {target_, LOAD_ACTION_CLEAR};
    binding.mRenderTargets[0].mOverrideClearValue = true;
    binding.mRenderTargets[0].mClearValue.r = color.red;
    binding.mRenderTargets[0].mClearValue.g = color.green;
    binding.mRenderTargets[0].mClearValue.b = color.blue;
    binding.mRenderTargets[0].mClearValue.a = color.alpha;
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

void ForgeCommandList::Draw(std::uint32_t vertexCount, std::uint32_t firstVertex) {
    if (command_) { cmdDraw(command_, vertexCount, firstVertex); }
}

} // namespace JetEngine::ForgeBackend::Private
