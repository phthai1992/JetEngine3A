#include "ForgeUploadService.h"
#include "Common_3/Resources/ResourceLoader/Interfaces/IResourceLoader.h"
#include <algorithm>
#include <cstring>
#include <exception>

// Exact pinned graphics allocation interfaces, confined to this translator.
extern "C" void getBufferSizeAlign(Renderer*,const BufferDesc*,ResourceSizeAlign*);
extern "C" void getTextureSizeAlign(Renderer*,const TextureDesc*,ResourceSizeAlign*);
extern "C" void addBuffer(Renderer*,const BufferDesc*,Buffer**);
extern "C" void removeBuffer(Renderer*,Buffer*);
extern "C" void addTexture(Renderer*,const TextureDesc*,Texture**);
extern "C" void removeTexture(Renderer*,Texture*);

namespace JetEngine::ForgeBackend::Private {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return GraphicsRHI::ContentFailure(code,"Graphics.Upload");}
GpuUseId Id(GraphicsRHI::BufferHandle h){return {h.DeviceEpoch(),h.Index(),h.Generation()};}
TinyImageFormat Format(GraphicsRHI::GraphicsFormat format){return format==GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb?TinyImageFormat_R8G8B8A8_SRGB:TinyImageFormat_R8G8B8A8_UNORM;}
}
ForgeUploadService::ForgeUploadService(ForgeResourceRegistry& resources,GpuUseLimits limits,GpuUploadLimits uploads):resources_(resources),limits_(limits),uploads_(resources.Epoch(),uploads){}
Core::RuntimeResult ForgeUploadService::Initialize(Renderer* renderer,Queue* queue){
    if(initialized_||!renderer||!queue)return Fail(Core::RuntimeResultCode::InvalidTransition);
    renderer_=renderer;queue_=queue;
    GpuCmdRingDesc desc{};desc.pQueue=queue;desc.mPoolCount=kFramesInFlight;desc.mCmdPerPoolCount=1;desc.mAddSyncPrimitives=true;
    initGpuCmdRing(renderer,&desc,&ring_);initialized_=true;
    for(auto& staging:staging_){
        ::BufferDesc buffer{};buffer.mSize=limits_.uploadBytesPerFrame;buffer.mMemoryUsage=RESOURCE_MEMORY_USAGE_CPU_TO_GPU;
        buffer.mStartState=RESOURCE_STATE_GENERIC_READ;buffer.mFlags=static_cast<BufferCreationFlags>(BUFFER_CREATION_FLAG_OWN_MEMORY_BIT|BUFFER_CREATION_FLAG_PERSISTENT_MAP_BIT);
        ResourceSizeAlign size{};getBufferSizeAlign(renderer,&buffer,&size);
        if(!size.mSize)return Fail(Core::RuntimeResultCode::GraphicsFailure);
        auto reserved=resources_.Reserve(size.mSize,staging.use);if(!reserved)return reserved;
        addBuffer(renderer,&buffer,&staging.buffer);
        if(!staging.buffer){(void)resources_.Usage().CancelReservation(staging.use);staging.use={};return Fail(Core::RuntimeResultCode::GraphicsFailure);}
        staging.bytes=size.mSize;
        if(!resources_.Usage().Publish(staging.use))return Fail(Core::RuntimeResultCode::GraphicsFailure);
        if(!staging.buffer->pCpuMappedAddress)return Fail(Core::RuntimeResultCode::Unsupported);
    }
    return Core::RuntimeResult::Success();
}
void ForgeUploadService::ShutdownAfterIdle()noexcept{
    uploads_.FailAll();
    for(auto& staging:staging_)if(staging.buffer){
        (void)resources_.Usage().Invalidate(staging.use);
        if(!resources_.Usage().ReadyToReclaim(staging.use))std::terminate();
        removeBuffer(renderer_,staging.buffer);(void)resources_.Usage().Reclaim(staging.use);staging={};
    }
    if(initialized_){exitGpuCmdRing(renderer_,&ring_);initialized_=false;}
}
Core::RuntimeResult ForgeUploadService::CreateBuffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t bytes,GraphicsRHI::BufferHandle& output,GraphicsRHI::UploadTicket& ticket){
    if(!initialized_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(!desc.IsValid()||!data||bytes!=desc.byteSize)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(desc.usage!=GraphicsRHI::BufferUsage::Vertex&&desc.usage!=GraphicsRHI::BufferUsage::Index)return Fail(Core::RuntimeResultCode::Unsupported);
    if(desc.memoryUsage!=GraphicsRHI::MemoryUsage::GpuOnly||(desc.usage==GraphicsRHI::BufferUsage::Index&&desc.stride!=2&&desc.stride!=4))return Fail(Core::RuntimeResultCode::Unsupported);
    if(desc.byteSize>limits_.allocationBytes||desc.byteSize>UINT64_MAX-3)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    ::BufferDesc native{};native.mSize=(desc.byteSize+3)&~std::uint64_t(3);native.mMemoryUsage=RESOURCE_MEMORY_USAGE_GPU_ONLY;
    native.mDescriptors=desc.usage==GraphicsRHI::BufferUsage::Index?DESCRIPTOR_TYPE_INDEX_BUFFER:DESCRIPTOR_TYPE_VERTEX_BUFFER;
    native.mFlags=BUFFER_CREATION_FLAG_OWN_MEMORY_BIT;native.mStartState=RESOURCE_STATE_COPY_DEST;
    ResourceSizeAlign allocation{};getBufferSizeAlign(renderer_,&native,&allocation);
    if(!allocation.mSize||allocation.mSize>limits_.retirementBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    GpuUseId use;auto result=resources_.Reserve(allocation.mSize,use);if(!result)return result;
    GraphicsRHI::UploadTicket pending;result=uploads_.Buffer(desc,data,bytes,use,pending);
    if(!result){(void)resources_.Usage().CancelReservation(use);return result;}
    Buffer* buffer=nullptr;addBuffer(renderer_,&native,&buffer);
    const auto created=buffer?resources_.AddBuffer(buffer,use,true):GraphicsRHI::BufferHandle{};
    if(!created.IsValid()){
        if(buffer)removeBuffer(renderer_,buffer);(void)uploads_.Cancel(pending);(void)uploads_.Release(pending);
        (void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::GraphicsFailure);
    }
    resources_.SetBufferDescription(created,desc);output=created;ticket=pending;return Core::RuntimeResult::Success();
}
Core::RuntimeResult ForgeUploadService::CreateTexture(const GraphicsRHI::Texture2DDesc& desc,const GraphicsRHI::TextureMipData* mips,std::size_t count,GraphicsRHI::TextureHandle& output,GraphicsRHI::UploadTicket& ticket){
    if(!initialized_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(!desc.width||!desc.height||!desc.mipCount||!mips||count!=desc.mipCount)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(desc.width>4096||desc.height>4096||desc.mipCount>16||(desc.format!=GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm&&desc.format!=GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb))return Fail(Core::RuntimeResultCode::Unsupported);
    std::uint32_t full=1;for(auto size=std::max(desc.width,desc.height);size>1;size>>=1)++full;
    if(desc.mipCount>full)return Fail(Core::RuntimeResultCode::InvalidArgument);
    for(std::uint32_t mip=0;mip<count;++mip){const auto width=std::max(1U,desc.width>>mip),height=std::max(1U,desc.height>>mip);
        if(!mips[mip].data||mips[mip].rowBytes<std::uint64_t(width)*4||mips[mip].byteSize!=std::uint64_t(mips[mip].rowBytes)*height)return Fail(Core::RuntimeResultCode::InvalidArgument);
    }
    ::TextureDesc native{};native.mWidth=desc.width;native.mHeight=desc.height;native.mDepth=1;native.mArraySize=1;
    native.mMipLevels=desc.mipCount;native.mSampleCount=SAMPLE_COUNT_1;native.mFormat=Format(desc.format);
    native.mDescriptors=DESCRIPTOR_TYPE_TEXTURE;native.mFlags=TEXTURE_CREATION_FLAG_OWN_MEMORY_BIT;native.mStartState=RESOURCE_STATE_COPY_DEST;
    ResourceSizeAlign allocation{};getTextureSizeAlign(renderer_,&native,&allocation);
    if(!allocation.mSize||allocation.mSize>limits_.retirementBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    GpuUseId use;auto result=resources_.Reserve(allocation.mSize,use);if(!result)return result;
    GraphicsRHI::UploadTicket pending;result=uploads_.Texture(desc,mips,count,use,pending);
    if(!result){(void)resources_.Usage().CancelReservation(use);return result;}
    Texture* texture=nullptr;addTexture(renderer_,&native,&texture);
    const auto created=texture?resources_.AddTexture(texture,use,true):GraphicsRHI::TextureHandle{};
    if(!created.IsValid()){
        if(texture)removeTexture(renderer_,texture);(void)uploads_.Cancel(pending);(void)uploads_.Release(pending);
        (void)resources_.Usage().CancelReservation(use);return Fail(Core::RuntimeResultCode::GraphicsFailure);
    }
    output=created;ticket=pending;return Core::RuntimeResult::Success();
}
Core::RuntimeResult ForgeUploadService::NativeError(const char* stage,NativeGpuResult failure){
    failure_=failure;resources_.Usage().SubmissionFailed();uploads_.FailAll();
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure,stage,"Checked native upload operation failed.");
}
NativeGpuResult ForgeUploadService::PollCompletions(){
    if(!initialized_)return {NativeGpuStatus::Success,0};
    for(std::uint32_t slot=0;slot<kFramesInFlight;++slot){
        if(!serials_[slot]||serials_[slot]<=resources_.Usage().CompletedSerial())continue;
        const auto checked=NativeFence(renderer_,ring_.pFences[slot][0],false);
        if(checked.status==NativeGpuStatus::Pending)continue;
        if(!checked){failure_=checked;return checked;}
        if(!resources_.Usage().ObserveCompletion(serials_[slot])){failure_={NativeGpuStatus::Failure,0};return failure_;}
    }
    uploads_.Observe(resources_.Usage());return {NativeGpuStatus::Success,0};
}
void ForgeUploadService::ObserveIdle()noexcept{uploads_.Observe(resources_.Usage());}
bool ForgeUploadService::Record(Cmd* command,Buffer* staging,const UploadCopyPlan& plan){
    if(plan.kind==UploadResourceKind::Buffer){
        const GraphicsRHI::BufferHandle handle{plan.resource.index,plan.resource.generation,plan.resource.epoch};
        auto* buffer=resources_.Resolve(handle);if(!buffer)return false;
#if defined(VULKAN)
        VkBufferCopy copy{plan.stagingOffset,plan.destinationOffset,plan.stagedBytes};
        vkCmdCopyBuffer(command->mVk.pCmdBuf,staging->mVk.pBuffer,buffer->mVk.pBuffer,1,&copy);
#else
        command->mDx.pCmdList->CopyBufferRegion(buffer->mDx.pResource,plan.destinationOffset,staging->mDx.pResource,plan.stagingOffset,plan.stagedBytes);
#endif
        if(plan.last){GraphicsRHI::BufferDesc desc;resources_.BufferDescription(handle,desc);
            BufferBarrier barrier={buffer,RESOURCE_STATE_COPY_DEST,desc.usage==GraphicsRHI::BufferUsage::Index?RESOURCE_STATE_INDEX_BUFFER:RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER};
            cmdResourceBarrier(command,1,&barrier,0,nullptr,0,nullptr);}
    }else{
        auto* texture=resources_.Resolve(GraphicsRHI::TextureHandle{plan.resource.index,plan.resource.generation,plan.resource.epoch});if(!texture)return false;
#if defined(VULKAN)
        if(plan.first){TextureBarrier barrier={texture,RESOURCE_STATE_UNDEFINED,RESOURCE_STATE_COPY_DEST};cmdResourceBarrier(command,0,nullptr,1,&barrier,0,nullptr);}
        VkBufferImageCopy copy{};copy.bufferOffset=plan.stagingOffset;copy.bufferRowLength=plan.stagingRowBytes/4;copy.bufferImageHeight=plan.rows;
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,plan.mip,0,1};copy.imageOffset={0,static_cast<std::int32_t>(plan.row),0};copy.imageExtent={plan.width,plan.rows,1};
        vkCmdCopyBufferToImage(command->mVk.pCmdBuf,staging->mVk.pBuffer,texture->mVk.pImage,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
#else
        D3D12_TEXTURE_COPY_LOCATION source{};source.pResource=staging->mDx.pResource;source.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        D3D12_RESOURCE_DESC image{};image=texture->mDx.pResource->GetDesc();
        source.PlacedFootprint.Offset=plan.stagingOffset;source.PlacedFootprint.Footprint={image.Format,plan.width,plan.rows,1,plan.stagingRowBytes};
        D3D12_TEXTURE_COPY_LOCATION destination{};destination.pResource=texture->mDx.pResource;destination.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;destination.SubresourceIndex=plan.mip;
        command->mDx.pCmdList->CopyTextureRegion(&destination,0,plan.row,0,&source,nullptr);
#endif
        if(plan.last){TextureBarrier barrier={texture,RESOURCE_STATE_COPY_DEST,RESOURCE_STATE_SHADER_RESOURCE};cmdResourceBarrier(command,0,nullptr,1,&barrier,0,nullptr);}
    }
    return true;
}
Core::RuntimeResult ForgeUploadService::PumpForFrame(){
    if(!initialized_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(auto begin=resources_.Usage().BeginRecording(true);!begin)return begin;
    if(!uploads_.HasUnsubmitted()){resources_.Usage().DiscardRecording();return Core::RuntimeResult::Success();}
    auto ring=getNextGpuCmdRingElement(&ring_,true,1);const auto slot=ring_.mPoolIndex;
    const auto waited=NativeFence(renderer_,ring.pFence,true);if(!waited)return NativeError("Graphics.UploadFence",waited);
    if(serials_[slot]&&!resources_.Usage().ObserveCompletion(serials_[slot]))return NativeError("Graphics.UploadSerial",{NativeGpuStatus::Failure,0});
    uploads_.Observe(resources_.Usage());
    std::array<UploadCopyPlan,64> plans{};std::size_t count=0;std::uint64_t visited=0,used=0;
#if defined(VULKAN)
    constexpr std::uint64_t offsetAlignment=4,rowAlignment=4;
#else
    constexpr std::uint64_t offsetAlignment=D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT,rowAlignment=D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
#endif
    UploadCopyPlan plan;
    while(count<plans.size()&&uploads_.Next(visited,limits_.uploadBytesPerFrame-used,used,offsetAlignment,rowAlignment,plan)){
        auto pinned=resources_.Usage().RecordUse(plan.resource,true);
        if(!pinned){if(pinned.Code()!=Core::RuntimeResultCode::CapacityExceeded)uploads_.CancelResource(plan.resource);continue;}
        if(!resources_.Usage().AdmitUploadBytes(plan.admittedBytes))return NativeError("Graphics.UploadBudget",{NativeGpuStatus::Failure,0});
        if(plan.last&&!resources_.Usage().FinishUpload(plan.resource))return NativeError("Graphics.UploadFinish",{NativeGpuStatus::Failure,0});
        plans[count++]=plan;used+=plan.admittedBytes;
    }
    if(!count){resources_.Usage().DiscardRecording();return Core::RuntimeResult::Success();}
    BufferUpdateDesc update{staging_[slot].buffer};update.mSize=used;beginUpdateResource(&update);
    if(!update.pMappedData)return NativeError("Graphics.UploadMap",{NativeGpuStatus::Failure,0});
    std::memset(update.pMappedData,0,static_cast<std::size_t>(used));
    for(std::size_t i=0;i<count;++i){const auto& copy=plans[i];auto* destination=static_cast<std::uint8_t*>(update.pMappedData)+copy.stagingOffset;
        if(copy.kind==UploadResourceKind::Buffer)std::memcpy(destination,copy.source,static_cast<std::size_t>(copy.stagedBytes));
        else for(std::uint32_t row=0;row<copy.rows;++row)std::memcpy(destination+std::uint64_t(row)*copy.stagingRowBytes,copy.source+std::uint64_t(row)*copy.rowBytes,copy.rowBytes);
    }
    endUpdateResource(&update);resetCmdPool(renderer_,ring.pCmdPool);auto* command=ring.pCmds[0];beginCmd(command);
    for(std::size_t i=0;i<count;++i)if(!Record(command,staging_[slot].buffer,plans[i]))return NativeError("Graphics.UploadRecord",{NativeGpuStatus::Failure,0});
    endCmd(command);const auto submitted=NativeSubmit(queue_,command,ring.pFence,nullptr,nullptr);
    if(!submitted)return NativeError("Graphics.UploadSubmit",submitted);
    std::uint64_t serial=0;if(!resources_.Usage().SubmitConfirmed(serial))return NativeError("Graphics.UploadSerial",{NativeGpuStatus::Failure,0});
    serials_[slot]=serial;
    for(std::size_t i=0;i<count;++i)if(!uploads_.Commit(plans[i]))return NativeError("Graphics.UploadCommit",{NativeGpuStatus::Failure,0});
    return Core::RuntimeResult::Success();
}
}
