#include "ForgeResourceRegistry.h"

namespace JetEngine::ForgeBackend::Private {
namespace {

Core::RuntimeResult UpdateFailure(const char* message) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,
                                        "Graphics.UpdateBuffer", message);
}

} // namespace

GraphicsRHI::BufferHandle ForgeResourceRegistry::AddBuffer(Buffer* buffer) {
    BufferSlot incoming{};
    incoming.frames[0] = buffer;
    incoming.frameCount = 1;
    for (std::uint32_t i = 0; i < buffers_.size(); ++i) {
        if (buffers_[i].frameCount == 0) {
            incoming.generation = buffers_[i].generation;
            buffers_[i] = incoming;
            return {i, incoming.generation};
        }
    }
    buffers_.push_back(incoming);
    return {static_cast<std::uint32_t>(buffers_.size() - 1), 1};
}

GraphicsRHI::BufferHandle ForgeResourceRegistry::AddUniformBuffer(
    Buffer* const (&frames)[kFramesInFlight], DescriptorSet* descriptorSet,
    std::size_t byteSize) {
    BufferSlot incoming{};
    for (std::uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
        incoming.frames[frame] = frames[frame];
    }
    incoming.descriptorSet = descriptorSet;
    incoming.byteSize = byteSize;
    incoming.frameCount = kFramesInFlight;
    incoming.cpuWritable = true;
    for (std::uint32_t i = 0; i < buffers_.size(); ++i) {
        if (buffers_[i].frameCount == 0) {
            incoming.generation = buffers_[i].generation;
            buffers_[i] = incoming;
            return {i, incoming.generation};
        }
    }
    buffers_.push_back(incoming);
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

const ForgeResourceRegistry::BufferSlot*
ForgeResourceRegistry::FindBufferSlot(GraphicsRHI::BufferHandle handle) const noexcept {
    if (!handle.IsValid() || handle.Index() >= buffers_.size()) { return nullptr; }
    const BufferSlot& slot = buffers_[handle.Index()];
    if (slot.frameCount == 0 || slot.generation != handle.Generation()) { return nullptr; }
    return &slot;
}

Buffer* ForgeResourceRegistry::Resolve(GraphicsRHI::BufferHandle handle) const noexcept {
    const BufferSlot* slot = FindBufferSlot(handle);
    return slot ? slot->frames[0] : nullptr;
}

Pipeline* ForgeResourceRegistry::Resolve(GraphicsRHI::PipelineHandle handle) const noexcept {
    return handle.IsValid() && handle.Index() < pipelines_.size() &&
           pipelines_[handle.Index()].generation == handle.Generation() ? pipelines_[handle.Index()].value : nullptr;
}

Buffer* ForgeResourceRegistry::ResolveUniform(GraphicsRHI::BufferHandle handle,
                                              std::uint32_t frameIndex) const noexcept {
    const BufferSlot* slot = FindBufferSlot(handle);
    if (!slot || !slot->cpuWritable || frameIndex >= slot->frameCount) { return nullptr; }
    return slot->frames[frameIndex];
}

DescriptorSet* ForgeResourceRegistry::ResolveDescriptorSet(
    GraphicsRHI::BufferHandle handle) const noexcept {
    const BufferSlot* slot = FindBufferSlot(handle);
    return slot ? slot->descriptorSet : nullptr;
}

Core::RuntimeResult ForgeResourceRegistry::ValidateBufferUpdate(
    GraphicsRHI::BufferHandle handle, const void* data, std::size_t byteSize) const noexcept {
    const BufferSlot* slot = FindBufferSlot(handle);
    if (!slot) {
        return UpdateFailure("The buffer handle does not name a live buffer on this device.");
    }
    if (!slot->cpuWritable) {
        return UpdateFailure("The buffer was not created for CPU writes (MemoryUsage::CpuToGpu).");
    }
    if (data == nullptr) {
        return UpdateFailure("The source data pointer is null.");
    }
    if (byteSize != slot->byteSize) {
        return UpdateFailure("The update size does not match the buffer's declared byte size.");
    }
    return Core::RuntimeResult::Success();
}

bool ForgeResourceRegistry::Remove(GraphicsRHI::BufferHandle handle, RemovedBuffer& out) noexcept {
    const BufferSlot* found = FindBufferSlot(handle);
    if (!found) { return false; }
    BufferSlot& slot = buffers_[handle.Index()];
    out = RemovedBuffer{};
    for (std::uint32_t frame = 0; frame < slot.frameCount; ++frame) {
        out.frames[frame] = slot.frames[frame];
    }
    out.descriptorSet = slot.descriptorSet;
    out.frameCount = slot.frameCount;
    const std::uint32_t nextGeneration = slot.generation + 1;
    slot = BufferSlot{};
    slot.generation = nextGeneration != 0 ? nextGeneration : 1;
    return true;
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
