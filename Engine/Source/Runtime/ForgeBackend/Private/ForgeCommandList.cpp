#include "ForgeCommandList.h"

#include "ForgeDepthConvention.h"
#include "ForgeBindingRegistry.h"

#include "Common_3/Graphics/Interfaces/IGraphics.h"

namespace JetEngine::ForgeBackend::Private {

void ForgeCommandList::Begin(Cmd* command, RenderTarget* target, GraphicsRHI::RenderTargetHandle handle,
                             RenderTarget* depthTarget,
                             GraphicsRHI::RenderTargetHandle depthHandle, std::uint32_t width,
                             std::uint32_t height, std::uint32_t frameIndex) noexcept {
    command_ = command; target_ = target; targetHandle_ = handle; width_ = width; height_ = height;
    validation_=Core::RuntimeResult::Success();
    pipelineLayout_={};vertexCount_=indexCount_=0;pipelineStride_=vertexStride_=0;pipelineBound_=setBound_=indexBound_=false;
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
    if(!command_||!validation_)return;
    validation_=resources_->RecordUse(pipeline);
    if(validation_){cmdBindPipeline(command_,resources_->Resolve(pipeline));pipelineBound_=true;setBound_=false;
        pipelineLayout_=resources_->PipelineLayout(pipeline);pipelineStride_=resources_->PipelineStride(pipeline);}
}

void ForgeCommandList::BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                                        std::uint64_t byteOffset) {
    if (!command_||!validation_) { return; }
    GraphicsRHI::BufferDesc desc;
    if(!resources_->BufferDescription(buffer,desc)||desc.usage!=GraphicsRHI::BufferUsage::Vertex||!stride||stride!=desc.stride||byteOffset>desc.byteSize||byteOffset%stride){
        validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.BindVertexBuffer");return;
    }
    validation_=resources_->RecordUse(buffer);if(!validation_)return;
    vertexStride_=stride;vertexCount_=(desc.byteSize-byteOffset)/stride;
    if (Buffer* native = resources_->Resolve(buffer)) { cmdBindVertexBuffer(command_, 1, &native, &stride, &byteOffset); }
}

void ForgeCommandList::BindConstantBuffer(GraphicsRHI::BufferHandle) {
    if(command_)validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.BindConstantBuffer");
}

void ForgeCommandList::Draw(std::uint32_t vertexCount, std::uint32_t firstVertex,
                            std::uint32_t instanceCount) {
    if (!command_ || !validation_ || instanceCount == 0) { return; }
    if(!pipelineBound_||!vertexStride_||pipelineStride_!=vertexStride_||firstVertex>vertexCount_||vertexCount>vertexCount_-firstVertex||(pipelineLayout_.IsValid()&&!setBound_)){
        validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.Draw");return;
    }
    cmdDrawInstanced(command_, vertexCount, firstVertex, instanceCount, 0);
}

Core::RuntimeResult ForgeCommandList::BindIndexBuffer(GraphicsRHI::BufferHandle buffer,GraphicsRHI::IndexFormat format,std::uint64_t offset){
    if(!command_)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.BindIndexBuffer");
    if(!validation_)return validation_;
    const auto stride=format==GraphicsRHI::IndexFormat::UInt16?2U:4U;GraphicsRHI::BufferDesc desc;
    if(format>GraphicsRHI::IndexFormat::UInt32||!resources_->BufferDescription(buffer,desc)||desc.usage!=GraphicsRHI::BufferUsage::Index||desc.stride!=stride||offset>desc.byteSize||offset%stride)
        return validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.BindIndexBuffer");
    validation_=resources_->RecordUse(buffer);if(!validation_)return validation_;
    cmdBindIndexBuffer(command_,resources_->Resolve(buffer),format==GraphicsRHI::IndexFormat::UInt16?INDEX_TYPE_UINT16:INDEX_TYPE_UINT32,offset);
    indexCount_=(desc.byteSize-offset)/stride;indexBound_=true;return validation_;
}
Core::RuntimeResult ForgeCommandList::BindBindingSet(GraphicsRHI::BindingSetHandle set){
    if(!command_)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.BindBindingSet");
    if(!validation_)return validation_;
    if(!bindings_||!pipelineBound_||!pipelineLayout_.IsValid())return validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.BindBindingSet");
    validation_=bindings_->Bind(command_,frameIndex_,pipelineLayout_,set);if(validation_)setBound_=true;return validation_;
}
Core::RuntimeResult ForgeCommandList::DrawIndexed(std::uint32_t count,std::uint32_t first,std::int32_t vertexOffset,std::uint32_t instances){
    if(!command_)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.DrawIndexed");
    if(!validation_)return validation_;if(!count||!instances)return Core::RuntimeResult::Success();
    if(!pipelineBound_||!vertexStride_||pipelineStride_!=vertexStride_||!indexBound_||first>indexCount_||count>indexCount_-first||
       (pipelineLayout_.IsValid()&&!setBound_)||vertexOffset<0||static_cast<std::uint64_t>(vertexOffset)>=vertexCount_)
        return validation_=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.DrawIndexed");
    cmdDrawIndexedInstanced(command_,count,first,instances,static_cast<std::uint32_t>(vertexOffset),0);return validation_;
}

} // namespace JetEngine::ForgeBackend::Private
