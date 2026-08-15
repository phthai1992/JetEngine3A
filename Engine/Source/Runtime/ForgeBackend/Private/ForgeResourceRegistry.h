#pragma once

#include "GraphicsTypes.h"
#include "RuntimeResult.h"

#include <cstddef>
#include <cstdint>
#include <vector>

struct Buffer;
struct DescriptorSet;
struct Pipeline;
struct Shader;

namespace JetEngine::ForgeBackend::Private {

// Frames the CPU may record ahead of the GPU. Matches the command ring's pool
// count in ForgeGraphicsDevice: AcquireFrame waits on ring slot N's fence, so
// writing uniform-buffer instance N at that point can never race commands the
// GPU is still executing (research R2).
inline constexpr std::uint32_t kFramesInFlight = 2;

class ForgeResourceRegistry final {
public:
    // Single-instance buffer (vertex data). The registry stores natives
    // opaquely and never dereferences them; ownership stays with the device.
    GraphicsRHI::BufferHandle AddBuffer(Buffer* buffer);

    // CPU-writable uniform buffer: one native per frame in flight plus the
    // descriptor set created once at buffer creation and never updated per
    // draw. byteSize is the declared size every UpdateBuffer must match.
    GraphicsRHI::BufferHandle AddUniformBuffer(Buffer* const (&frames)[kFramesInFlight],
                                               DescriptorSet* descriptorSet,
                                               std::size_t byteSize);

    GraphicsRHI::PipelineHandle AddPipeline(Pipeline* pipeline, Shader* shader);

    // The vertex-path native (frame-independent). Null for an unknown handle.
    Buffer* Resolve(GraphicsRHI::BufferHandle handle) const noexcept;
    Pipeline* Resolve(GraphicsRHI::PipelineHandle handle) const noexcept;

    // The per-frame native of a CPU-writable uniform buffer, or null for an
    // unknown handle, a non-uniform buffer, or an out-of-range frame index.
    Buffer* ResolveUniform(GraphicsRHI::BufferHandle handle,
                           std::uint32_t frameIndex) const noexcept;
    DescriptorSet* ResolveDescriptorSet(GraphicsRHI::BufferHandle handle) const noexcept;

    // Everything UpdateBuffer rejects, decided from registry state alone so
    // the rules are testable without a live renderer: the handle must name a
    // live buffer created for CPU writes, the data must be present, and the
    // size must match the declared byte size exactly.
    [[nodiscard]] Core::RuntimeResult ValidateBufferUpdate(GraphicsRHI::BufferHandle handle,
                                                           const void* data,
                                                           std::size_t byteSize) const noexcept;

    struct RemovedBuffer final {
        Buffer* frames[kFramesInFlight] = {};
        DescriptorSet* descriptorSet = nullptr;
        std::uint32_t frameCount = 0;
    };
    // Hands every native back for destruction; false for an unknown handle.
    bool Remove(GraphicsRHI::BufferHandle handle, RemovedBuffer& out) noexcept;
    Pipeline* Remove(GraphicsRHI::PipelineHandle handle, Shader*& shader) noexcept;
    void Clear() noexcept;

private:
    struct BufferSlot final {
        Buffer* frames[kFramesInFlight] = {};
        DescriptorSet* descriptorSet = nullptr;
        std::size_t byteSize = 0;
        std::uint32_t frameCount = 0; // 0 => empty slot
        bool cpuWritable = false;
        std::uint32_t generation = 1;
    };
    struct PipelineSlot final {
        Pipeline* value = nullptr;
        Shader* shader = nullptr;
        std::uint32_t generation = 1;
    };

    const BufferSlot* FindBufferSlot(GraphicsRHI::BufferHandle handle) const noexcept;

    std::vector<BufferSlot> buffers_;
    std::vector<PipelineSlot> pipelines_;
};

} // namespace JetEngine::ForgeBackend::Private
