#pragma once
#include "GraphicsTypes.h"
#include "GpuUseTracker.h"
#include "RuntimeResult.h"
#include <memory>

struct Buffer;
struct DescriptorSet;
struct Pipeline;
struct Shader;
struct Texture;
struct Sampler;

namespace JetEngine::ForgeBackend::Private {
struct NativeBindingLayout;
struct NativeBindingSet;
enum class NativeOpaqueKind:std::uint8_t{Texture,Sampler,Layout,BindingSet};
inline constexpr std::uint32_t kFramesInFlight=2;
// Owner-thread native ownership ledger. Natives remain opaque here; the device
// reserves real allocator bytes before creation and destroys returned retirees.
// CPU invalidation never removes recording/submission pins. Fixed metadata is
// allocated once; no growth or generation reuse on resource release.
class ForgeResourceRegistry final {
public:
    explicit ForgeResourceRegistry(std::uint64_t deviceEpoch=1,GpuUseLimits limits={});
    ~ForgeResourceRegistry();
    ForgeResourceRegistry(const ForgeResourceRegistry&)=delete;
    ForgeResourceRegistry& operator=(const ForgeResourceRegistry&)=delete;
    Core::RuntimeResult Reserve(std::uint64_t bytes,GpuUseId& output) noexcept;
    GpuUseTracker& Usage() noexcept;
    const GpuUseTracker& Usage() const noexcept;
    std::uint64_t Epoch() const noexcept;
    std::size_t MetadataBytes() const noexcept;

    // Omitting use is for zero-byte native bookkeeping/test fixtures. Device
    // allocation paths must pass their pre-admitted actual allocation record.
    GraphicsRHI::BufferHandle AddBuffer(Buffer*,GpuUseId use={},bool uploading=false);
    GraphicsRHI::BufferHandle AddUniformBuffer(Buffer* const (&)[kFramesInFlight],DescriptorSet*,std::size_t,GpuUseId use={});
    GraphicsRHI::PipelineHandle AddPipeline(Pipeline*,Shader*,GpuUseId use={},GpuUseId layout={});
    GraphicsRHI::TextureHandle AddTexture(Texture*,GpuUseId,bool uploading=true);
    GraphicsRHI::SamplerHandle AddSampler(Sampler*,GpuUseId);
    GraphicsRHI::BindingLayoutHandle AddLayout(NativeBindingLayout*,GpuUseId);
    GraphicsRHI::BindingSetHandle AddBindingSet(NativeBindingSet*,GpuUseId);
    Buffer* Resolve(GraphicsRHI::BufferHandle) const noexcept;
    Pipeline* Resolve(GraphicsRHI::PipelineHandle) const noexcept;
    Texture* Resolve(GraphicsRHI::TextureHandle) const noexcept;
    Sampler* Resolve(GraphicsRHI::SamplerHandle) const noexcept;
    NativeBindingLayout* Resolve(GraphicsRHI::BindingLayoutHandle) const noexcept;
    NativeBindingSet* Resolve(GraphicsRHI::BindingSetHandle) const noexcept;
    NativeBindingLayout* RetainedLayout(GpuUseId) const noexcept;
    GpuUseId PipelineLayout(GraphicsRHI::PipelineHandle) const noexcept;
    void SetPipelineStride(GraphicsRHI::PipelineHandle,std::uint32_t) noexcept;
    std::uint32_t PipelineStride(GraphicsRHI::PipelineHandle) const noexcept;
    void SetBufferDescription(GraphicsRHI::BufferHandle,const GraphicsRHI::BufferDesc&) noexcept;
    bool BufferDescription(GraphicsRHI::BufferHandle,GraphicsRHI::BufferDesc&) const noexcept;
    Buffer* ResolveUniform(GraphicsRHI::BufferHandle,std::uint32_t frame) const noexcept;
    DescriptorSet* ResolveDescriptorSet(GraphicsRHI::BufferHandle) const noexcept;
    Core::RuntimeResult ValidateBufferUpdate(GraphicsRHI::BufferHandle,const void*,std::size_t) const noexcept;
    Core::RuntimeResult RecordUse(GraphicsRHI::BufferHandle) noexcept;
    Core::RuntimeResult RecordUse(GraphicsRHI::PipelineHandle) noexcept;
    Core::RuntimeResult RecordUse(GraphicsRHI::TextureHandle) noexcept;
    Core::RuntimeResult RecordUse(GraphicsRHI::SamplerHandle) noexcept;
    Core::RuntimeResult RecordUse(GraphicsRHI::BindingSetHandle) noexcept;
    bool Invalidate(GraphicsRHI::BufferHandle) noexcept;
    bool Invalidate(GraphicsRHI::PipelineHandle) noexcept;
    bool Invalidate(GraphicsRHI::TextureHandle) noexcept;
    bool Invalidate(GraphicsRHI::SamplerHandle) noexcept;
    bool Invalidate(GraphicsRHI::BindingLayoutHandle) noexcept;
    bool Invalidate(GraphicsRHI::BindingSetHandle) noexcept;

    struct RemovedBuffer final {Buffer* frames[kFramesInFlight]={};DescriptorSet* descriptorSet=nullptr;std::uint32_t frameCount=0;};
    struct RemovedPipeline final {Pipeline* pipeline=nullptr;Shader* shader=nullptr;GpuUseId layout{};};
    struct RemovedOpaque final {NativeOpaqueKind kind=NativeOpaqueKind::Texture;void* value=nullptr;GpuUseId use{};};
    bool TakeRetiredBuffer(RemovedBuffer&) noexcept;
    bool TakeRetiredPipeline(RemovedPipeline&) noexcept;
    bool TakeRetiredOpaque(RemovedOpaque&) noexcept;
    // Compatibility helpers remove only immediately reclaimable storage. A
    // pinned resource is invalidated but never handed back prematurely.
    bool Remove(GraphicsRHI::BufferHandle,RemovedBuffer&) noexcept;
    Pipeline* Remove(GraphicsRHI::PipelineHandle,Shader*&) noexcept;
    void Clear() noexcept;
private:
    struct Storage;std::unique_ptr<Storage> storage_;
    GpuUseId Admission(GpuUseId,bool uploading=false);
    GpuUseId AddOpaque(void*,NativeOpaqueKind,GpuUseId,bool uploading=false);
    void* ResolveOpaque(GpuUseId,NativeOpaqueKind,bool live=true) const noexcept;
    bool InvalidateOpaque(GpuUseId,NativeOpaqueKind) noexcept;
    bool TakeBuffer(std::uint32_t,RemovedBuffer&) noexcept;
    bool TakePipeline(std::uint32_t,RemovedPipeline&) noexcept;
};
} // namespace JetEngine::ForgeBackend::Private
