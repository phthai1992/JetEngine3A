#include "AssetSessionService.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
#include <thread>
using namespace JetEngine;
namespace {
void Ready(Asset::AssetSessionService& service,Asset::AssetAccess access,Asset::AssetDemand demand){
    for(int i=0;i<100;++i){JET_CHECK(service.Pump());Asset::AssetRequestStatus status;JET_CHECK(access.Poll(demand,status));if(status.state==Asset::AssetRequestState::Ready)return;JET_CHECK(status.state==Asset::AssetRequestState::Pending);}
    JET_CHECK(false);
}
class Delayed final:public Asset::IAssetByteSource{
public:
    Tests::CookedFixtureSource inner;bool delayed=true;unsigned cancelled=0,released=0;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,Asset::ByteReadTicket& out)override{return inner.BeginRead(desc,out);}
    Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,Asset::ByteReadCompletion& out)override{if(delayed){out={};return Core::RuntimeResult::Success();}return inner.Poll(ticket,out);}
    Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket)override{++cancelled;return inner.Cancel(ticket);}
    Core::RuntimeResult Release(Asset::ByteReadTicket ticket)override{++released;return inner.Release(ticket);}
};
}
JET_TEST("Session asset demands coalesce across scopes and preserve a bounded warm CPU cache"){
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");Asset::AssetServiceLimits limits;limits.content.readChunkBytes=32;
    Asset::AssetSessionService service(&bytes,1,&project.descriptor,limits);JET_CHECK(service.Initialize());Asset::AssetScope a,b,c;JET_CHECK(service.OpenScope(a)&&service.OpenScope(b));
    auto first=service.Access(a),second=service.Access(b);Asset::AssetDemand x,y,z;const auto id=project.descriptor.files[0].payload.id;
    JET_CHECK(first.Request(id,x)&&second.Request(id,y));JET_CHECK(service.Stats().requests==1&&service.Stats().demands==2);
    Ready(service,first,x);JET_CHECK(service.CloseScope(a));Asset::AssetRequestStatus status;JET_CHECK(second.Poll(y,status)&&status.payload&&status.payload->chunks[0].count==3);
    const auto read=service.Stats().readBytes;JET_CHECK(service.CloseScope(b)&&service.OpenScope(c));auto warm=service.Access(c);JET_CHECK(warm.Request(id,z));
    JET_CHECK(warm.Poll(z,status)&&status.state==Asset::AssetRequestState::Ready&&service.Stats().readBytes==read&&service.Stats().cacheHits>0);
    JET_CHECK(service.CloseScope(c)&&service.Shutdown());JET_CHECK(service.Stats().allocatedBytes==service.Stats().metadataBytes);
}
JET_TEST("Closing an asset scope suppresses delivery and retains IO until cancellation acknowledgement"){
    Delayed bytes;Tests::FixtureProjectRecords project("Sandbox");Asset::AssetSessionService service(&bytes,2,&project.descriptor);JET_CHECK(service.Initialize());
    Asset::AssetScope scope;JET_CHECK(service.OpenScope(scope));auto access=service.Access(scope);Asset::AssetDemand demand,other;
    JET_CHECK(access.Request(project.descriptor.files[0].payload.id,demand)&&service.Pump());const auto reserved=service.Stats().allocatedBytes;
    JET_CHECK(service.BeginCloseScope(scope));Asset::AssetRequestStatus status;JET_CHECK(access.Poll(demand,status)&&status.state==Asset::AssetRequestState::Cancelled&&!status.payload);
    JET_CHECK(!access.Request(project.descriptor.files[1].payload.id,other));JET_CHECK(access.Release(demand)&&service.CloseScope(scope));
    JET_CHECK(service.Stats().allocatedBytes==reserved&&service.Stats().pending==1&&bytes.cancelled==1&&bytes.released==0);
    bytes.delayed=false;JET_CHECK(service.Pump());JET_CHECK(service.Stats().pending==0&&bytes.released==1&&service.Stats().allocatedBytes==service.Stats().metadataBytes);
    JET_CHECK(service.Shutdown());
}
JET_TEST("Asset request scope and service identities reject stale foreign and wrong-thread calls"){
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");Asset::AssetServiceLimits limits;limits.demands=1;limits.scopes=1;limits.maxGeneration=2;
    Asset::AssetSessionService service(&bytes,3,&project.descriptor,limits),foreign(&bytes,3,&project.descriptor);JET_CHECK(service.Initialize()&&foreign.Initialize());
    Asset::AssetScope scope,other;JET_CHECK(service.OpenScope(scope)&&foreign.OpenScope(other));auto access=service.Access(scope);Asset::AssetDemand old;
    JET_CHECK(access.Request(project.descriptor.files[0].payload.id,old));Asset::AssetRequestStatus status;JET_CHECK(!foreign.Access(other).Poll(old,status));
    Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;std::thread worker([&]{Asset::AssetDemand out;code=access.Request(project.descriptor.files[0].payload.id,out).Code();});worker.join();JET_CHECK(code==Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(service.CloseScope(scope)&&service.OpenScope(scope));auto replacement=service.Access(scope);JET_CHECK(!replacement.Poll(old,status));
    Asset::AssetDemand fresh;JET_CHECK(replacement.Request(project.descriptor.files[0].payload.id,fresh));JET_CHECK(replacement.Release(fresh));
    JET_CHECK(!replacement.Request(project.descriptor.files[0].payload.id,fresh));JET_CHECK(service.CloseScope(scope));JET_CHECK(service.OpenScope(scope).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(service.Shutdown()&&foreign.Shutdown());
}
JET_TEST("Asset service enforces independent demand request and payload caps without partial admission"){
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");Asset::AssetServiceLimits limits;limits.demands=2;limits.requests=1;
    Asset::AssetSessionService service(&bytes,4,&project.descriptor,limits);JET_CHECK(service.Initialize());Asset::AssetScope scope;JET_CHECK(service.OpenScope(scope));auto access=service.Access(scope);
    Asset::AssetDemand first,second,unchanged{999,99,99};JET_CHECK(access.Request(project.descriptor.files[0].payload.id,first));
    JET_CHECK(access.Request(project.descriptor.files[1].payload.id,unchanged).Code()==Core::RuntimeResultCode::CapacityExceeded&&unchanged.domain==999);
    JET_CHECK(access.Request(project.descriptor.files[0].payload.id,second));JET_CHECK(access.Request(project.descriptor.files[0].payload.id,unchanged).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(service.Stats().demands==2&&service.Stats().requests==1);JET_CHECK(service.Shutdown());
    limits.content.validation.maxPayloadBytes=96;Asset::AssetSessionService capped(&bytes,5,&project.descriptor,limits);JET_CHECK(capped.Initialize()&&capped.OpenScope(scope));
    JET_CHECK(capped.Access(scope).Request(project.descriptor.files[0].payload.id,unchanged).Code()==Core::RuntimeResultCode::CapacityExceeded&&capped.Stats().demands==0);
    JET_CHECK(capped.Shutdown());
}
JET_TEST("Session asset publication validates integrity and never publishes corrupt CPU data"){
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");project.descriptor.files[0].payload.digest.bytes[0]^=1;
    Asset::AssetSessionService service(&bytes,6,&project.descriptor);JET_CHECK(service.Initialize());Asset::AssetScope scope;JET_CHECK(service.OpenScope(scope));auto access=service.Access(scope);Asset::AssetDemand demand;
    JET_CHECK(access.Request(project.descriptor.files[0].payload.id,demand));JET_CHECK(service.Pump());Asset::AssetRequestStatus status;JET_CHECK(access.Poll(demand,status));
    JET_CHECK(status.state==Asset::AssetRequestState::Failed&&status.result.Code()==Core::RuntimeResultCode::DataInvalid&&!status.payload);
    JET_CHECK(service.Stats().allocatedBytes==service.Stats().metadataBytes&&service.Shutdown());
}
JET_TEST("Shader recipes are scoped values and failed lookups preserve output"){
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");
    Asset::AssetSessionService service(&bytes,7,&project.descriptor);Asset::AssetScope scope;JET_CHECK(service.Initialize()&&service.OpenScope(scope));auto access=service.Access(scope);
    JET_CHECK(project.descriptor.shaderCount==1);Asset::CookedShaderVariant recipe;
    JET_CHECK(access.Shader(project.descriptor.shaders[0].key,recipe));JET_CHECK(recipe.layoutKey==project.descriptor.shaders[0].layoutKey);
    recipe.layoutKey=99;JET_CHECK(access.Shader({},recipe).Code()==Core::RuntimeResultCode::NotFound&&recipe.layoutKey==99);
    JET_CHECK(service.BeginCloseScope(scope));JET_CHECK(access.Shader(project.descriptor.shaders[0].key,recipe).Code()==Core::RuntimeResultCode::InvalidTransition&&recipe.layoutKey==99);
    JET_CHECK(service.CloseScope(scope)&&service.Shutdown());
}

JET_TEST("Captured asset preparation cancels closed scopes and releases its reservation after acknowledgement") {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");
    Asset::AssetSessionService service(&bytes,90,&project.descriptor);JET_CHECK(service.Initialize());
    Asset::AssetScope scope;JET_CHECK(service.OpenScope(scope));auto access=service.Access(scope);Asset::AssetDemand demand;
    JET_CHECK(access.Request(project.descriptor.files[0].payload.id,demand));JET_CHECK(service.Pump(true));
    const auto before=service.Stats().allocatedBytes;
    Asset::AssetSessionService::PreparationWork work;JET_CHECK(service.CapturePreparation(work));
    JET_CHECK(service.Stats().allocatedBytes>before);JET_CHECK(!service.ApplyPreparation(work));
    auto wrongThread=Core::RuntimeResult::Success();std::thread invalidApply([&]{wrongThread=service.ApplyPreparation(work);});invalidApply.join();
    JET_CHECK(wrongThread.Code()==Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(service.CloseScope(scope));JET_CHECK(service.Stats().allocatedBytes>before);
    std::thread worker([&]{Asset::AssetSessionService::Prepare(work);});worker.join();
    JET_CHECK(service.ApplyPreparation(work));JET_CHECK(service.Stats().pending==0);
    JET_CHECK(service.Stats().allocatedBytes==service.Stats().metadataBytes);JET_CHECK(service.Shutdown());
}
JET_TEST("A new asset scope waits for cancelled preparation acknowledgement before fresh publication") {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project("Sandbox");
    Asset::AssetSessionService service(&bytes,91,&project.descriptor);JET_CHECK(service.Initialize());
    Asset::AssetScope oldScope,newScope;JET_CHECK(service.OpenScope(oldScope));Asset::AssetDemand oldDemand,newDemand;
    JET_CHECK(service.Access(oldScope).Request(project.descriptor.files[0].payload.id,oldDemand));JET_CHECK(service.Pump(true));
    Asset::AssetSessionService::PreparationWork oldWork;JET_CHECK(service.CapturePreparation(oldWork));
    JET_CHECK(service.CloseScope(oldScope)&&service.OpenScope(newScope));
    auto access=service.Access(newScope);JET_CHECK(access.Request(project.descriptor.files[0].payload.id,newDemand));
    Asset::AssetSessionService::Prepare(oldWork);JET_CHECK(service.ApplyPreparation(oldWork));
    Asset::AssetRequestStatus status;JET_CHECK(access.Poll(newDemand,status)&&status.state==Asset::AssetRequestState::Pending);
    Asset::AssetSessionService::PreparationWork newWork;JET_CHECK(service.CapturePreparation(newWork));
    std::thread worker([&]{Asset::AssetSessionService::Prepare(newWork);});worker.join();
    JET_CHECK(service.ApplyPreparation(newWork));JET_CHECK(access.Poll(newDemand,status)&&status.state==Asset::AssetRequestState::Ready);
    JET_CHECK(service.CloseScope(newScope)&&service.Shutdown());
}
JET_TEST("US3 Asset retention observation tracks preload demand, held cancellation, reusable cache, and wrong-thread guard") {
    Delayed bytes;Tests::FixtureProjectRecords project("Sandbox");Asset::AssetSessionService service(&bytes,92,&project.descriptor);JET_CHECK(service.Initialize());
    Asset::AssetScope a,b;JET_CHECK(service.OpenScope(a)&&service.OpenScope(b));
    const auto id=project.descriptor.files[0].payload.id;
    Asset::AssetDemand da{},db{};JET_CHECK(service.Access(a).Request(id,da)&&service.Pump());
    Asset::AssetRetentionObservation obs{};
    Asset::AssetRetentionObservation sentinel{};sentinel.domain=999;sentinel.entryCount=7;
    Core::RuntimeResultCode offThread=Core::RuntimeResultCode::Success;
    std::thread worker([&]{offThread=service.ObserveRetention(sentinel).Code();});worker.join();
    JET_CHECK(offThread==Core::RuntimeResultCode::ThreadViolation&&sentinel.domain==999&&sentinel.entryCount==7);
    JET_CHECK(service.ObserveRetention(obs));
    JET_CHECK(obs.entryCount==1&&obs.entries[0].asset==id&&obs.entries[0].demands==1&&obs.entries[0].generation!=0);
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::LevelDemand));
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::Preparation));
    const auto firstGen=obs.entries[0].generation;
    JET_CHECK(service.CloseScope(a));
    JET_CHECK(service.ObserveRetention(obs)&&obs.entryCount==1);
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::Cancellation));
    JET_CHECK(service.Access(b).Request(id,db));
    JET_CHECK(service.ObserveRetention(obs)&&obs.entryCount==1);
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::LevelDemand));
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::Cancellation));
    bytes.delayed=false;Ready(service,service.Access(b),db);
    JET_CHECK(service.CloseScope(b));
    JET_CHECK(service.ObserveRetention(obs)&&obs.entryCount==1&&obs.entries[0].demands==0);
    JET_CHECK(Asset::HasReason(obs.entries[0].reasons,Asset::AssetRetentionReason::ReusableCache));
    JET_CHECK(service.TrimCache());
    JET_CHECK(service.ObserveRetention(obs)&&obs.entryCount==0&&obs.allocatedBytes==obs.metadataBytes);
    Asset::AssetScope c;JET_CHECK(service.OpenScope(c));Asset::AssetDemand dc{};JET_CHECK(service.Access(c).Request(id,dc));
    Ready(service,service.Access(c),dc);
    JET_CHECK(service.ObserveRetention(obs)&&obs.entryCount==1&&obs.entries[0].generation>firstGen);
    JET_CHECK(service.CloseScope(c)&&service.Shutdown());
}
