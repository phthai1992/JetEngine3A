#include "ForgeResourceRegistry.h"

namespace JetEngine::ForgeBackend::Private {

GraphicsRHI::BufferHandle ForgeResourceRegistry::AddBuffer(Buffer* buffer) {
    for (std::uint32_t i = 0; i < buffers_.size(); ++i) {
        if (!buffers_[i].value) { buffers_[i].value = buffer; return {i, buffers_[i].generation}; }
    }
    buffers_.push_back({buffer, 1});
    return {static_cast<std::uint32_t>(buffers_.size() - 1), 1};
}

GraphicsRHI::PipelineHandle ForgeResourceRegistry::AddPipeline(Pipeline* pipeline, Shader* shader) {
    for (std::uint32_t i = 0; i < pipelines_.size(); ++i) {
        if (!pipelines_[i].value) {
            pipelines_[i].value = pipeline; pipelines_[i].shader = shader;
            return {i, pipelines_[i].generation};
        }
    }
    pipelines_.push_back({pipeline, shader, 1});
    return {static_cast<std::uint32_t>(pipelines_.size() - 1), 1};
}

Buffer* ForgeResourceRegistry::Resolve(GraphicsRHI::BufferHandle handle) const noexcept {
    return handle.IsValid() && handle.Index() < buffers_.size() &&
           buffers_[handle.Index()].generation == handle.Generation() ? buffers_[handle.Index()].value : nullptr;
}

Pipeline* ForgeResourceRegistry::Resolve(GraphicsRHI::PipelineHandle handle) const noexcept {
    return handle.IsValid() && handle.Index() < pipelines_.size() &&
           pipelines_[handle.Index()].generation == handle.Generation() ? pipelines_[handle.Index()].value : nullptr;
}

Buffer* ForgeResourceRegistry::Remove(GraphicsRHI::BufferHandle handle) noexcept {
    if (!Resolve(handle)) { return nullptr; }
    auto& slot = buffers_[handle.Index()];
    Buffer* value = slot.value; slot.value = nullptr; ++slot.generation;
    if (!slot.generation) { slot.generation = 1; }
    return value;
}

Pipeline* ForgeResourceRegistry::Remove(GraphicsRHI::PipelineHandle handle, Shader*& shader) noexcept {
    if (!Resolve(handle)) { shader = nullptr; return nullptr; }
    auto& slot = pipelines_[handle.Index()];
    Pipeline* value = slot.value; shader = slot.shader; slot.value = nullptr; slot.shader = nullptr; ++slot.generation;
    if (!slot.generation) { slot.generation = 1; }
    return value;
}

void ForgeResourceRegistry::Clear() noexcept { buffers_.clear(); pipelines_.clear(); }

} // namespace JetEngine::ForgeBackend::Private
