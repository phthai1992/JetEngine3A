#include "GpuUploadQueue.h"
#include <algorithm>
#include <cstring>

namespace JetEngine::ForgeBackend::Private {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return GraphicsRHI::ContentFailure(code,"Graphics.Upload");}
bool Same(GpuUseId a,GpuUseId b){return a.epoch==b.epoch&&a.index==b.index&&a.generation==b.generation;}
std::uint64_t Align(std::uint64_t value,std::uint64_t alignment){return alignment&&value<=UINT64_MAX-(alignment-1)?((value+alignment-1)/alignment)*alignment:0;}
}
GpuUploadQueue::GpuUploadQueue(std::uint64_t epoch,GpuUploadLimits limits)noexcept:limits_(limits),epoch_(epoch){valid_=epoch&&limits.copyBytes&&limits.tickets&&limits.tickets<=jobs_.size()&&limits.maxTicket&&limits.maxTextureDimension&&limits.maxTextureDimension<=16384;}
GpuUploadQueue::Job* GpuUploadQueue::Find(GraphicsRHI::UploadTicket ticket)noexcept {
    if(ticket.deviceEpoch!=epoch_||!ticket.IsValid())return nullptr;
    for(auto& job:jobs_)if(job.state!=State::Free&&job.ticket==ticket.serial)return &job;return nullptr;
}
const GpuUploadQueue::Job* GpuUploadQueue::Find(GraphicsRHI::UploadTicket ticket)const noexcept{return const_cast<GpuUploadQueue*>(this)->Find(ticket);}
Core::RuntimeResult GpuUploadQueue::Begin(std::uint64_t bytes,GpuUseId resource,Job*& output){
    if(!valid_)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(resource.epoch!=epoch_||!resource.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);
    const auto reserved=UploadMemoryBlock::Reservation(bytes);
    if(!reserved||reserved>limits_.copyBytes-stats_.copyBytes||stats_.tickets>=limits_.tickets||issuer_>=limits_.maxTicket)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    Job* empty=nullptr;for(std::uint32_t i=0;i<limits_.tickets;++i)if(jobs_[i].state==State::Free){empty=&jobs_[i];break;}
    if(!empty)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    stats_.copyBytes+=reserved;
    if(!empty->copy.Allocate(reserved)){stats_.copyBytes-=reserved;return Fail(Core::RuntimeResultCode::CapacityExceeded);}
    stats_.peakCopyBytes=std::max(stats_.peakCopyBytes,stats_.copyBytes);
    empty->resource=resource;empty->ticket=++issuer_;empty->offset=0;empty->total=bytes;empty->state=State::Pending;
    ++stats_.tickets;++stats_.pending;output=empty;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUploadQueue::Buffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t bytes,GpuUseId resource,GraphicsRHI::UploadTicket& output){
    if(!desc.IsValid()||!data||bytes!=desc.byteSize)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(desc.memoryUsage!=GraphicsRHI::MemoryUsage::GpuOnly||(desc.usage!=GraphicsRHI::BufferUsage::Vertex&&desc.usage!=GraphicsRHI::BufferUsage::Index))return Fail(Core::RuntimeResultCode::Unsupported);
    if(desc.usage==GraphicsRHI::BufferUsage::Index&&desc.stride!=2&&desc.stride!=4)return Fail(Core::RuntimeResultCode::Unsupported);
    const auto padded=Align(bytes,4);if(!padded)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    Job* job=nullptr;auto result=Begin(padded,resource,job);if(!result)return result;
    job->kind=UploadResourceKind::Buffer;job->texture={};job->mipOffsets={};std::memcpy(job->copy.Data(),data,bytes);
    output={epoch_,job->ticket};return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUploadQueue::Texture(const GraphicsRHI::Texture2DDesc& desc,const GraphicsRHI::TextureMipData* mips,std::size_t count,GpuUseId resource,GraphicsRHI::UploadTicket& output){
    if(!desc.width||!desc.height||!desc.mipCount||!mips||count!=desc.mipCount)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(desc.width>limits_.maxTextureDimension||desc.height>limits_.maxTextureDimension||desc.mipCount>16||
       (desc.format!=GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm&&desc.format!=GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb))return Fail(Core::RuntimeResultCode::Unsupported);
    std::uint32_t full=1;for(auto size=std::max(desc.width,desc.height);size>1;size>>=1)++full;
    if(desc.mipCount>full)return Fail(Core::RuntimeResultCode::InvalidArgument);
    std::array<std::uint64_t,16> offsets{};std::uint64_t bytes=0;
    for(std::uint32_t mip=0;mip<count;++mip){
        const auto width=std::max(1U,desc.width>>mip),height=std::max(1U,desc.height>>mip);
        const std::uint64_t row=std::uint64_t(width)*4;
        if(!mips[mip].data||mips[mip].rowBytes<row||mips[mip].byteSize!=std::uint64_t(mips[mip].rowBytes)*height)return Fail(Core::RuntimeResultCode::InvalidArgument);
        offsets[mip]=bytes;if(row*height>UINT64_MAX-bytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);bytes+=row*height;
    }
    Job* job=nullptr;auto result=Begin(bytes,resource,job);if(!result)return result;
    job->kind=UploadResourceKind::Texture;job->texture=desc;job->mipOffsets=offsets;
    for(std::uint32_t mip=0;mip<count;++mip){
        const auto width=std::max(1U,desc.width>>mip),height=std::max(1U,desc.height>>mip);
        for(std::uint32_t row=0;row<height;++row)std::memcpy(job->copy.Data()+offsets[mip]+std::uint64_t(row)*width*4,
            static_cast<const std::uint8_t*>(mips[mip].data)+std::uint64_t(row)*mips[mip].rowBytes,std::size_t(width)*4);
    }
    output={epoch_,job->ticket};return Core::RuntimeResult::Success();
}
bool GpuUploadQueue::HasUnsubmitted()const noexcept{for(const auto& job:jobs_)if(job.state==State::Pending)return true;return false;}
bool GpuUploadQueue::Next(std::uint64_t& visited,std::uint64_t remaining,std::uint64_t stagingOffset,std::uint64_t offsetAlignment,std::uint64_t rowAlignment,UploadCopyPlan& output)const noexcept{
    if(!valid_||!remaining||!offsetAlignment||!rowAlignment)return false;
    const Job* selected=nullptr;std::size_t selectedIndex=0;
    for(std::size_t i=0;i<limits_.tickets;++i){const auto& job=jobs_[i];if(!(visited&(std::uint64_t{1}<<i))&&job.state==State::Pending&&(!selected||job.ticket<selected->ticket)){selected=&job;selectedIndex=i;}}
    if(!selected)return false;visited|=std::uint64_t{1}<<selectedIndex;
    const auto aligned=Align(stagingOffset,offsetAlignment);if((stagingOffset&&!aligned)||aligned<stagingOffset)return false;
    const auto padding=aligned-stagingOffset;if(padding>=remaining)return false;
    UploadCopyPlan plan{};plan.resource=selected->resource;plan.ticket=selected->ticket;plan.kind=selected->kind;
    plan.sourceOffset=selected->offset;plan.source=selected->copy.Data()+selected->offset;plan.stagingOffset=aligned;plan.first=selected->offset==0;
    if(selected->kind==UploadResourceKind::Buffer){
        const auto available=(remaining-padding)&~std::uint64_t(3);plan.stagedBytes=std::min(available,selected->total-selected->offset);
        if(!plan.stagedBytes)return false;plan.destinationOffset=selected->offset;
    }else{
        std::uint32_t mip=0;while(mip+1<selected->texture.mipCount&&selected->offset>=selected->mipOffsets[mip+1])++mip;
        plan.mip=mip;plan.width=std::max(1U,selected->texture.width>>mip);plan.height=std::max(1U,selected->texture.height>>mip);plan.rowBytes=plan.width*4;
        const auto pitch=Align(plan.rowBytes,rowAlignment);if(!pitch||pitch>UINT32_MAX)return false;plan.stagingRowBytes=static_cast<std::uint32_t>(pitch);
        plan.row=static_cast<std::uint32_t>((selected->offset-selected->mipOffsets[mip])/plan.rowBytes);
        plan.rows=static_cast<std::uint32_t>(std::min<std::uint64_t>(plan.height-plan.row,(remaining-padding)/pitch));if(!plan.rows)return false;
        plan.stagedBytes=pitch*plan.rows;
    }
    const auto copied=selected->kind==UploadResourceKind::Buffer?plan.stagedBytes:std::uint64_t(plan.rowBytes)*plan.rows;
    plan.last=selected->offset+copied==selected->total;plan.admittedBytes=padding+plan.stagedBytes;output=plan;return true;
}
void GpuUploadQueue::DropCopy(Job& job)noexcept{const auto charged=job.copy.ReservedBytes();job.copy.Reset();stats_.copyBytes-=charged;}
Core::RuntimeResult GpuUploadQueue::Commit(const UploadCopyPlan& plan){
    auto* job=Find({epoch_,plan.ticket});if(!job||job->state!=State::Pending||job->kind!=plan.kind||!Same(job->resource,plan.resource)||job->offset!=plan.sourceOffset)return Fail(Core::RuntimeResultCode::InvalidArgument);
    const auto bytes=plan.kind==UploadResourceKind::Buffer?plan.stagedBytes:std::uint64_t(plan.rowBytes)*plan.rows;
    if(!bytes||bytes>job->total-job->offset||plan.last!=(job->offset+bytes==job->total))return Fail(Core::RuntimeResultCode::InvalidArgument);
    job->offset+=bytes;if(plan.last){job->state=State::Submitted;DropCopy(*job);}return Core::RuntimeResult::Success();
}
void GpuUploadQueue::Observe(const GpuUseTracker& tracker)noexcept{
    for(auto& job:jobs_)if(job.state==State::Submitted&&tracker.IsResident(job.resource)){job.state=State::Completed;--stats_.pending;}
}
Core::RuntimeResult GpuUploadQueue::Poll(GraphicsRHI::UploadTicket ticket,GraphicsRHI::UploadStatus& output)const{
    const auto* job=Find(ticket);if(!job)return Fail(Core::RuntimeResultCode::InvalidArgument);
    GraphicsRHI::UploadStatus status;
    if(job->state==State::Completed)status.state=GraphicsRHI::UploadState::Completed;
    else if(job->state==State::Cancelled){status.state=GraphicsRHI::UploadState::Cancelled;status.result=Fail(Core::RuntimeResultCode::Cancelled);}
    else if(job->state==State::Failed){status.state=GraphicsRHI::UploadState::Failed;status.result=Fail(Core::RuntimeResultCode::GraphicsFailure);}
    output=std::move(status);return Core::RuntimeResult::Success();
}
void GpuUploadQueue::CancelJob(Job& job,State state)noexcept{
    if(job.state==State::Pending||job.state==State::Submitted){DropCopy(job);job.state=state;--stats_.pending;}
}
Core::RuntimeResult GpuUploadQueue::Cancel(GraphicsRHI::UploadTicket ticket){
    auto* job=Find(ticket);if(!job)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(job->state!=State::Pending&&job->state!=State::Submitted&&job->state!=State::Cancelled)return Fail(Core::RuntimeResultCode::InvalidTransition);
    CancelJob(*job,State::Cancelled);return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuUploadQueue::Release(GraphicsRHI::UploadTicket ticket){
    auto* job=Find(ticket);if(!job)return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(job->state==State::Pending||job->state==State::Submitted)return Fail(Core::RuntimeResultCode::InvalidTransition);
    DropCopy(*job);job->ticket=job->offset=job->total=0;job->resource={};job->state=State::Free;--stats_.tickets;return Core::RuntimeResult::Success();
}
void GpuUploadQueue::CancelResource(GpuUseId resource)noexcept{for(auto& job:jobs_)if(Same(job.resource,resource))CancelJob(job,State::Cancelled);}
void GpuUploadQueue::FailAll()noexcept{valid_=false;for(auto& job:jobs_)CancelJob(job,State::Failed);}
}
