#include "TestFramework.h"
#include "GpuUploadQueue.h"
#include <array>
using namespace JetEngine;
using namespace JetEngine::ForgeBackend::Private;
namespace {
GpuUploadLimits Copies(std::uint32_t slots=4){GpuUploadLimits limits;limits.copyBytes=UploadMemoryBlock::Reservation(1)*2;limits.tickets=slots;return limits;}
}
JET_TEST("Upload copies borrowed bytes and splits submission without becoming resident before the final fence"){
    GpuUseTracker tracker(701);GpuUseId resource;JET_CHECK(tracker.Reserve(20,resource));JET_CHECK(tracker.Publish(resource,true));
    GpuUploadQueue queue(701,Copies());std::array<std::uint8_t,20> source{};source[0]=42;
    GraphicsRHI::UploadTicket ticket;JET_CHECK(queue.Buffer({source.size(),4},source.data(),source.size(),resource,ticket));source[0]=99;
    UploadCopyPlan plan;std::uint64_t visited=0,first=0,last=0;
    JET_CHECK(queue.Next(visited,8,0,4,4,plan)&&plan.first&&!plan.last&&plan.stagedBytes==8&&plan.source[0]==42);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(resource,true));JET_CHECK(tracker.AdmitUploadBytes(plan.admittedBytes));
    JET_CHECK(tracker.SubmitConfirmed(first));JET_CHECK(queue.Commit(plan));
    visited=0;JET_CHECK(queue.Next(visited,16,0,4,4,plan)&&!plan.first&&plan.last&&plan.stagedBytes==12);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(resource,true));JET_CHECK(tracker.FinishUpload(resource));JET_CHECK(tracker.SubmitConfirmed(last));JET_CHECK(queue.Commit(plan));
    JET_CHECK(queue.Stats().copyBytes==0);queue.Observe(tracker);GraphicsRHI::UploadStatus status;
    JET_CHECK(queue.Poll(ticket,status)&&status.state==GraphicsRHI::UploadState::Pending);
    JET_CHECK(tracker.ObserveCompletion(first));queue.Observe(tracker);JET_CHECK(queue.Poll(ticket,status)&&status.state==GraphicsRHI::UploadState::Pending);
    JET_CHECK(tracker.ObserveCompletion(last));queue.Observe(tracker);JET_CHECK(queue.Poll(ticket,status)&&status.state==GraphicsRHI::UploadState::Completed);
    JET_CHECK(!queue.Cancel(ticket));JET_CHECK(queue.Release(ticket));JET_CHECK(!queue.Poll(ticket,status));
}
JET_TEST("Texture chunks honor native row and offset alignment without copying authored row padding"){
    GpuUploadQueue queue(702,Copies());std::uint8_t pixels[36]={};pixels[0]=11;pixels[12]=22;pixels[24]=33;
    GraphicsRHI::TextureMipData mip{pixels,sizeof(pixels),12};GraphicsRHI::UploadTicket ticket;
    JET_CHECK(queue.Texture({2,3,1,GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm},&mip,1,{702,0,1},ticket));
    UploadCopyPlan plan;std::uint64_t visited=0;
    JET_CHECK(queue.Next(visited,256,0,512,256,plan)&&plan.rows==1&&plan.row==0&&plan.stagedBytes==256&&plan.source[0]==11);
    JET_CHECK(queue.Commit(plan));visited=0;
    JET_CHECK(queue.Next(visited,768,1,512,256,plan)&&plan.row==1&&plan.rows==1&&plan.stagingOffset==512&&plan.admittedBytes==767&&plan.source[0]==22);
    JET_CHECK(queue.Commit(plan));visited=0;
    JET_CHECK(queue.Next(visited,256,0,512,256,plan)&&plan.last&&plan.row==2&&plan.source[0]==33);JET_CHECK(queue.Commit(plan));
    JET_CHECK(queue.Cancel(ticket)&&queue.Release(ticket)&&queue.Stats().copyBytes==0);
}
JET_TEST("Upload copy bytes and ticket metadata impose independent recoverable caps"){
    auto limits=Copies(2);limits.copyBytes=UploadMemoryBlock::Reservation(1);GpuUploadQueue queue(703,limits);
    const std::uint32_t data[4]={};GraphicsRHI::UploadTicket first,second,third{99,99};
    JET_CHECK(queue.Buffer({sizeof(data),4},data,sizeof(data),{703,0,1},first));
    JET_CHECK(queue.Buffer({sizeof(data),4},data,sizeof(data),{703,1,1},third).Code()==Core::RuntimeResultCode::CapacityExceeded&&third.deviceEpoch==99);
    JET_CHECK(queue.Cancel(first));JET_CHECK(queue.Buffer({sizeof(data),4},data,sizeof(data),{703,1,1},second));JET_CHECK(queue.Cancel(second));
    JET_CHECK(queue.Stats().copyBytes==0&&queue.Buffer({sizeof(data),4},data,sizeof(data),{703,2,1},third).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(queue.Release(first));JET_CHECK(queue.Buffer({sizeof(data),4},data,sizeof(data),{703,2,1},third)&&third.serial>second.serial);
    GraphicsRHI::UploadStatus unchanged;unchanged.state=GraphicsRHI::UploadState::Completed;
    JET_CHECK(!queue.Poll({999,third.serial},unchanged)&&unchanged.state==GraphicsRHI::UploadState::Completed);
    queue.FailAll();JET_CHECK(queue.Poll(third,unchanged)&&unchanged.state==GraphicsRHI::UploadState::Failed&&queue.Stats().copyBytes==0);
    JET_CHECK(queue.Release(third));
}
JET_TEST("Index transfer padding is zero and upload ticket exhaustion never reuses a released ticket"){
    auto limits=Copies();limits.maxTicket=1;GpuUploadQueue queue(704,limits);const std::uint16_t data[]={0,1,2};
    GraphicsRHI::UploadTicket ticket;GraphicsRHI::BufferDesc desc{sizeof(data),2,GraphicsRHI::BufferUsage::Index};
    JET_CHECK(queue.Buffer(desc,data,sizeof(data),{704,0,1},ticket));UploadCopyPlan plan;std::uint64_t visited=0;
    JET_CHECK(queue.Next(visited,8,0,4,4,plan)&&plan.last&&plan.stagedBytes==8&&plan.source[6]==0&&plan.source[7]==0);
    JET_CHECK(queue.Cancel(ticket)&&queue.Release(ticket));
    JET_CHECK(queue.Buffer(desc,data,sizeof(data),{704,0,2},ticket).Code()==Core::RuntimeResultCode::CapacityExceeded);
}
