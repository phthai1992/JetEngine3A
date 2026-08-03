#pragma once

#include "GraphicsTypes.h"

#include <cstdint>
#include <vector>

struct Buffer;
struct Pipeline;
struct Shader;

namespace JetEngine::ForgeBackend::Private {

class ForgeResourceRegistry final {
public:
    GraphicsRHI::BufferHandle AddBuffer(Buffer* buffer);
    GraphicsRHI::PipelineHandle AddPipeline(Pipeline* pipeline, Shader* shader);
    Buffer* Resolve(GraphicsRHI::BufferHandle handle) const noexcept;
    Pipeline* Resolve(GraphicsRHI::PipelineHandle handle) const noexcept;
    Buffer* Remove(GraphicsRHI::BufferHandle handle) noexcept;
    Pipeline* Remove(GraphicsRHI::PipelineHandle handle, Shader*& shader) noexcept;
    void Clear() noexcept;

private:
    template <typename T> struct Slot final { T* value = nullptr; std::uint32_t generation = 1; };
    struct PipelineSlot final { Pipeline* value = nullptr; Shader* shader = nullptr; std::uint32_t generation = 1; };
    std::vector<Slot<Buffer>> buffers_;
    std::vector<PipelineSlot> pipelines_;
};

} // namespace JetEngine::ForgeBackend::Private
