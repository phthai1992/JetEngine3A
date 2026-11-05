#include "FramePacketPool.h"
#include "TestFramework.h"
using namespace JetEngine;
JET_TEST("A multi Level packet keeps exact lower entry pins through discard lease return and submitted fences") {
 RenderCore::ContentPinLedger ledger;RenderCore::ContentClaim a,b;JET_CHECK(ledger.Claim(2,{7,1,1},a)&&ledger.Claim(3,{7,2,1},b));std::array<RenderCore::ContentClaim,2> claims{a,b};RenderCore::ContentPin pin;JET_CHECK(ledger.PinMany(claims.data(),claims.size(),{7,0,1},pin));JET_CHECK(ledger.Submit(pin,19));
 EngineRuntime::Private::FramePacketPool packets;RenderCore::RenderScene scene;scene.scope={7,0,1};RenderCore::RenderItem item;item.scope={7,1,1};scene.items.push_back(item);item.scope={7,2,1};scene.items.push_back(item);JET_CHECK(packets.Publish(scene,7,8,9,std::move(pin),10));auto lease=packets.Acquire();JET_CHECK(lease&&lease.Scene().items[1].scope.index==2&&lease.Surface()==10);JET_CHECK(ledger.ReleaseClaim(a)&&ledger.ReleaseClaim(b));ledger.Retire(2);ledger.Retire(3);JET_CHECK(!packets.Drain()&&!ledger.CanRelease(2,19));lease.Reset();packets.CollectReturned();JET_CHECK(!ledger.CanRelease(2,18)&&ledger.ReleaseEntry(2,19)&&ledger.ReleaseEntry(3,19));
}
