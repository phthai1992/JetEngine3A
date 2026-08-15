#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

namespace JetEngine::GraphicsRHI {

// Handles are engine-owned identifiers, never backend pointers. A handle remains
// valid only while the IGraphicsDevice that created it is alive and until the
// matching Destroy operation is called.
template <typename Tag>
class GraphicsHandle final {
public:
    constexpr GraphicsHandle() noexcept = default;
    constexpr GraphicsHandle(std::uint32_t index, std::uint32_t generation) noexcept
        : index_(index), generation_(generation) {}

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return index_ != InvalidIndex && generation_ != 0;
    }
    [[nodiscard]] constexpr std::uint32_t Index() const noexcept { return index_; }
    [[nodiscard]] constexpr std::uint32_t Generation() const noexcept { return generation_; }

    friend constexpr bool operator==(GraphicsHandle lhs, GraphicsHandle rhs) noexcept {
        return lhs.index_ == rhs.index_ && lhs.generation_ == rhs.generation_;
    }
    friend constexpr bool operator!=(GraphicsHandle lhs, GraphicsHandle rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t index_ = InvalidIndex;
    std::uint32_t generation_ = 0;
};

struct BufferTag;
struct PipelineTag;
struct RenderTargetTag;

using BufferHandle = GraphicsHandle<BufferTag>;
using PipelineHandle = GraphicsHandle<PipelineTag>;
// Render targets are borrowed from FrameContext and must never be destroyed by a renderer.
using RenderTargetHandle = GraphicsHandle<RenderTargetTag>;

enum class GraphicsFormat : std::uint8_t {
    Unknown,
    R8G8B8A8Unorm,
    B8G8R8A8Unorm,
    R16G16Float,
    R32G32Float,
    R32G32B32Float,
    R32G32B32A32Float,
};

enum class BufferUsage : std::uint8_t {
    Vertex,
    // Bound through ICommandList::BindConstantBuffer; per-frame contents are
    // replaced through IGraphicsDevice::UpdateBuffer, which requires
    // MemoryUsage::CpuToGpu.
    Uniform,
};

enum class MemoryUsage : std::uint8_t {
    GpuOnly,
    CpuToGpu,
};

enum class PrimitiveTopology : std::uint8_t {
    TriangleList,
};

struct Color final {
    float red = 0.0F;
    float green = 0.0F;
    float blue = 0.0F;
    float alpha = 1.0F;
};

// The data supplied to CreateBuffer is borrowed for that call. The device copies
// it before returning; neither this descriptor nor the source bytes are retained.
struct BufferDesc final {
    std::size_t byteSize = 0;
    std::uint32_t stride = 0;
    BufferUsage usage = BufferUsage::Vertex;
    MemoryUsage memoryUsage = MemoryUsage::GpuOnly;

    [[nodiscard]] bool IsValid() const noexcept {
        return byteSize > 0 && stride > 0 && byteSize % stride == 0;
    }
};

struct VertexAttributeDesc final {
    std::uint32_t location = 0;
    GraphicsFormat format = GraphicsFormat::Unknown;
    std::uint32_t offset = 0;
};

inline constexpr std::size_t MaxVertexAttributes = 8;

// Shader asset names identify outputs produced by the shader build. The backend
// resolves and copies the names during CreateGraphicsPipeline; it does not retain
// a reference to this descriptor.
struct GraphicsPipelineDesc final {
    std::string vertexShader;
    std::string fragmentShader;
    GraphicsFormat colorFormat = GraphicsFormat::Unknown;
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    std::uint32_t vertexStride = 0;
    std::array<VertexAttributeDesc, MaxVertexAttributes> vertexAttributes{};
    std::uint32_t vertexAttributeCount = 0;

    // Both default false, so every existing description stays valid and
    // colour-only. The compare function is not public: it belongs to the
    // engine's depth convention, not to a pipeline, and no consumer may select
    // or observe it.
    bool depthTest = false;  // compare fragments against the surface depth buffer
    bool depthWrite = false; // record this pipeline's depth

    // Unchanged: the depth flags are optional, so a both-false description is
    // exactly a valid description of today.
    [[nodiscard]] bool IsValid() const noexcept {
        return !vertexShader.empty() && !fragmentShader.empty() &&
               colorFormat != GraphicsFormat::Unknown && vertexStride > 0 &&
               vertexAttributeCount > 0 && vertexAttributeCount <= MaxVertexAttributes;
    }
};

} // namespace JetEngine::GraphicsRHI
