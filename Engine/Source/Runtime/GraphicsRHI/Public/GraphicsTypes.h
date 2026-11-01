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
    constexpr GraphicsHandle(std::uint32_t index, std::uint32_t generation, std::uint64_t deviceEpoch=1) noexcept
        : index_(index), generation_(generation), deviceEpoch_(deviceEpoch) {}

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return index_ != InvalidIndex && generation_ != 0 && deviceEpoch_ != 0;
    }
    [[nodiscard]] constexpr std::uint32_t Index() const noexcept { return index_; }
    [[nodiscard]] constexpr std::uint32_t Generation() const noexcept { return generation_; }
    [[nodiscard]] constexpr std::uint64_t DeviceEpoch() const noexcept { return deviceEpoch_; }

    friend constexpr bool operator==(GraphicsHandle lhs, GraphicsHandle rhs) noexcept {
        return lhs.index_ == rhs.index_ && lhs.generation_ == rhs.generation_ && lhs.deviceEpoch_ == rhs.deviceEpoch_;
    }
    friend constexpr bool operator!=(GraphicsHandle lhs, GraphicsHandle rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t index_ = InvalidIndex;
    std::uint32_t generation_ = 0;
    std::uint64_t deviceEpoch_ = 0;
};

struct BufferTag;
struct PipelineTag;
struct RenderTargetTag;
struct TextureTag;
struct SamplerTag;
struct BindingLayoutTag;
struct BindingSetTag;

using BufferHandle = GraphicsHandle<BufferTag>;
using PipelineHandle = GraphicsHandle<PipelineTag>;
using TextureHandle = GraphicsHandle<TextureTag>;
using SamplerHandle = GraphicsHandle<SamplerTag>;
using BindingLayoutHandle = GraphicsHandle<BindingLayoutTag>;
using BindingSetHandle = GraphicsHandle<BindingSetTag>;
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
    R8G8B8A8Srgb,
};

enum class BufferUsage : std::uint8_t {
    Vertex,
    // Bound through ICommandList::BindConstantBuffer; per-frame contents are
    // replaced through IGraphicsDevice::UpdateBuffer, which requires
    // MemoryUsage::CpuToGpu.
    Uniform,
    Index,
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

enum class VertexSemantic : std::uint8_t { Unspecified,Position,Normal,Color,TexCoord0 };
struct BindingDesc;
struct VertexAttributeDesc final {
    std::uint32_t location = 0;
    GraphicsFormat format = GraphicsFormat::Unknown;
    std::uint32_t offset = 0;
    VertexSemantic semantic = VertexSemantic::Unspecified;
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
    // Empty retains the isolated legacy path until both content layouts migrate.
    BindingLayoutHandle bindingLayout;
    std::uint32_t shaderLayoutVersion = 0;
    // Generated shader interface, borrowed only for pipeline creation. The
    // backend validates it against bindingLayout before touching native code.
    std::uint64_t shaderLayoutKey=0;
    const BindingDesc* shaderBindings=nullptr;
    std::size_t shaderBindingCount=0;

    // Unchanged: the depth flags are optional, so a both-false description is
    // exactly a valid description of today.
    [[nodiscard]] bool IsValid() const noexcept {
        return !vertexShader.empty() && !fragmentShader.empty() &&
               colorFormat != GraphicsFormat::Unknown && vertexStride > 0 &&
               vertexAttributeCount > 0 && vertexAttributeCount <= MaxVertexAttributes;
    }
};

} // namespace JetEngine::GraphicsRHI
