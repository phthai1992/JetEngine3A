#include "ForgeResourceRegistry.h"
#include <array>

namespace JetEngine::ForgeBackend::Private {
namespace {
Core::RuntimeResult InvalidUse(){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,"Graphics.ResourceUse","Resource is stale, foreign or CPU-invalidated.",Core::RuntimeResultSeverity::Recoverable);}
Core::RuntimeResult InvalidUpdate(){return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,"Graphics.UpdateBuffer","Update requires a live writable resource, non-null bytes and its exact size.",Core::RuntimeResultSeverity::Recoverable);}
template<class Handle> GpuUseId Id(Handle handle) noexcept{return {handle.DeviceEpoch(),handle.Index(),handle.Generation()};}
bool Same(GpuUseId a,GpuUseId b) noexcept{return a.epoch==b.epoch&&a.index==b.index&&a.generation==b.generation;}
}
struct ForgeResourceRegistry::Storage final {
    struct BufferSlot final {Buffer* frames[kFramesInFlight]={};DescriptorSet* descriptorSet=nullptr;std::size_t byteSize=0;std::uint32_t frameCount=0;bool writable=false;GpuUseId use{};GraphicsRHI::BufferDesc description{};};
    struct PipelineSlot final {Pipeline* pipeline=nullptr;Shader* shader=nullptr;GpuUseId use{},layout{};std::uint32_t stride=0;};
    struct OpaqueSlot final {void* value=nullptr;NativeOpaqueKind kind=NativeOpaqueKind::Texture;GpuUseId use{};};
    std::uint64_t epoch;GpuUseTracker tracker;
    std::array<BufferSlot,4096> buffers{};std::array<PipelineSlot,4096> pipelines{};
    std::array<OpaqueSlot,4096> opaque{};
    Storage(std::uint64_t value,GpuUseLimits limits):epoch(value),tracker(value,limits){}
    const BufferSlot* Find(GraphicsRHI::BufferHandle handle) const noexcept {
        const auto id=Id(handle);if(id.index>=buffers.size()||!tracker.IsLive(id))return nullptr;
        const auto& slot=buffers[id.index];return slot.frameCount&&Same(slot.use,id)?&slot:nullptr;
    }
    const PipelineSlot* Find(GraphicsRHI::PipelineHandle handle) const noexcept {
        const auto id=Id(handle);if(id.index>=pipelines.size()||!tracker.IsLive(id))return nullptr;
        const auto& slot=pipelines[id.index];return slot.pipeline&&Same(slot.use,id)?&slot:nullptr;
    }
};
ForgeResourceRegistry::ForgeResourceRegistry(std::uint64_t epoch,GpuUseLimits limits):storage_(std::make_unique<Storage>(epoch,limits)){}
ForgeResourceRegistry::~ForgeResourceRegistry()=default;
Core::RuntimeResult ForgeResourceRegistry::Reserve(std::uint64_t bytes,GpuUseId& output) noexcept{return storage_->tracker.Reserve(bytes,output);}
GpuUseTracker& ForgeResourceRegistry::Usage() noexcept{return storage_->tracker;}
const GpuUseTracker& ForgeResourceRegistry::Usage() const noexcept{return storage_->tracker;}
std::uint64_t ForgeResourceRegistry::Epoch() const noexcept{return storage_->epoch;}
std::size_t ForgeResourceRegistry::MetadataBytes() const noexcept{return sizeof(Storage);}
GpuUseId ForgeResourceRegistry::Admission(GpuUseId use,bool uploading){
    if(!use.IsValid()&&!Reserve(0,use))return {};
    if(!storage_->tracker.Publish(use,uploading))return {};
    return use;
}
GraphicsRHI::BufferHandle ForgeResourceRegistry::AddBuffer(Buffer* native,GpuUseId use,bool uploading){
    if(!native)return {};use=Admission(use,uploading);if(!use.IsValid())return {};
    auto& slot=storage_->buffers[use.index];slot.frames[0]=native;slot.frameCount=1;slot.use=use;
    return {use.index,use.generation,use.epoch};
}
GraphicsRHI::BufferHandle ForgeResourceRegistry::AddUniformBuffer(Buffer* const (&frames)[kFramesInFlight],DescriptorSet* descriptors,std::size_t bytes,GpuUseId use){
    if(!frames[0]||!frames[1]||!bytes)return {};
    use=Admission(use);if(!use.IsValid())return {};
    auto& slot=storage_->buffers[use.index];for(std::uint32_t i=0;i<kFramesInFlight;++i)slot.frames[i]=frames[i];
    slot.frameCount=kFramesInFlight;slot.descriptorSet=descriptors;slot.byteSize=bytes;slot.writable=true;slot.use=use;
    slot.description={bytes,static_cast<std::uint32_t>(bytes),GraphicsRHI::BufferUsage::Uniform,GraphicsRHI::MemoryUsage::CpuToGpu};
    return {use.index,use.generation,use.epoch};
}
GraphicsRHI::PipelineHandle ForgeResourceRegistry::AddPipeline(Pipeline* pipeline,Shader* shader,GpuUseId use,GpuUseId layout){
    if(!pipeline||!shader)return {};
    if(layout.IsValid()&&!storage_->tracker.RetainNativeOwner(layout))return {};
    use=Admission(use);if(!use.IsValid()){if(layout.IsValid())(void)storage_->tracker.ReleaseNativeOwner(layout);return {};}
    storage_->pipelines[use.index]={pipeline,shader,use,layout};return {use.index,use.generation,use.epoch};
}
GpuUseId ForgeResourceRegistry::AddOpaque(void* value,NativeOpaqueKind kind,GpuUseId use,bool uploading){
    if(!value)return {};use=Admission(use,uploading);if(!use.IsValid())return {};
    storage_->opaque[use.index]={value,kind,use};return use;
}
void* ForgeResourceRegistry::ResolveOpaque(GpuUseId id,NativeOpaqueKind kind,bool live)const noexcept {
    if(id.index>=storage_->opaque.size()||(live&&!storage_->tracker.IsLive(id)))return nullptr;
    const auto& slot=storage_->opaque[id.index];return slot.value&&slot.kind==kind&&Same(slot.use,id)?slot.value:nullptr;
}
bool ForgeResourceRegistry::InvalidateOpaque(GpuUseId id,NativeOpaqueKind kind)noexcept{return ResolveOpaque(id,kind,false)&&storage_->tracker.Invalidate(id);}
GraphicsRHI::TextureHandle ForgeResourceRegistry::AddTexture(Texture* value,GpuUseId use,bool uploading){use=AddOpaque(value,NativeOpaqueKind::Texture,use,uploading);return use.IsValid()?GraphicsRHI::TextureHandle{use.index,use.generation,use.epoch}:GraphicsRHI::TextureHandle{};}
GraphicsRHI::SamplerHandle ForgeResourceRegistry::AddSampler(Sampler* value,GpuUseId use){use=AddOpaque(value,NativeOpaqueKind::Sampler,use);return use.IsValid()?GraphicsRHI::SamplerHandle{use.index,use.generation,use.epoch}:GraphicsRHI::SamplerHandle{};}
GraphicsRHI::BindingLayoutHandle ForgeResourceRegistry::AddLayout(NativeBindingLayout* value,GpuUseId use){use=AddOpaque(value,NativeOpaqueKind::Layout,use);return use.IsValid()?GraphicsRHI::BindingLayoutHandle{use.index,use.generation,use.epoch}:GraphicsRHI::BindingLayoutHandle{};}
GraphicsRHI::BindingSetHandle ForgeResourceRegistry::AddBindingSet(NativeBindingSet* value,GpuUseId use){use=AddOpaque(value,NativeOpaqueKind::BindingSet,use);return use.IsValid()?GraphicsRHI::BindingSetHandle{use.index,use.generation,use.epoch}:GraphicsRHI::BindingSetHandle{};}
Texture* ForgeResourceRegistry::Resolve(GraphicsRHI::TextureHandle handle)const noexcept{return static_cast<Texture*>(ResolveOpaque(Id(handle),NativeOpaqueKind::Texture));}
Sampler* ForgeResourceRegistry::Resolve(GraphicsRHI::SamplerHandle handle)const noexcept{return static_cast<Sampler*>(ResolveOpaque(Id(handle),NativeOpaqueKind::Sampler));}
NativeBindingLayout* ForgeResourceRegistry::Resolve(GraphicsRHI::BindingLayoutHandle handle)const noexcept{return static_cast<NativeBindingLayout*>(ResolveOpaque(Id(handle),NativeOpaqueKind::Layout));}
NativeBindingSet* ForgeResourceRegistry::Resolve(GraphicsRHI::BindingSetHandle handle)const noexcept{return static_cast<NativeBindingSet*>(ResolveOpaque(Id(handle),NativeOpaqueKind::BindingSet));}
NativeBindingLayout* ForgeResourceRegistry::RetainedLayout(GpuUseId id)const noexcept{return static_cast<NativeBindingLayout*>(ResolveOpaque(id,NativeOpaqueKind::Layout,false));}
GpuUseId ForgeResourceRegistry::PipelineLayout(GraphicsRHI::PipelineHandle handle)const noexcept{const auto* slot=storage_->Find(handle);return slot?slot->layout:GpuUseId{};}
void ForgeResourceRegistry::SetPipelineStride(GraphicsRHI::PipelineHandle handle,std::uint32_t stride)noexcept{if(storage_->Find(handle))storage_->pipelines[handle.Index()].stride=stride;}
std::uint32_t ForgeResourceRegistry::PipelineStride(GraphicsRHI::PipelineHandle handle)const noexcept{const auto* slot=storage_->Find(handle);return slot?slot->stride:0;}
void ForgeResourceRegistry::SetBufferDescription(GraphicsRHI::BufferHandle handle,const GraphicsRHI::BufferDesc& desc)noexcept{if(storage_->Find(handle))storage_->buffers[handle.Index()].description=desc;}
bool ForgeResourceRegistry::BufferDescription(GraphicsRHI::BufferHandle handle,GraphicsRHI::BufferDesc& out)const noexcept{const auto* slot=storage_->Find(handle);if(!slot)return false;out=slot->description;return true;}
Buffer* ForgeResourceRegistry::Resolve(GraphicsRHI::BufferHandle handle) const noexcept {const auto* slot=storage_->Find(handle);return slot?slot->frames[0]:nullptr;}
Pipeline* ForgeResourceRegistry::Resolve(GraphicsRHI::PipelineHandle handle) const noexcept {const auto* slot=storage_->Find(handle);return slot?slot->pipeline:nullptr;}
Buffer* ForgeResourceRegistry::ResolveUniform(GraphicsRHI::BufferHandle handle,std::uint32_t frame) const noexcept {const auto* slot=storage_->Find(handle);return slot&&slot->writable&&frame<slot->frameCount?slot->frames[frame]:nullptr;}
DescriptorSet* ForgeResourceRegistry::ResolveDescriptorSet(GraphicsRHI::BufferHandle handle) const noexcept {const auto* slot=storage_->Find(handle);return slot?slot->descriptorSet:nullptr;}
Core::RuntimeResult ForgeResourceRegistry::ValidateBufferUpdate(GraphicsRHI::BufferHandle handle,const void* data,std::size_t bytes) const noexcept {
    const auto* slot=storage_->Find(handle);return slot&&slot->writable&&data&&bytes==slot->byteSize?Core::RuntimeResult::Success():InvalidUpdate();
}
Core::RuntimeResult ForgeResourceRegistry::RecordUse(GraphicsRHI::BufferHandle handle) noexcept {return storage_->Find(handle)?storage_->tracker.RecordUse(Id(handle)):InvalidUse();}
Core::RuntimeResult ForgeResourceRegistry::RecordUse(GraphicsRHI::PipelineHandle handle) noexcept {return storage_->Find(handle)?storage_->tracker.RecordUse(Id(handle)):InvalidUse();}
Core::RuntimeResult ForgeResourceRegistry::RecordUse(GraphicsRHI::TextureHandle handle)noexcept{return Resolve(handle)?storage_->tracker.RecordUse(Id(handle)):InvalidUse();}
Core::RuntimeResult ForgeResourceRegistry::RecordUse(GraphicsRHI::SamplerHandle handle)noexcept{return Resolve(handle)?storage_->tracker.RecordUse(Id(handle)):InvalidUse();}
Core::RuntimeResult ForgeResourceRegistry::RecordUse(GraphicsRHI::BindingSetHandle handle)noexcept{return Resolve(handle)?storage_->tracker.RecordUse(Id(handle)):InvalidUse();}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::TextureHandle handle)noexcept{return InvalidateOpaque(Id(handle),NativeOpaqueKind::Texture);}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::SamplerHandle handle)noexcept{return InvalidateOpaque(Id(handle),NativeOpaqueKind::Sampler);}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::BindingLayoutHandle handle)noexcept{return InvalidateOpaque(Id(handle),NativeOpaqueKind::Layout);}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::BindingSetHandle handle)noexcept{return InvalidateOpaque(Id(handle),NativeOpaqueKind::BindingSet);}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::BufferHandle handle) noexcept {
    const auto id=Id(handle);return id.index<storage_->buffers.size()&&storage_->buffers[id.index].frameCount&&
        Same(storage_->buffers[id.index].use,id)&&storage_->tracker.Invalidate(id);
}
bool ForgeResourceRegistry::Invalidate(GraphicsRHI::PipelineHandle handle) noexcept {
    const auto id=Id(handle);return id.index<storage_->pipelines.size()&&storage_->pipelines[id.index].pipeline&&
        Same(storage_->pipelines[id.index].use,id)&&storage_->tracker.Invalidate(id);
}
bool ForgeResourceRegistry::TakeBuffer(std::uint32_t index,RemovedBuffer& out) noexcept {
    auto& slot=storage_->buffers[index];if(!slot.frameCount||!storage_->tracker.ReadyToReclaim(slot.use))return false;
    out={};out.frameCount=slot.frameCount;out.descriptorSet=slot.descriptorSet;
    for(std::uint32_t i=0;i<slot.frameCount;++i)out.frames[i]=slot.frames[i];
    (void)storage_->tracker.Reclaim(slot.use);slot={};return true;
}
bool ForgeResourceRegistry::TakePipeline(std::uint32_t index,RemovedPipeline& out) noexcept {
    auto& slot=storage_->pipelines[index];if(!slot.pipeline||!storage_->tracker.ReadyToReclaim(slot.use))return false;
    out={slot.pipeline,slot.shader,slot.layout};(void)storage_->tracker.Reclaim(slot.use);slot={};return true;
}
bool ForgeResourceRegistry::TakeRetiredBuffer(RemovedBuffer& output) noexcept {for(std::uint32_t i=0;i<storage_->buffers.size();++i)if(TakeBuffer(i,output))return true;return false;}
bool ForgeResourceRegistry::TakeRetiredPipeline(RemovedPipeline& output) noexcept {for(std::uint32_t i=0;i<storage_->pipelines.size();++i)if(TakePipeline(i,output))return true;return false;}
bool ForgeResourceRegistry::TakeRetiredOpaque(RemovedOpaque& out)noexcept{
    for(auto& slot:storage_->opaque)if(slot.value&&storage_->tracker.ReadyToReclaim(slot.use)){
        out={slot.kind,slot.value,slot.use};(void)storage_->tracker.Reclaim(slot.use);slot={};return true;
    }
    return false;
}
bool ForgeResourceRegistry::Remove(GraphicsRHI::BufferHandle handle,RemovedBuffer& output) noexcept {return Invalidate(handle)&&TakeBuffer(handle.Index(),output);}
Pipeline* ForgeResourceRegistry::Remove(GraphicsRHI::PipelineHandle handle,Shader*& shader) noexcept {
    shader=nullptr;RemovedPipeline removed;if(!Invalidate(handle)||!TakePipeline(handle.Index(),removed))return nullptr;
    shader=removed.shader;return removed.pipeline;
}
void ForgeResourceRegistry::Clear() noexcept {
    // Native storage must already have been reclaimed by the device. Never
    // reset generations/epochs or silently forget a pending native allocation.
}
} // namespace JetEngine::ForgeBackend::Private
