#include "ForgeBindingRegistry.h"
#include <algorithm>
namespace JetEngine::ForgeBackend::Private {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return GraphicsRHI::ContentFailure(code,"Graphics.Binding");}
template<class T>GpuUseId Id(T handle){return {handle.DeviceEpoch(),handle.Index(),handle.Generation()};}
DescriptorType Type(GraphicsRHI::BindingKind kind){
    return kind==GraphicsRHI::BindingKind::UniformBuffer?DESCRIPTOR_TYPE_UNIFORM_BUFFER:kind==GraphicsRHI::BindingKind::SampledTexture2D?DESCRIPTOR_TYPE_TEXTURE:DESCRIPTOR_TYPE_SAMPLER;
}
GpuUseId Resource(const GraphicsRHI::BindingValue& value){return value.kind==GraphicsRHI::BindingKind::UniformBuffer?Id(value.buffer):value.kind==GraphicsRHI::BindingKind::SampledTexture2D?Id(value.texture):Id(value.sampler);}
std::uint32_t RootIndex(const NativeBindingLayout& layout,std::uint32_t group){
#if defined(DIRECT3D12)
    if(group==0){bool view=false;for(std::uint32_t i=0;i<layout.count;++i)if(layout.bindings[i].group==0&&layout.bindings[i].kind!=GraphicsRHI::BindingKind::Sampler)view=true;return view?3:4;}
    return 3-group;
#else
    (void)layout;return group;
#endif
}
}
struct ForgeBindingRegistry::Storage final {std::array<NativeBindingLayout,64> layouts{};std::array<NativeBindingSet,256> sets{};};
ForgeBindingRegistry::ForgeBindingRegistry(Renderer* renderer,ForgeResourceRegistry& resources):storage_(std::make_unique<Storage>()),renderer_(renderer),resources_(resources){}
ForgeBindingRegistry::~ForgeBindingRegistry()=default;
std::size_t ForgeBindingRegistry::MetadataBytes()noexcept{return sizeof(Storage);}
Core::RuntimeResult ForgeBindingRegistry::CreateLayout(const GraphicsRHI::BindingLayoutDesc& desc,GraphicsRHI::BindingLayoutHandle& output){
    if(auto valid=GraphicsRHI::ValidateBindingLayout(desc);!valid)return valid;
    for(std::size_t i=0;i<desc.bindingCount;++i)if(desc.bindings[i].kind==GraphicsRHI::BindingKind::Sampler&&desc.bindings[i].group!=0)return Fail(Core::RuntimeResultCode::Unsupported);
    for(const auto& existing:storage_->layouts)if(existing.allocated&&existing.key==desc.key&&existing.version==desc.version){
        if(auto compatible=GraphicsRHI::ValidateShaderLayoutCompatibility(existing.Description(),desc);!compatible)return compatible;
    }
    NativeBindingLayout* layout=nullptr;for(auto& entry:storage_->layouts)if(!entry.allocated){layout=&entry;break;}
    if(!layout)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    GpuUseId use;if(auto reserved=resources_.Reserve(0,use);!reserved)return reserved;
    *layout={};layout->allocated=true;layout->use=use;layout->key=desc.key;layout->version=desc.version;layout->count=static_cast<std::uint32_t>(desc.bindingCount);
    std::copy(desc.bindings,desc.bindings+desc.bindingCount,layout->bindings.begin());
    std::sort(layout->bindings.begin(),layout->bindings.begin()+layout->count,[](const auto& a,const auto& b){return a.group<b.group||(a.group==b.group&&a.binding<b.binding);});
    std::uint32_t cursor=0;
    for(std::uint32_t group=0;group<4;++group){
        layout->offsets[group]=cursor;
        while(cursor<layout->count&&layout->bindings[cursor].group==group){
            const auto& binding=layout->bindings[cursor];auto& native=layout->descriptors[cursor];native.mType=Type(binding.kind);native.mCount=1;native.mOffset=binding.binding;
#if defined(VULKAN)
            if(binding.kind==GraphicsRHI::BindingKind::Sampler)native.mOffset+=200;
#endif
            IF_VALIDATE_DESCRIPTOR(native.pName="JetEngineBinding";)
#if defined(DIRECT3D12)
            IF_VALIDATE_DESCRIPTOR(native.mSetIndex=binding.kind==GraphicsRHI::BindingKind::Sampler?4:3-group;)
#else
            IF_VALIDATE_DESCRIPTOR(native.mSetIndex=group;)
#endif
            ++layout->counts[group];++cursor;
        }
#if defined(VULKAN)
        layout->layouts[group].pDescriptors=layout->descriptors.data()+layout->offsets[group];layout->layouts[group].mDescriptorCount=layout->counts[group];
#endif
    }
    const auto handle=resources_.AddLayout(layout,use);
    if(!handle.IsValid()){layout->allocated=false;(void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::CapacityExceeded);}
    output=handle;return Core::RuntimeResult::Success();
}
Core::RuntimeResult ForgeBindingRegistry::CreateSampler(const GraphicsRHI::SamplerDesc& desc,GraphicsRHI::SamplerHandle& output){
    if(desc.minFilter>GraphicsRHI::SamplerFilter::Linear||desc.magFilter>GraphicsRHI::SamplerFilter::Linear||desc.addressU>GraphicsRHI::SamplerAddress::Repeat||desc.addressV>GraphicsRHI::SamplerAddress::Repeat)return Fail(Core::RuntimeResultCode::InvalidArgument);
    GpuUseId use;if(auto reserved=resources_.Reserve(0,use);!reserved)return reserved;
    ::SamplerDesc native{};native.mMinFilter=desc.minFilter==GraphicsRHI::SamplerFilter::Linear?FILTER_LINEAR:FILTER_NEAREST;
    native.mMagFilter=desc.magFilter==GraphicsRHI::SamplerFilter::Linear?FILTER_LINEAR:FILTER_NEAREST;native.mMipMapMode=MIPMAP_MODE_LINEAR;
    native.mAddressU=desc.addressU==GraphicsRHI::SamplerAddress::Repeat?ADDRESS_MODE_REPEAT:ADDRESS_MODE_CLAMP_TO_EDGE;
    native.mAddressV=desc.addressV==GraphicsRHI::SamplerAddress::Repeat?ADDRESS_MODE_REPEAT:ADDRESS_MODE_CLAMP_TO_EDGE;native.mAddressW=ADDRESS_MODE_CLAMP_TO_EDGE;native.mMaxAnisotropy=1;
    Sampler* sampler=nullptr;addSampler(renderer_,&native,&sampler);
    const auto handle=sampler?resources_.AddSampler(sampler,use):GraphicsRHI::SamplerHandle{};
    if(!handle.IsValid()){if(sampler)removeSampler(renderer_,sampler);(void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::GraphicsFailure);}
    output=handle;return Core::RuntimeResult::Success();
}
Core::RuntimeResult ForgeBindingRegistry::CreateSet(const GraphicsRHI::BindingSetDesc& desc,GraphicsRHI::BindingSetHandle& output){
    auto* layout=resources_.Resolve(desc.layout);if(!layout)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(auto valid=GraphicsRHI::ValidateBindingValues(layout->Description(),desc);!valid)return valid;
    for(std::size_t i=0;i<desc.valueCount;++i){const auto& value=desc.values[i];
        if(value.kind==GraphicsRHI::BindingKind::UniformBuffer&&!resources_.ResolveUniform(value.buffer,0))return Fail(Core::RuntimeResultCode::InvalidArgument);
        if(value.kind==GraphicsRHI::BindingKind::SampledTexture2D&&!resources_.Resolve(value.texture))return Fail(Core::RuntimeResultCode::InvalidArgument);
        if(value.kind==GraphicsRHI::BindingKind::Sampler&&!resources_.Resolve(value.sampler))return Fail(Core::RuntimeResultCode::InvalidArgument);
    }
    NativeBindingSet* set=nullptr;for(auto& entry:storage_->sets)if(!entry.allocated){set=&entry;break;}
    if(!set)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    GpuUseId use;if(auto reserved=resources_.Reserve(0,use);!reserved)return reserved;
    *set={};set->allocated=true;set->use=use;set->layout=layout;set->count=static_cast<std::uint32_t>(desc.valueCount);
    std::copy(desc.values,desc.values+desc.valueCount,set->values.begin());
    auto retain=[&](GpuUseId id){auto result=resources_.Usage().RetainNativeOwner(id);if(result)set->owners[set->ownerCount++]=id;return result;};
    auto held=retain(layout->use);
    for(std::uint32_t i=0;held&&i<set->count;++i)held=retain(Resource(set->values[i]));
    if(!held){Release(set);(void)resources_.Usage().CancelReservation(use);return held;}
    for(std::uint32_t group=0;group<4;++group){
        if(!layout->counts[group])continue;
        DescriptorSetDesc native{};native.mIndex=RootIndex(*layout,group);native.mMaxSets=kFramesInFlight;
        native.mDescriptorCount=layout->counts[group];native.pDescriptors=layout->descriptors.data()+layout->offsets[group];
        addDescriptorSet(renderer_,&native,&set->groups[group]);
        if(!set->groups[group]){Release(set);(void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::GraphicsFailure);}
        for(std::uint32_t frame=0;frame<kFramesInFlight;++frame)for(std::uint32_t index=0;index<layout->counts[group];++index){
            const auto& binding=layout->bindings[layout->offsets[group]+index];const GraphicsRHI::BindingValue* value=nullptr;
            for(std::uint32_t i=0;i<set->count;++i)if(set->values[i].group==group&&set->values[i].binding==binding.binding)value=&set->values[i];
            DescriptorData data{};data.mIndex=index;data.mCount=1;
            Buffer* buffer=nullptr;Texture* texture=nullptr;Sampler* sampler=nullptr;
            if(binding.kind==GraphicsRHI::BindingKind::UniformBuffer){buffer=resources_.ResolveUniform(value->buffer,frame);data.ppBuffers=&buffer;}
            else if(binding.kind==GraphicsRHI::BindingKind::SampledTexture2D){texture=resources_.Resolve(value->texture);data.ppTextures=&texture;}
            else {sampler=resources_.Resolve(value->sampler);data.ppSamplers=&sampler;}
            updateDescriptorSet(renderer_,frame,set->groups[group],1,&data);
        }
    }
    const auto handle=resources_.AddBindingSet(set,use);
    if(!handle.IsValid()){Release(set);(void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::CapacityExceeded);}
    output=handle;return Core::RuntimeResult::Success();
}
Core::RuntimeResult ForgeBindingRegistry::Bind(Cmd* command,std::uint32_t frame,GpuUseId pipelineLayout,GraphicsRHI::BindingSetHandle handle){
    auto* set=resources_.Resolve(handle);auto* layout=resources_.RetainedLayout(pipelineLayout);
    if(!command||!set||!layout||frame>=kFramesInFlight)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(auto compatible=GraphicsRHI::ValidateShaderLayoutCompatibility(layout->Description(),set->layout->Description());!compatible)return compatible;
    if(auto pinned=resources_.RecordUse(handle);!pinned)return pinned;
    for(std::uint32_t i=0;i<set->count;++i){const auto& value=set->values[i];auto pinned=Core::RuntimeResult::Success();
        if(value.kind==GraphicsRHI::BindingKind::UniformBuffer)pinned=resources_.RecordUse(value.buffer);
        else if(value.kind==GraphicsRHI::BindingKind::SampledTexture2D)pinned=resources_.RecordUse(value.texture);
        else pinned=resources_.RecordUse(value.sampler);
        if(!pinned)return pinned;
    }
    for(auto* group:set->groups)if(group)cmdBindDescriptorSet(command,frame,group);
    return Core::RuntimeResult::Success();
}
void ForgeBindingRegistry::Release(NativeBindingSet* set)noexcept{
    for(auto*& group:set->groups)if(group){removeDescriptorSet(renderer_,group);group=nullptr;}
    for(std::uint32_t i=0;i<set->ownerCount;++i)(void)resources_.Usage().ReleaseNativeOwner(set->owners[i]);
    *set={};
}
void ForgeBindingRegistry::Release(NativeBindingLayout* layout)noexcept{*layout={};}
}
