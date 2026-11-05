#include "AssetSessionService.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace {
class LevelIo final:public Asset::IAssetByteSource {
public:Tests::CookedFixtureSource bytes;bool hold=true;unsigned cancels=0,releases=0;
 Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& d,Asset::ByteReadTicket& out)override{return bytes.BeginRead(d,out);}
 Core::RuntimeResult Poll(Asset::ByteReadTicket t,Asset::ByteReadCompletion& out)override{if(hold){out={};return Core::RuntimeResult::Success();}return bytes.Poll(t,out);}
 Core::RuntimeResult Cancel(Asset::ByteReadTicket t)override{++cancels;return bytes.Cancel(t);}
 Core::RuntimeResult Release(Asset::ByteReadTicket t)override{++releases;return bytes.Release(t);}
};
}
JET_TEST("Level A close cannot cancel shared B IO and final cancellation remains charged until acknowledgement") {
 LevelIo io;Tests::FixtureProjectRecords catalog("Sandbox");Asset::AssetSessionService assets(&io,21000,&catalog.descriptor);JET_CHECK(assets.Initialize());Asset::AssetScope a,b;JET_CHECK(assets.OpenScope(a)&&assets.OpenScope(b));auto aa=assets.Access(a),bb=assets.Access(b);Asset::AssetDemand x,y;
 JET_CHECK(aa.Request(catalog.descriptor.files[0].payload.id,x));JET_CHECK(bb.Request(catalog.descriptor.files[0].payload.id,y));JET_CHECK(assets.Pump());auto charge=assets.Stats().allocatedBytes;
 JET_CHECK(assets.CloseScope(a));JET_CHECK(io.cancels==0&&assets.Stats().demands==1&&assets.Stats().allocatedBytes==charge);Asset::AssetRequestStatus status;JET_CHECK(!aa.Poll(x,status));JET_CHECK(bb.Poll(y,status)&&status.state==Asset::AssetRequestState::Pending);
 JET_CHECK(assets.CloseScope(b));JET_CHECK(io.cancels==1&&io.releases==0&&assets.Stats().pending==1&&assets.Stats().allocatedBytes==charge);io.hold=false;JET_CHECK(assets.Pump());JET_CHECK(io.releases==1&&assets.Stats().pending==0&&assets.Stats().allocatedBytes==assets.Stats().metadataBytes);JET_CHECK(assets.Shutdown());
}
JET_TEST("Captured shared Level preparation publishes to B after A closes and never to an expired demand") {
 Tests::CookedFixtureSource io;Tests::FixtureProjectRecords catalog("Sandbox");Asset::AssetSessionService assets(&io,21001,&catalog.descriptor);JET_CHECK(assets.Initialize());Asset::AssetScope a,b;JET_CHECK(assets.OpenScope(a)&&assets.OpenScope(b));Asset::AssetDemand x,y;JET_CHECK(assets.Access(a).Request(catalog.descriptor.files[0].payload.id,x)&&assets.Access(b).Request(catalog.descriptor.files[0].payload.id,y));JET_CHECK(assets.Pump(true));Asset::AssetSessionService::PreparationWork capture;JET_CHECK(assets.CapturePreparation(capture));auto charge=assets.Stats().allocatedBytes;JET_CHECK(assets.CloseScope(a));JET_CHECK(assets.Stats().allocatedBytes==charge);Asset::AssetSessionService::Prepare(capture);JET_CHECK(assets.ApplyPreparation(capture));Asset::AssetRequestStatus status;JET_CHECK(assets.Access(b).Poll(y,status)&&status.state==Asset::AssetRequestState::Ready);JET_CHECK(!assets.Access(a).Poll(x,status));JET_CHECK(assets.CloseScope(b)&&assets.Shutdown());
}
