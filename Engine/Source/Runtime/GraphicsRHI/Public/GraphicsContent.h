#pragma once
#include "GraphicsTypes.h"
#include "RuntimeResult.h"

namespace JetEngine::GraphicsRHI {
enum class IndexFormat : std::uint8_t { UInt16,UInt32 };
enum class ShaderStages : std::uint8_t { None=0,Vertex=1,Fragment=2,VertexAndFragment=3 };
enum class BindingKind : std::uint8_t { UniformBuffer,SampledTexture2D,Sampler };
struct BindingDesc final {
    std::uint32_t group=0,binding=0,count=1;
    BindingKind kind=BindingKind::UniformBuffer;
    ShaderStages stages=ShaderStages::Vertex;
};
struct BindingLayoutDesc final {
    std::uint64_t key=0;
    std::uint32_t version=1;
    const BindingDesc* bindings=nullptr;
    std::size_t bindingCount=0;
};
struct BindingValue final {
    std::uint32_t group=0,binding=0;
    BindingKind kind=BindingKind::UniformBuffer;
    BufferHandle buffer;TextureHandle texture;SamplerHandle sampler;
};
struct BindingSetDesc final {
    BindingLayoutHandle layout;
    const BindingValue* values=nullptr;
    std::size_t valueCount=0;
};
struct TextureMipData final { const void* data=nullptr;std::size_t byteSize=0;std::uint32_t rowBytes=0; };
struct Texture2DDesc final {
    std::uint32_t width=0,height=0,mipCount=1;
    GraphicsFormat format=GraphicsFormat::R8G8B8A8Unorm;
};
enum class SamplerFilter : std::uint8_t { Nearest,Linear };
enum class SamplerAddress : std::uint8_t { Clamp,Repeat };
struct SamplerDesc final {
    SamplerFilter minFilter=SamplerFilter::Linear,magFilter=SamplerFilter::Linear;
    SamplerAddress addressU=SamplerAddress::Repeat,addressV=SamplerAddress::Repeat;
};
struct UploadTicket final {
    std::uint64_t deviceEpoch=0,serial=0;
    [[nodiscard]] bool IsValid() const noexcept { return deviceEpoch!=0 && serial!=0; }
};
enum class UploadState : std::uint8_t { Pending,Completed,Failed,Cancelled };
struct UploadStatus final { UploadState state=UploadState::Pending;Core::RuntimeResult result=Core::RuntimeResult::Success(); };
struct GraphicsCapabilities final {
    bool indexedDraws=false,texturesRGBA8=false,samplers=false,bindingSets=false,trackedUploads=false;
    std::uint64_t uniformAlignment=0,uploadAlignment=0,maxUniformBytes=0,maxUploadBytes=0;
    std::uint32_t bindingGroupsMask=0,samplerGroupsMask=0,maxBindingsPerGroup=0,maxTextureDimension=0;
};
enum class DeviceHealth : std::uint8_t { Unknown,Ready,Lost,Failed };
struct GraphicsResourceStats final {
    std::uint64_t allocatedBytes=0,residentBytes=0,uploadingBytes=0,retiringBytes=0,reservedBytes=0;
    std::uint64_t peakAllocatedBytes=0,peakRetiringBytes=0,uploadBytesThisFrame=0;
    std::uint64_t cpuUploadCopyBytes=0,peakCpuUploadCopyBytes=0,cpuMappedStagingBytes=0,metadataBytes=0;
    std::uint64_t submittedSerial=0,completedSerial=0;
    std::uint32_t resources=0,pendingUploads=0;
};
inline Core::RuntimeResult ContentFailure(Core::RuntimeResultCode code,const char* stage) {
    return Core::RuntimeResult::Failure(code,stage,"Graphics content operation rejected.",Core::RuntimeResultSeverity::Recoverable);
}
inline Core::RuntimeResult ValidateBindingLayout(const BindingLayoutDesc& layout) {
    using Code=Core::RuntimeResultCode;
    if(!layout.key || !layout.version || !layout.bindings || !layout.bindingCount){return ContentFailure(Code::InvalidArgument,"Graphics.BindingLayout");}
    if(layout.version!=1){return ContentFailure(Code::Unsupported,"Graphics.BindingLayout");}
    if(layout.bindingCount>32){return ContentFailure(Code::Unsupported,"Graphics.BindingLayout");}
    for(std::size_t index=0;index<layout.bindingCount;++index){
        const auto& binding=layout.bindings[index];
        if(binding.group>3 || binding.binding>31 || binding.count==0 ||
            binding.kind>BindingKind::Sampler || binding.stages==ShaderStages::None || binding.stages>ShaderStages::VertexAndFragment){
            return ContentFailure(Code::InvalidArgument,"Graphics.BindingLayout");
        }
        if(binding.count!=1){return ContentFailure(Code::Unsupported,"Graphics.BindingLayout");}
        for(std::size_t previous=0;previous<index;++previous){
            if(layout.bindings[previous].group==binding.group && layout.bindings[previous].binding==binding.binding){return ContentFailure(Code::InvalidArgument,"Graphics.BindingLayout");}
        }
    }
    return Core::RuntimeResult::Success();
}
inline Core::RuntimeResult ValidateBindingValues(const BindingLayoutDesc& layout,const BindingSetDesc& set){
    using Code=Core::RuntimeResultCode;
    if(auto valid=ValidateBindingLayout(layout);!valid)return valid;
    if(!set.layout.IsValid()||!set.values||set.valueCount!=layout.bindingCount)return ContentFailure(Code::InvalidArgument,"Graphics.BindingSet");
    for(std::size_t i=0;i<set.valueCount;++i){
        const auto& value=set.values[i];const BindingDesc* expected=nullptr;
        for(std::size_t j=0;j<layout.bindingCount;++j)if(layout.bindings[j].group==value.group&&layout.bindings[j].binding==value.binding)expected=&layout.bindings[j];
        if(!expected||expected->kind!=value.kind)return ContentFailure(Code::InvalidArgument,"Graphics.BindingSet");
        for(std::size_t j=0;j<i;++j)if(set.values[j].group==value.group&&set.values[j].binding==value.binding)return ContentFailure(Code::InvalidArgument,"Graphics.BindingSet");
        const auto epoch=value.kind==BindingKind::UniformBuffer?value.buffer.DeviceEpoch():value.kind==BindingKind::SampledTexture2D?value.texture.DeviceEpoch():value.sampler.DeviceEpoch();
        const bool valid=value.kind==BindingKind::UniformBuffer?value.buffer.IsValid():value.kind==BindingKind::SampledTexture2D?value.texture.IsValid():value.sampler.IsValid();
        if(!valid||epoch!=set.layout.DeviceEpoch())return ContentFailure(Code::InvalidArgument,"Graphics.BindingSet");
    }
    return Core::RuntimeResult::Success();
}
inline Core::RuntimeResult ValidateShaderLayoutCompatibility(const BindingLayoutDesc& layout,const BindingLayoutDesc& shader){
    if(auto valid=ValidateBindingLayout(layout);!valid)return valid;
    if(auto valid=ValidateBindingLayout(shader);!valid)return valid;
    if(layout.key!=shader.key||layout.version!=shader.version||layout.bindingCount!=shader.bindingCount)
        return ContentFailure(Core::RuntimeResultCode::DataInvalid,"Graphics.ShaderLayout");
    for(std::size_t i=0;i<layout.bindingCount;++i){
        const auto& expected=layout.bindings[i];bool found=false;
        for(std::size_t j=0;j<shader.bindingCount;++j){const auto& actual=shader.bindings[j];
            if(expected.group==actual.group&&expected.binding==actual.binding&&expected.kind==actual.kind&&expected.count==actual.count&&expected.stages==actual.stages)found=true;
        }
        if(!found)return ContentFailure(Core::RuntimeResultCode::DataInvalid,"Graphics.ShaderLayout");
    }
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::GraphicsRHI
