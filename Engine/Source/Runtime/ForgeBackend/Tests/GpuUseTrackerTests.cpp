#include "TestFramework.h"
#include "GpuUseTracker.h"
using namespace JetEngine;
using namespace JetEngine::ForgeBackend::Private;
namespace {
GpuUseId Resident(GpuUseTracker& tracker,std::uint64_t bytes){GpuUseId id;JET_CHECK(tracker.Reserve(bytes,id));JET_CHECK(tracker.Publish(id));return id;}
GpuUseLimits Tiny(){GpuUseLimits limits;limits.allocationBytes=100;limits.retirementBytes=80;limits.uploadBytesPerFrame=20;limits.resources=4;return limits;}
}
JET_TEST("Native descriptor ownership retains invalidated storage until the owning native object retires"){
    GpuUseTracker tracker(301,Tiny());auto resource=Resident(tracker,40);
    JET_CHECK(tracker.RetainNativeOwner(resource));JET_CHECK(tracker.Invalidate(resource));
    JET_CHECK(!tracker.IsLive(resource)&&!tracker.ReadyToReclaim(resource));
    JET_CHECK(tracker.Stats().retiringBytes==40);JET_CHECK(tracker.ReleaseNativeOwner(resource));
    JET_CHECK(tracker.ReadyToReclaim(resource)&&tracker.Reclaim(resource));
    JET_CHECK(tracker.Stats().allocatedBytes==0&&!tracker.ReleaseNativeOwner(resource));
}
JET_TEST("Native-owner count and potential retirement reservation saturate without partial ownership"){
    auto limits=Tiny();limits.maxNativeOwners=1;GpuUseTracker tracker(302,limits);
    auto first=Resident(tracker,50),second=Resident(tracker,40);
    JET_CHECK(tracker.RetainNativeOwner(first));
    JET_CHECK(tracker.RetainNativeOwner(first).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(tracker.RetainNativeOwner(second).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(tracker.Stats().retirementReservedBytes==50);
    JET_CHECK(tracker.ReleaseNativeOwner(first)&&tracker.Stats().retirementReservedBytes==0);
    JET_CHECK(tracker.RetainNativeOwner(second));
}
JET_TEST("Invalidating a recorded resource closes CPU access and pins native storage until discard"){
    GpuUseTracker tracker(11,Tiny());auto id=Resident(tracker,40);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));JET_CHECK(tracker.Invalidate(id));
    JET_CHECK(!tracker.IsLive(id) && !tracker.ReadyToReclaim(id));
    JET_CHECK(!tracker.RecordUse(id));JET_CHECK(tracker.Stats().retiringBytes==40);
    tracker.DiscardRecording();JET_CHECK(tracker.LastSubmittedSerial()==0);
    JET_CHECK(tracker.ReadyToReclaim(id));JET_CHECK(tracker.Reclaim(id));
    JET_CHECK(tracker.Stats().allocatedBytes==0 && tracker.Stats().retiringBytes==0);
}
JET_TEST("Confirmed submissions retain resources through their last observed fence serial"){
    GpuUseTracker tracker(12,Tiny());auto id=Resident(tracker,40);std::uint64_t first=0,second=0;
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));JET_CHECK(tracker.SubmitConfirmed(first));
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));JET_CHECK(tracker.SubmitConfirmed(second));
    JET_CHECK(first==1 && second==2);JET_CHECK(tracker.Invalidate(id));
    JET_CHECK(tracker.ObserveCompletion(first));JET_CHECK(!tracker.ReadyToReclaim(id));
    JET_CHECK(!tracker.ObserveCompletion(3));JET_CHECK(tracker.CompletedSerial()==1);
    JET_CHECK(tracker.ObserveCompletion(second));JET_CHECK(tracker.ReadyToReclaim(id));
}
JET_TEST("GPU allocation and retirement reservations reject admission independently and recover"){
    GpuUseTracker tracker(13,Tiny());GpuUseId unchanged{9,8,7};
    JET_CHECK(!tracker.Reserve(101,unchanged));JET_CHECK(unchanged.epoch==9 && unchanged.index==8);
    auto a=Resident(tracker,60),b=Resident(tracker,40);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(a));
    const auto rejected=tracker.RecordUse(b);JET_CHECK(!rejected && rejected.Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(tracker.Invalidate(a));tracker.DiscardRecording();
    JET_CHECK(tracker.Stats().retirementReservedBytes==60);
    JET_CHECK(tracker.Reclaim(a));JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(b));
    JET_CHECK(tracker.Stats().peakAllocatedBytes==100);
    JET_CHECK(tracker.Stats().peakRetirementReservedBytes<=80);
}
JET_TEST("Failed submission never fabricates completion and requires confirmed teardown quiescence"){
    GpuUseTracker tracker(14,Tiny());auto id=Resident(tracker,40);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));tracker.SubmissionFailed();
    JET_CHECK(tracker.Failed() && tracker.LastSubmittedSerial()==0 && tracker.CompletedSerial()==0);
    JET_CHECK(!tracker.ReadyToReclaim(id));JET_CHECK(!tracker.BeginRecording());
    tracker.ConfirmIdleForTeardown();JET_CHECK(!tracker.IsLive(id));JET_CHECK(tracker.ReadyToReclaim(id));
}
JET_TEST("Device loss permits explicit native teardown without publishing upload residency"){
    GpuUseTracker tracker(15,Tiny());GpuUseId id;JET_CHECK(tracker.Reserve(40,id));JET_CHECK(tracker.Publish(id,true));
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id,true));JET_CHECK(tracker.FinishUpload(id));
    std::uint64_t serial=0;JET_CHECK(tracker.SubmitConfirmed(serial));tracker.ConfirmDeviceLostForTeardown();
    JET_CHECK(tracker.Failed() && !tracker.IsLive(id) && tracker.CompletedSerial()==0);
    JET_CHECK(tracker.ReadyToReclaim(id));JET_CHECK(tracker.Stats().residentBytes==0);
}
JET_TEST("GPU use rejects foreign epochs stale generations and generation reuse at saturation"){
    auto limits=Tiny();limits.resources=1;limits.maxGeneration=2;
    GpuUseTracker tracker(16,limits);auto first=Resident(tracker,1);
    auto foreign=first;foreign.epoch=17;JET_CHECK(!tracker.IsLive(foreign));
    JET_CHECK(tracker.Invalidate(first));JET_CHECK(tracker.Reclaim(first));auto second=Resident(tracker,1);
    JET_CHECK(second.generation==2 && !tracker.IsLive(first));
    JET_CHECK(tracker.Invalidate(second));JET_CHECK(tracker.Reclaim(second));GpuUseId output;
    JET_CHECK(!tracker.Reserve(1,output));
}
JET_TEST("Split uploads become resident only after their final confirmed upload submission"){
    GpuUseTracker tracker(17,Tiny());GpuUseId id;JET_CHECK(tracker.Reserve(40,id));JET_CHECK(tracker.Publish(id,true));
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.AdmitUploadBytes(20));JET_CHECK(!tracker.AdmitUploadBytes(1));
    JET_CHECK(tracker.RecordUse(id,true));std::uint64_t serial=0;JET_CHECK(tracker.SubmitConfirmed(serial));
    JET_CHECK(tracker.ObserveCompletion(serial));JET_CHECK(tracker.Stats().residentBytes==0 && tracker.Stats().uploadingBytes==40);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.AdmitUploadBytes(20));JET_CHECK(tracker.RecordUse(id,true));
    JET_CHECK(tracker.FinishUpload(id));JET_CHECK(tracker.SubmitConfirmed(serial));JET_CHECK(tracker.ObserveCompletion(serial));
    JET_CHECK(tracker.Stats().uploadingBytes==0 && tracker.Stats().residentBytes==40);
}
JET_TEST("Submission serial exhaustion fails closed before native completion identity can wrap"){
    auto limits=Tiny();limits.maxSerial=1;GpuUseTracker tracker(18,limits);auto id=Resident(tracker,1);
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));std::uint64_t serial=0;
    JET_CHECK(tracker.SubmitConfirmed(serial));JET_CHECK(tracker.ObserveCompletion(serial));
    JET_CHECK(tracker.BeginRecording());JET_CHECK(tracker.RecordUse(id));serial=99;
    JET_CHECK(!tracker.SubmitConfirmed(serial));JET_CHECK(serial==99 && tracker.Failed());
}
